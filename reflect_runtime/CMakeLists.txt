add_library(reflect_runtime
  src/runtime.cpp
)
target_include_directories(reflect_runtime PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
