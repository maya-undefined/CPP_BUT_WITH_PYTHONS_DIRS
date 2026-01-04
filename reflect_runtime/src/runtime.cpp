#include "reflect/runtime.hpp"
#include <cstring>

namespace {

// NOTE: For GNU ld / lld on ELF, the linker provides these for sections
// named exactly "reflect_types" (no dot).
extern "C" {
  extern const reflect::TypeInfo* __start_reflect_types[];
  extern const reflect::TypeInfo* __stop_reflect_types[];
}

} // namespace

namespace reflect {

TypeRange all_types() {
  return TypeRange{
    .begin = __start_reflect_types,
    .end   = __stop_reflect_types,
  };
}

const TypeInfo* find_by_name(const char* name) {
  auto r = all_types();
  for (auto p = r.begin; p != r.end; ++p) {
    if (*p && (*p)->name && std::strcmp((*p)->name, name) == 0) return *p;
  }
  return nullptr;
}

const TypeInfo* find_by_id(std::uint64_t id) {
  auto r = all_types();
  for (auto p = r.begin; p != r.end; ++p) {
    if (*p && (*p)->type_id == id) return *p;
  }
  return nullptr;
}

} // namespace reflect
