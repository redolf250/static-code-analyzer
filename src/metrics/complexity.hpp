#pragma once

#include <vector>

#include "parse/syntax_tree.hpp"
#include "scars/metrics/function_metric.hpp"

namespace scars::metrics {

/// Cyclomatic complexity of every function, in source order. Decisions inside a
/// nested function count only toward that function.
std::vector<FunctionMetric> measure(const parse::SyntaxTree& tree);

/// The extent of every loop (`for`, `for...in/of`, `while`, `do`), in source order.
std::vector<parse::Range> find_loops(const parse::SyntaxTree& tree);

}  // namespace scars::metrics
