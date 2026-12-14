#pragma once

#include <tree_sitter/api.h>

#include <string_view>
#include <vector>

namespace scars::parse {

struct Visit {
    TSNode node;
    std::string_view type;
    std::string_view field;  ///< Field name within the parent, or empty.
    bool named;              ///< False for keywords and punctuation.
};

using Path = std::vector<Visit>;

/// Depth-first traversal without recursion, so deeply nested input cannot
/// overflow the stack. `enter` and `leave` receive the path from the root to
/// the current node, which is `path.back()`.
template <typename Enter, typename Leave>
void walk(TSNode root, Enter&& enter, Leave&& leave) {
    TSTreeCursor cursor = ts_tree_cursor_new(root);
    Path path;

    const auto push = [&] {
        const TSNode node = ts_tree_cursor_current_node(&cursor);
        const char* field = ts_tree_cursor_current_field_name(&cursor);
        path.push_back({node, ts_node_type(node), field != nullptr ? field : "",
                        ts_node_is_named(node)});
        enter(path);
    };

    push();
    while (!path.empty()) {
        if (ts_tree_cursor_goto_first_child(&cursor)) {
            push();
            continue;
        }
        while (!path.empty()) {
            leave(path);
            path.pop_back();
            if (path.empty()) break;
            if (ts_tree_cursor_goto_next_sibling(&cursor)) {
                push();
                break;
            }
            ts_tree_cursor_goto_parent(&cursor);
        }
    }
    ts_tree_cursor_delete(&cursor);
}

/// The child in a named field, or a null node.
inline TSNode child(TSNode node, std::string_view field) {
    return ts_node_child_by_field_name(node, field.data(),
                                       static_cast<std::uint32_t>(field.size()));
}

inline bool is_function_node(std::string_view type) {
    return type == "function_declaration" || type == "function_expression" ||
           type == "arrow_function" || type == "method_definition" ||
           type == "generator_function" || type == "generator_function_declaration";
}

}  // namespace scars::parse
