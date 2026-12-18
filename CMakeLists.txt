cmake_minimum_required(VERSION 3.25)
project(scars VERSION 0.1.0 DESCRIPTION "Static Code Analysis and Recommendation System"
        LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SCARS_BUILD_TESTS "Build the unit tests" ON)
option(SCARS_BUILD_BENCHMARKS "Build the benchmarks (use a Release build)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)
include(CompilerWarnings)

add_subdirectory(src)
add_subdirectory(apps/scars)

if(SCARS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(SCARS_BUILD_BENCHMARKS)
    # Timings from an unoptimized build say nothing about the analyzer.
    if(CMAKE_BUILD_TYPE AND NOT CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo|MinSizeRel)$")
        message(WARNING "Benchmarks should be built as Release, not ${CMAKE_BUILD_TYPE}")
    endif()
    add_subdirectory(benchmarks)
endif()
