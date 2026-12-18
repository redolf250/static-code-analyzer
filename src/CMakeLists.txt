add_library(scars_core STATIC
    core/path_utils.cpp
    core/process_memory.cpp
    ingest/file_discovery.cpp
    parse/parser.cpp
    analysis/analyzer.cpp
    analysis/finding.cpp
    analysis/rules/registry.cpp
    analysis/rules/unused_declaration_rule.cpp
    analysis/rules/complexity_rule.cpp
    analysis/rules/unreachable_code_rule.cpp
    analysis/rules/dead_assignment_rule.cpp
    analysis/rules/redundant_computation_rule.cpp
    analysis/rules/uninitialized_variable_rule.cpp
    analysis/reaching_definitions.cpp
    analysis/impact.cpp
    analysis/file_cache.cpp
    graph/module_aliases.cpp
    graph/control_flow_graph.cpp
    graph/call_summary.cpp
    graph/call_linker.cpp
    semantic/semantic_model.cpp
    metrics/complexity.cpp
    report/json_report.cpp
    report/terminal_report.cpp)

target_include_directories(scars_core
    PUBLIC "${PROJECT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(scars_core PUBLIC cxx_std_20)
target_compile_definitions(scars_core PRIVATE SCARS_VERSION="${PROJECT_VERSION}")
target_link_libraries(scars_core PRIVATE
    tree_sitter_core
    grammar_javascript
    grammar_typescript
    grammar_tsx
    nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(scars_core PRIVATE psapi)  # Peak memory use.
endif()
scars_set_warnings(scars_core)
