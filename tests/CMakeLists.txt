FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(scars_tests
    unit/file_discovery_test.cpp
    unit/parser_test.cpp
    unit/analyzer_test.cpp
    unit/rules_test.cpp
    unit/call_graph_test.cpp
    unit/reaching_definitions_test.cpp
    unit/filters_test.cpp
    unit/impact_test.cpp
    unit/constructs_test.cpp
    unit/call_graph_classes_test.cpp
    unit/cache_test.cpp
    unit/process_memory_test.cpp)
target_link_libraries(scars_tests PRIVATE
    scars_core
    nlohmann_json::nlohmann_json
    tree_sitter_core
    GTest::gtest_main)
# Some tests exercise internal analyses directly.
target_include_directories(scars_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(scars_tests PRIVATE
    SCARS_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
scars_set_warnings(scars_tests)
if(MINGW)
    target_link_options(scars_tests PRIVATE -static)
endif()

include(GoogleTest)
gtest_discover_tests(scars_tests)

# The program itself, end to end.
add_test(NAME cli_analyzes_a_project
    COMMAND scars analyze "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sample-project" --format json)
set_tests_properties(cli_analyzes_a_project PROPERTIES
    PASS_REGULAR_EXPRESSION "\"files_analyzed\": 4")
add_test(NAME cli_rejects_a_missing_path COMMAND scars analyze no-such-path)
set_tests_properties(cli_rejects_a_missing_path PROPERTIES WILL_FAIL TRUE)

# Filters on the command line. Fixture findings: UNUSED_IMPORT, UNUSED_VARIABLE (src),
# UNREACHABLE_CODE (src/lib) and DEAD_ASSIGNMENT (other).
set(FILTER_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/filters")
add_test(NAME cli_filters_by_category
    COMMAND scars analyze "${FILTER_FIXTURE}" --format json --category dead-code --category UNUSED_IMPORT)
set_tests_properties(cli_filters_by_category PROPERTIES
    PASS_REGULAR_EXPRESSION "\"findings_count\": 4")
add_test(NAME cli_filters_by_rule
    COMMAND scars analyze "${FILTER_FIXTURE}" --format json --category UNUSED_IMPORT)
set_tests_properties(cli_filters_by_rule PROPERTIES
    PASS_REGULAR_EXPRESSION "\"findings_count\": 1")
add_test(NAME cli_filters_by_file
    COMMAND scars analyze "${FILTER_FIXTURE}" --format json --file src/lib)
set_tests_properties(cli_filters_by_file PROPERTIES
    PASS_REGULAR_EXPRESSION "\"findings_count\": 1")
add_test(NAME cli_combines_filters
    COMMAND scars analyze "${FILTER_FIXTURE}" --format json --file src --severity medium)
set_tests_properties(cli_combines_filters PROPERTIES
    PASS_REGULAR_EXPRESSION "\"findings_count\": 2")
add_test(NAME cli_rejects_an_unknown_category
    COMMAND scars analyze "${FILTER_FIXTURE}" --category no-such-thing)
set_tests_properties(cli_rejects_an_unknown_category PROPERTIES WILL_FAIL TRUE)

# Ordering on the command line.
set(IMPACT_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/impact")
add_test(NAME cli_sorts_by_impact
    COMMAND scars analyze "${IMPACT_FIXTURE}" --sort impact)
set_tests_properties(cli_sorts_by_impact PROPERTIES
    PASS_REGULAR_EXPRESSION "estimated impact medium, 7.8")
add_test(NAME cli_sorts_by_file
    COMMAND scars analyze "${IMPACT_FIXTURE}" --format json --sort file)
set_tests_properties(cli_sorts_by_file PROPERTIES
    PASS_REGULAR_EXPRESSION "\"sorted_by\": \"file\"")
add_test(NAME cli_rejects_an_unknown_order
    COMMAND scars analyze "${IMPACT_FIXTURE}" --sort loudest)
set_tests_properties(cli_rejects_an_unknown_order PROPERTIES WILL_FAIL TRUE)

# Construct counts in the terminal report.
add_test(NAME cli_lists_constructs_with_metrics
    COMMAND scars analyze "${IMPACT_FIXTURE}" --metrics)
set_tests_properties(cli_lists_constructs_with_metrics PROPERTIES
    PASS_REGULAR_EXPRESSION "Constructs:.*loops +3")

# The listing of callers and callees.
add_test(NAME cli_lists_function_dependencies
    COMMAND scars analyze "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/path-aliases" --calls)
set_tests_properties(cli_lists_function_dependencies PROPERTIES
    PASS_REGULAR_EXPRESSION "Function dependencies:.*src/app.ts:9 run.*calls: +shared/format.ts:1 format")

# The cache on the command line: a second run reuses everything, and a cache inside
# the analyzed folder is refused.
set(CACHE_FOLDER "${CMAKE_CURRENT_BINARY_DIR}/cli-cache")
add_test(NAME cli_cache_cold_run
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${CACHE_FOLDER}")
add_test(NAME cli_cache_first_run
    COMMAND scars analyze "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/impact" --cache "${CACHE_FOLDER}")
set_tests_properties(cli_cache_first_run PROPERTIES
    DEPENDS cli_cache_cold_run PASS_REGULAR_EXPRESSION "Cache: +0 reused, 4 analyzed")
add_test(NAME cli_cache_second_run
    COMMAND scars analyze "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/impact" --cache "${CACHE_FOLDER}")
set_tests_properties(cli_cache_second_run PROPERTIES
    DEPENDS cli_cache_first_run PASS_REGULAR_EXPRESSION "Cache: +4 reused, 0 analyzed")
add_test(NAME cli_cache_inside_project_is_refused
    COMMAND scars analyze "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/impact"
            --cache "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/impact/.cache")
set_tests_properties(cli_cache_inside_project_is_refused PROPERTIES WILL_FAIL TRUE)
