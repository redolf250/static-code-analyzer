#pragma once

#include <tree_sitter/api.h>

#include <string>
#include <string_view>
#include <utility>

#include "scars/parse/location.hpp"

namespace scars::parse {

/// A tree-sitter tree together with the exact text it was parsed from.
class SyntaxTree {
public:
    SyntaxTree(std::string source, TSTree* tree) : source_(std::move(source)), tree_(tree) {}
    ~SyntaxTree() { ts_tree_delete(tree_); }
    SyntaxTree(const SyntaxTree&) = delete;
    SyntaxTree& operator=(const SyntaxTree&) = delete;

    TSNode root() const { return ts_tree_root_node(tree_); }

    std::string_view text(TSNode node) const {
        const std::uint32_t start = ts_node_start_byte(node);
        return std::string_view(source_).substr(start, ts_node_end_byte(node) - start);
    }

    /// Cheap when called for nodes in source order, even on very long lines.
    /// Not safe to call from several threads.
    Location location(TSNode node) const;

private:
    std::string source_;
    TSTree* tree_;
    // The last position looked up.
    mutable std::uint32_t row_ = 0;
    mutable std::size_t byte_ = 0;
    mutable std::uint32_t column_ = 1;
};

}  // namespace scars::parse
