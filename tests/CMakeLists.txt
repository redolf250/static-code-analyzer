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
    unit/reaching_definitions_test.cpp)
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
