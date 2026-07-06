cmake_minimum_required(VERSION 3.13)

project(l25bridge CXX)

set(CMAKE_CXX_FLAGS "-std=gnu++20 -Wall -O3 -gdwarf-2")

include_directories("${CMAKE_CURRENT_SOURCE_DIR}/src")
add_subdirectory(src)
