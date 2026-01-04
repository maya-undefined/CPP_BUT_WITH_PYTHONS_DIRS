#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>   // for strcmp in helpers

namespace reflect {

using SetFn = void (*)(void* obj, const void* value);

struct FieldInfo {
  const char* name;
  std::uint32_t offset;     // byte offset from object base
  const char* type_name;
  SetFn set_fn;             // generated setter thunk (may be nullptr)
};

struct TypeInfo {
  const char* name;         // fully qualified name
  std::uint64_t type_id;    // hash(name)
  std::uint32_t size;
  std::uint32_t align;

  const FieldInfo* fields;
  std::uint32_t field_count;
};

// Iterate all TypeInfo* pointers registered into the linker section.
struct TypeRange {
  const TypeInfo* const* begin;
  const TypeInfo* const* end;
};

TypeRange all_types();

inline const FieldInfo* find_field(const TypeInfo* ti, const char* field_name) {
  if (!ti || !field_name) return nullptr;
  for (std::uint32_t i = 0; i < ti->field_count; ++i) {
    const auto& f = ti->fields[i];
    if (f.name && std::strcmp(f.name, field_name) == 0) return &f;
  }
  return nullptr;
}

inline bool set_field_raw(void* obj, const TypeInfo* ti, const char* field_name, const void* value) {
  const FieldInfo* f = find_field(ti, field_name);
  if (!obj || !f || !f->set_fn) return false;
  f->set_fn(obj, value);
  return true;
}

template <class T>
inline bool set_field(void* obj, const TypeInfo* ti, const char* field_name, const T& value) {
  return set_field_raw(obj, ti, field_name, &value);
}

const TypeInfo* find_by_name(const char* name);
const TypeInfo* find_by_id(std::uint64_t id);

} // namespace reflect
