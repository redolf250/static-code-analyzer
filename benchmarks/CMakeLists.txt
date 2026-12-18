# Google Benchmark, fetched only when the benchmarks are asked for.
FetchContent_Declare(benchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(benchmark)

add_executable(scars_benchmarks pipeline_benchmark.cpp)
target_link_libraries(scars_benchmarks PRIVATE
    scars_core
    tree_sitter_core
    nlohmann_json::nlohmann_json
    benchmark::benchmark)
# The benchmarks time internal stages, so they see the private headers.
target_include_directories(scars_benchmarks PRIVATE "${PROJECT_SOURCE_DIR}/src")
if(MINGW)
    target_link_options(scars_benchmarks PRIVATE -static)
endif()
