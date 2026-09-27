cmake_minimum_required(VERSION 3.10)
project(opt-compilation-tech)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

add_compile_definitions(DEBUG)

add_executable(graph_test src/main.cpp)