include(FetchContent)

# The tree-sitter repositories are only downloaded; the targets are declared
# below. SOURCE_SUBDIR names a directory that does not exist so that
# FetchContent_MakeAvailable skips their own CMakeLists.txt.
function(scars_declare_sources name repository tag)
    FetchContent_Declare(${name}
        URL "https://github.com/${repository}/archive/refs/tags/${tag}.tar.gz"
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE
        SOURCE_SUBDIR scars-no-cmake)
endfunction()

scars_declare_sources(tree_sitter tree-sitter/tree-sitter v0.27.3)
scars_declare_sources(ts_javascript tree-sitter/tree-sitter-javascript v0.25.0)
scars_declare_sources(ts_typescript tree-sitter/tree-sitter-typescript v0.23.2)

FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE)

FetchContent_MakeAvailable(tree_sitter ts_javascript ts_typescript nlohmann_json)

add_library(tree_sitter_core STATIC "${tree_sitter_SOURCE_DIR}/lib/src/lib.c")
target_include_directories(tree_sitter_core
    SYSTEM PUBLIC "${tree_sitter_SOURCE_DIR}/lib/include"
    PRIVATE "${tree_sitter_SOURCE_DIR}/lib/src")
# lib.c uses POSIX functions such as fdopen that strict C11 hides.
set_target_properties(tree_sitter_core PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)

function(scars_add_grammar name source_dir)
    add_library(${name} STATIC
        "${source_dir}/parser.c"
        "${source_dir}/scanner.c")
    target_include_directories(${name} PRIVATE "${source_dir}")
    set_target_properties(${name} PROPERTIES C_STANDARD 11)
endfunction()

scars_add_grammar(grammar_javascript "${ts_javascript_SOURCE_DIR}/src")
scars_add_grammar(grammar_typescript "${ts_typescript_SOURCE_DIR}/typescript/src")
scars_add_grammar(grammar_tsx "${ts_typescript_SOURCE_DIR}/tsx/src")
