#pragma once

#include "scars/analysis/analyzer.hpp"

namespace scars::analysis {

/// Estimates the impact of every finding in the file. The callers of each function
/// must already be known, so this runs after the call graph is linked.
///
/// score = rule weight x (1 + loops around the finding) x (1 + log2(1 + callers))
///
/// A rule's weight reflects how harmful its kind of problem is. Loops multiply the
/// score because the code around them runs many times, and callers because more
/// code depends on the function.
void estimate_impact(FileResult& file);

}  // namespace scars::analysis
