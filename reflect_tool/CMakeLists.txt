find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)

add_executable(reflect_tool src/main.cpp)

target_include_directories(reflect_tool PRIVATE
  ${LLVM_INCLUDE_DIRS}
  ${CLANG_INCLUDE_DIRS}
)

llvm_map_components_to_libnames(LLVM_LIBS support core option)

target_link_libraries(reflect_tool PRIVATE
  ${LLVM_LIBS}
  clangTooling
  clangBasic
  clangAST
  clangFrontend
)
