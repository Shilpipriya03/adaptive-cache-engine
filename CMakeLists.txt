cmake_minimum_required(VERSION 3.10)
project(AdaptiveCacheEngine CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

include_directories(${PROJECT_SOURCE_DIR}/include)

# Main demo executable
add_executable(cache_demo src/main.cpp)

# Benchmark executable
add_executable(benchmark benchmark/benchmark.cpp)

# Tests executable
add_executable(tests tests/tests.cpp)

enable_testing()
add_test(NAME UnitTests COMMAND tests)
