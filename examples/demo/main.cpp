#include <iostream>
#include <string>

#include "reflect/runtime.hpp"
#include "foo.hpp"

// Helper: print Foo/Bar normally (not via reflection)
static void dump(const demo::Foo& f, const char* tag) {
  std::cout << tag << " Foo{ x=" << f.x
            << ", y=" << f.y
            << ", name=\"" << f.name << "\" }\n";
}

static void dump(const demo::Bar& b, const char* tag) {
  std::cout << tag << " Bar{ f={ x=" << b.f.x
            << ", y=" << b.f.y
            << ", name=\"" << b.f.name << "\" }"
            << ", z=" << b.z << " }\n";
}

// Helper: find a reflected type by name (your runtime already has find_by_name)
static const reflect::TypeInfo* must_find(const char* name) {
  auto* ti = reflect::find_by_name(name);
  if (!ti) {
    std::cerr << "ERROR: could not find reflected type: " << name << "\n";
    std::exit(1);
  }
  return ti;
}

int main() {
  // 1) Show what’s reflected
  {
    auto r = reflect::all_types();
    std::cout << "Reflected types:\n";
    for (auto p = r.begin; p != r.end; ++p) {
      const reflect::TypeInfo* ti = *p;
      if (!ti) continue;

      std::cout << "- " << ti->name
                << " (size=" << ti->size << ", align=" << ti->align << ")\n";
      for (std::uint32_t i = 0; i < ti->field_count; i++) {
        const auto& f = ti->fields[i];
        std::cout << "    . " << f.name
                  << " @+" << f.offset
                  << " : " << f.type_name
                  << " (set=" << (f.set_fn ? "yes" : "no") << ")\n";
      }
    }
    std::cout << "\n";
  }

  // 2) Create live objects
  demo::Foo foo{ .x = 1, .y = 2.5, .name = "old" };
  demo::Bar bar{ .f = foo, .z = 7 };

  dump(foo, "BEFORE:");
  dump(bar, "BEFORE:");

  // 3) Look up type metadata
  const reflect::TypeInfo* foo_ti = must_find("demo::Foo");
  const reflect::TypeInfo* bar_ti = must_find("demo::Bar");

  // 4) Mutate fields via reflection setters
  int new_x = 123;
  double new_y = 9.25;
  std::string new_name = "hello from set()";

  if (!reflect::set_field(&foo, foo_ti, "x", new_x))
    std::cerr << "set Foo.x failed\n";
  if (!reflect::set_field(&foo, foo_ti, "y", new_y))
    std::cerr << "set Foo.y failed\n";
  if (!reflect::set_field(&foo, foo_ti, "name", new_name))
    std::cerr << "set Foo.name failed\n";

  int new_z = 42;
  if (!reflect::set_field(&bar, bar_ti, "z", new_z))
    std::cerr << "set Bar.z failed\n";

  // Bonus: assign an entire Foo into Bar.f
  demo::Foo replacement{ .x = -1, .y = 0.5, .name = "nested assignment" };
  if (!reflect::set_field(&bar, bar_ti, "f", replacement))
    std::cerr << "set Bar.f failed\n";

  // 5) Prove it worked
  dump(foo, "AFTER:");
  dump(bar, "AFTER:");

  return 0;
}
