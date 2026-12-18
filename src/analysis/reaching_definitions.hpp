#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "graph/control_flow_graph.hpp"
#include "scars/parse/location.hpp"
#include "semantic/semantic_model.hpp"

namespace scars::analysis {

struct Definition {
    enum class Kind {
        Assignment,     ///< A value stored by the code.
        Undefined,      ///< `var` before its first assignment, or `let x;` itself.
        Uninitialized,  ///< `let` or `const` before its declaration (the dead zone).
    };
    Kind kind;
    std::uint32_t position;  ///< Start byte of the assigned name; 0 for the other kinds.
};

/// A read of a variable, with every definition that can supply its value.
struct ReachingRead {
    std::size_t symbol;
    parse::Location location;
    std::vector<Definition> definitions;  ///< Never empty.
};

/// Reaching-definitions analysis of one function, for its local variables.
///
/// Parameters, imports, captured variables and variables assigned inside `try`
/// are left out, as are reads that cannot be reached. Returns nothing if the
/// function is too large to analyze within a fixed memory budget.
std::optional<std::vector<ReachingRead>> reaching_definitions(
    const semantic::Model& model, const graph::ControlFlowGraph& graph);

}  // namespace scars::analysis
