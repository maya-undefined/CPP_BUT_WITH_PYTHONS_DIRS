#pragma once
#include <string>

namespace demo {

struct Foo {
  int x;
  double y;
  std::string name;
};

struct Bar {
  Foo f;
  int z;
};

} // namespace demo
