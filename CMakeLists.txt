cmake_minimum_required(VERSION 3.25)
project(scars VERSION 0.1.0 DESCRIPTION "Static Code Analysis and Recommendation System"
        LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SCARS_BUILD_TESTS "Build the unit tests" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)
include(CompilerWarnings)

add_subdirectory(src)
add_subdirectory(apps/scars)

if(SCARS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
