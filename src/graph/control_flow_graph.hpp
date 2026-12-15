#pragma once

#include <cstddef>
#include <vector>

#include "parse/syntax_tree.hpp"

namespace scars::graph {

struct Statement {
    TSNode node;
    std::uint32_t list_end;  ///< End byte of the statement list that holds it.
};

/// Source range of an expression or simple statement that a block evaluates.
struct Evaluation {
    std::uint32_t begin;
    std::uint32_t end;
    bool in_try;  ///< Inside a `try` that has a handler or `finally`.
    TSNode node;
};

struct BasicBlock {
    std::vector<Statement> statements;  ///< Statements that start in this block.
    std::vector<Evaluation> evaluations;  ///< In execution order.
    std::vector<std::size_t> successors;
};

/// Statement-level control flow of one function, or of the top level of a file.
/// Branches within an expression (`&&`, `?:`) are not split into blocks, and
/// only `throw` and `try` model exceptions.
struct ControlFlowGraph {
    static constexpr std::size_t entry = 0;
    static constexpr std::size_t exit = 1;

    const void* owner = nullptr;  ///< Node id of the function or program.
    std::vector<BasicBlock> blocks;
    /// False if the statements nest too deeply to be modelled; do not use it.
    bool complete = true;

    std::vector<bool> reachable() const;
    /// Blocks and edges, ignoring empty blocks that nothing can reach.
    std::size_t node_count() const;
    std::size_t edge_count() const;
};

/// One graph for the file's top level and one for every function.
std::vector<ControlFlowGraph> build_control_flow(const parse::SyntaxTree& tree);

}  // namespace scars::graph
