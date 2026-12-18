# CMake sample
cmake_minimum_required(VERSION 3.20)
project(Demo LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
add_executable(demo main.cpp)
if(WIN32)
  target_compile_definitions(demo PRIVATE UNICODE)
endif()
