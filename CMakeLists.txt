cmake_minimum_required(VERSION 3.20)
project(temp_match CXX)

# C++20 for std::format; Parlay itself needs C++17 or later
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to an optimized build if none is given
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Shared code: Image struct, loading, saving (image.cpp holds the stb implementation)
add_library(image src/image.cpp)
target_include_directories(image PUBLIC src)
target_include_directories(image PRIVATE external)   # for stb_image.h
target_compile_options(image PRIVATE -Wall -Wextra)

# One executable per program, all linking the shared library
add_executable(sequential apps/sequential.cpp)
target_link_libraries(sequential PRIVATE image)

# add_executable(parallel apps/parallel.cpp)
# # target_link_libraries(parallel PRIVATE image parlay)

# add_executable(checker apps/checker.cpp)
# target_link_libraries(checker PRIVATE image)