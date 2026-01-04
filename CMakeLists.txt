cmake_minimum_required(VERSION 3.20)
project(reflect_poc LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_subdirectory(reflect_runtime)
add_subdirectory(reflect_tool)
add_subdirectory(examples/demo)
