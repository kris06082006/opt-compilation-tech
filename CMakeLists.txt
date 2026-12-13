cmake_minimum_required(VERSION 3.10)
project(opt-compilation-tech)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

add_compile_definitions(DEBUG)

add_executable(test src/main.cpp)

find_package(Catch2 3 REQUIRED)

add_executable(unit_tests tests/test_graph.cpp tests/test_tree.cpp)

target_link_libraries(unit_tests PRIVATE Catch2::Catch2WithMain)