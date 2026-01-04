add_executable(demo
  main.cpp
  foo.hpp
)

target_link_libraries(demo PRIVATE reflect_runtime)
target_include_directories(demo PRIVATE
  ${CMAKE_SOURCE_DIR}/reflect_runtime/include
  ${CMAKE_CURRENT_SOURCE_DIR}
)



# Generate reflection cpp for this demo target from main.cpp (PoC).
set(GEN_CPP "${CMAKE_CURRENT_BINARY_DIR}/demo.reflect.cpp")

add_custom_command(
  OUTPUT "${GEN_CPP}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}"

  # Use the exact built tool binary (not PATH)
  COMMAND "$<TARGET_FILE:reflect_tool>"
          -p "${CMAKE_BINARY_DIR}"
          --out "${GEN_CPP}"
          "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp"

  DEPENDS reflect_tool
          "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp"
          "${CMAKE_CURRENT_SOURCE_DIR}/foo.hpp"

  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  VERBATIM
)

target_sources(demo PRIVATE "${GEN_CPP}")
