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

    /// Where the node ends. Cheap when called in source order of the ends, which
    /// is the order in which a traversal leaves nodes.
    Location end_location(TSNode node) const;

private:
    /// The last position looked up.
    struct Memo {
        std::uint32_t row = 0;
        std::size_t byte = 0;
        std::uint32_t column = 1;
    };
    Location locate(Memo& memo, TSPoint point, std::size_t byte) const;

    std::string source_;
    TSTree* tree_;
    mutable Memo start_;
    mutable Memo end_;
};

}  // namespace scars::parse
