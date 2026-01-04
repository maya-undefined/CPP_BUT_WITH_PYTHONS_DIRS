#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <iostream>
#include <cctype>
#include <unordered_set>

#include "clang/AST/AST.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Tooling/CommonOptionsParser.h"
#include "clang/Tooling/Tooling.h"
#include "clang/AST/RecordLayout.h"

#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Path.h"   // llvm::sys::path::filename

using namespace clang;

static llvm::cl::OptionCategory ReflectCat("reflect_tool options");

static llvm::cl::opt<std::string> OutPath(
  "out",
  llvm::cl::desc("Output .cpp path"),
  llvm::cl::value_desc("path"),
  llvm::cl::Required,
  llvm::cl::cat(ReflectCat)
);

static bool isInMainFile(const Decl* D, const ASTContext& Ctx) {
  auto& SM = Ctx.getSourceManager();
  return SM.isInMainFile(SM.getExpansionLoc(D->getLocation()));
}

// Simple FNV-1a 64-bit hash (runtime-stable if name is stable).
static std::uint64_t fnv1a64(const std::string& s) {
  std::uint64_t h = 1469598103934665603ull;
  for (unsigned char c : s) {
    h ^= (std::uint64_t)c;
    h *= 1099511628211ull;
  }
  return h;
}

static std::string strip_leading_const(std::string s) {
  auto trim_left = [](std::string& x) {
    while (!x.empty() && std::isspace((unsigned char)x.front())) x.erase(x.begin());
  };
  trim_left(s);
  const std::string prefix = "const ";
  if (s.rfind(prefix, 0) == 0) s.erase(0, prefix.size());
  trim_left(s);
  return s;
}

struct RecordMeta {
  std::string qual_name;
  std::string def_file;   // where the record was defined (path)
  std::uint32_t size = 0;
  std::uint32_t align = 0;

  struct FieldMeta {
    std::string name;
    std::uint32_t offset = 0;   // bytes
    std::string type_name;      // for printing + PoC casts
    bool settable = true;
  };

  std::vector<FieldMeta> fields;
};

class ReflectVisitor : public RecursiveASTVisitor<ReflectVisitor> {
public:
  explicit ReflectVisitor(ASTContext& ctx) : Ctx(ctx) {}

  bool VisitCXXRecordDecl(CXXRecordDecl* RD) {
    if (!RD) return true;

    // only real, complete definitions (not forward decls).
    if (!RD->isThisDeclarationADefinition()) return true;
    if (!RD->isCompleteDefinition()) return true;
    if (RD->isInvalidDecl()) return true;

    // skip compiler-generated/implicit stuff.
    if (RD->isImplicit()) return true;
    if (RD->isLambda()) return true;
    if (RD->getIdentifier() == nullptr) return true; // anonymous record itself

    // filter out system headers (libstdc++/libc++ etc.)
    auto& SM = Ctx.getSourceManager();
    auto loc = SM.getExpansionLoc(RD->getLocation());
    if (loc.isInvalid()) return true;
    if (SM.isInSystemHeader(loc)) return true;

    // if you want "only declarations from the main file", enable this:
    // if (!isInMainFile(RD, Ctx)) return true;

    // avoid templates / dependent records for PoC.
    QualType qt = Ctx.getRecordType(RD);
    if (qt.isNull() || qt->isDependentType()) return true;

    RecordMeta meta;
    meta.qual_name = RD->getQualifiedNameAsString();
    meta.def_file  = SM.getFilename(loc).str();

    // size/align via Clang target ABI info.
    auto ti = Ctx.getTypeInfo(qt);
    meta.size  = (std::uint32_t)(ti.Width / 8);
    meta.align = (std::uint32_t)(ti.Align / 8);

    // field offsets via record layout.
    const ASTRecordLayout& layout = Ctx.getASTRecordLayout(RD);

    unsigned idx = 0; // IMPORTANT: layout.getFieldOffset() is indexed by field order
    for (auto* FD : RD->fields()) {
      if (!FD) { ++idx; continue; }

      // some implicit fields can exist; still advance idx to keep layout aligned.
      if (FD->isImplicit()) { ++idx; continue; }

      RecordMeta::FieldMeta fm;
      fm.name = FD->getNameAsString();

      // offset is in bits -> convert to bytes.
      fm.offset = (std::uint32_t)(layout.getFieldOffset(idx) / 8);

      // this string is used both for printing and PoC casts.
      // fften yields: "int", "double", "std::string", "struct demo::Foo"
      QualType fqt = FD->getType();
      fm.type_name = fqt.getAsString();

      // decide if it is safe/valid to generate a setter thunk.
      // (we can still include it in metadata; we just won't emit a thunk.)
      fm.settable = true;

      if (fm.name.empty()) fm.settable = false;        // anonymous/unnamed fields
      if (FD->isBitField()) fm.settable = false;       // cannot take address / assign easily
      if (fqt.isConstQualified()) fm.settable = false; // o->field = ... ill-formed
      if (fqt->isReferenceType()) fm.settable = false; // can't "rebind" ref
      if (fqt->isArrayType()) fm.settable = false;     // arrays aren't assignable
      if (fqt->isDependentType()) fm.settable = false; // template-dependent

      meta.fields.push_back(std::move(fm));
      ++idx;
    }

    Records.push_back(std::move(meta));
    return true;
  }

  std::vector<RecordMeta> Records;

private:
  ASTContext& Ctx;
};

class ReflectConsumer : public ASTConsumer {
public:
  ReflectConsumer(ASTContext& ctx, std::string outPath)
      : Visitor(ctx), Ctx(ctx), OutPath(std::move(outPath)) {}

  void HandleTranslationUnit(ASTContext& ctx) override {
    Visitor.TraverseDecl(ctx.getTranslationUnitDecl());
    emit();
  }

private:
  void emit() {
    std::ofstream out(OutPath);
    if (!out) {
      std::cerr << "Failed to open output: " << OutPath << "\n";
      return;
    }

    // --- collect headers first (must be emitted before namespace { ) ---
    std::vector<std::string> headers;
    std::unordered_set<std::string> seen;

    for (const auto& rec : Visitor.Records) {
      if (rec.def_file.empty()) continue;

      // emit basename ("foo.hpp"). assumes build target has include paths set up.
      auto base = llvm::sys::path::filename(rec.def_file).str();

      // should already be included from user program
      if (base == "runtime.hpp") continue;

      if (!base.empty() && seen.insert(base).second) {
        headers.push_back(std::move(base));
      }
    }

    // --- file prologue (GLOBAL SCOPE includes) ---
    out << "// Generated by reflect_tool\n";
    out << "#include \"reflect/runtime.hpp\"\n";
    out << "#include <cstdint>\n";
    out << "#include <cstddef>\n";
    for (const auto& h : headers) {
      out << "#include \"" << h << "\"\n";
    }
    out << "\n";

    // --- anonymous namespace + section macro ---
    out << "namespace {\n";
    out << "  #if defined(__GNUC__) && !defined(__APPLE__)\n";
    out << "    #define REFLECT_SECTION __attribute__((section(\"reflect_types\"), used))\n";
    out << "  #else\n";
    out << "    #define REFLECT_SECTION\n";
    out << "  #endif\n\n";

    // --- emit setter thunks FIRST (so FieldInfo can reference them) ---
    int type_i = 0;
    for (const auto& rec : Visitor.Records) {
      int field_j = 0;
      for (const auto& f : rec.fields) {
        if (f.settable) {
          out << "  static void set_" << type_i << "_" << field_j
              << "(void* obj, const void* value) {\n";
          out << "    auto* o = static_cast<" << rec.qual_name << "*>(obj);\n";
          out << "    o->" << f.name << " = *static_cast<" << f.type_name << " const*>(value);\n";

          // out << "    o->" << f.name << " = *static_cast<const (" << f.type_name << ")*>(value);\n";
          // out << "    o->" << f.name << " = *static_cast<const (" << base_type << ")*>(value);\n";

          out << "  }\n\n";
        }
        ++field_j;
      }
      ++type_i;
    }

    // emit tables + registrations
    type_i = 0;
    for (const auto& rec : Visitor.Records) {
      const auto id = fnv1a64(rec.qual_name);

      out << "  static const reflect::FieldInfo fields_" << type_i << "[] = {\n";

      int field_j = 0;
      for (const auto& f : rec.fields) {
        out << "    {\"" << f.name << "\", " << f.offset << ", \"" << f.type_name << "\", ";
        if (f.settable) out << "&set_" << type_i << "_" << field_j;
        else            out << "nullptr";
        out << "},\n";
        ++field_j;
      }

      out << "  };\n";

      out << "  static const reflect::TypeInfo type_" << type_i << " = {\n";
      out << "    \"" << rec.qual_name << "\",\n";
      out << "    " << (unsigned long long)id << "ull,\n";
      out << "    " << rec.size << ",\n";
      out << "    " << rec.align << ",\n";
      out << "    fields_" << type_i << ",\n";
      out << "    " << rec.fields.size() << "u,\n";
      out << "  };\n";

      out << "  REFLECT_SECTION static const reflect::TypeInfo* type_ptr_" << type_i
          << " = &type_" << type_i << ";\n\n";

      ++type_i;
    }

    out << "} // namespace\n";
  }

public:
  ReflectVisitor Visitor;
  ASTContext& Ctx;
  std::string OutPath;
};

class ReflectAction : public ASTFrontendAction {
public:
  std::unique_ptr<ASTConsumer>
  CreateASTConsumer(CompilerInstance& CI, llvm::StringRef) override {
    return std::make_unique<ReflectConsumer>(CI.getASTContext(), OutPath);
  }
};

int main(int argc, const char** argv) {
  auto expectedParser = clang::tooling::CommonOptionsParser::create(argc, argv, ReflectCat);
  if (!expectedParser) {
    std::cerr << llvm::toString(expectedParser.takeError()) << "\n";
    return 1;
  }

  clang::tooling::CommonOptionsParser& OptionsParser = expectedParser.get();
  clang::tooling::ClangTool Tool(
      OptionsParser.getCompilations(),
      OptionsParser.getSourcePathList()
  );

  return Tool.run(clang::tooling::newFrontendActionFactory<ReflectAction>().get());
}
