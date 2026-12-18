#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "scars/analysis/finding.hpp"
#include "scars/parse/location.hpp"

namespace scars::graph {

/// A function, or the top-level code of a file ("<module>").
struct CallNode {
    std::string file;
    std::string name;
    parse::Location location;
};

struct CallEdge {
    std::size_t caller;  ///< Index into CallGraph::nodes.
    std::size_t callee;
    std::size_t calls;  ///< Number of call sites.
    /// Potential if the call may reach something else at run time.
    analysis::Confidence confidence;
};

struct DynamicImport {
    std::string file;
    parse::Location location;
};

struct CallGraph {
    std::vector<CallNode> nodes;
    std::vector<CallEdge> edges;  ///< One per caller and callee pair.
    /// Call sites that could not be linked to a function, counted by reason.
    std::map<std::string, std::size_t> unresolved;
    std::size_t external_calls = 0;  ///< Calls to globals and packages.
    /// `new` on a class without a constructor: nothing to link to.
    std::size_t implicit_constructor_calls = 0;
    std::vector<DynamicImport> dynamic_imports;  ///< Target unknown until run time.

    std::size_t unresolved_calls() const {
        std::size_t total = 0;
        for (const auto& [reason, count] : unresolved) total += count;
        return total;
    }
};

}  // namespace scars::graph
