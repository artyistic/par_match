cmake_minimum_required(VERSION 3.20)
project(temp_match CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# C++20 for std::format; Parlay itself needs C++17 or later
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to an optimized build if none is given
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(WARNINGS -Wall -Wextra)

include(FetchContent)
FetchContent_Declare(parlaylib
  GIT_REPOSITORY  https://github.com/cmuparlay/parlaylib.git
  GIT_TAG         master
)
FetchContent_MakeAvailable(parlaylib)

# Image struct, loading, saving (stb lives here)
add_library(image src/image.cpp)
target_include_directories(image PUBLIC src)
target_include_directories(image PRIVATE external)   # for stb headers
target_compile_options(image PRIVATE ${WARNINGS})

# Shared matching code: MatchResult, cost function, helpers
add_library(match src/match.cpp)
target_link_libraries(match PUBLIC image)
target_compile_options(match PRIVATE ${WARNINGS})

# Sequential matcher
add_library(sequential src/sequential.cpp)
target_link_libraries(sequential PUBLIC match)
target_compile_options(sequential PRIVATE ${WARNINGS})

# Parallel matcher (enable once Parlay is set up)
add_library(parallel src/parallel.cpp)
target_link_libraries(parallel PUBLIC match PRIVATE parlay)
target_compile_options(parallel PRIVATE ${WARNINGS})

add_executable(checker apps/checker.cpp)
target_link_libraries(checker PRIVATE sequential)
target_link_libraries(checker PRIVATE parallel)
target_compile_options(checker PRIVATE ${WARNINGS})

add_executable(sanity apps/sanity-check.cpp)
target_link_libraries(sanity PRIVATE sequential)
target_link_libraries(sanity PRIVATE parallel)
target_compile_options(sanity PRIVATE ${WARNINGS})