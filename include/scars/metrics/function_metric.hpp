#pragma once

#include <cstddef>
#include <string>

#include "scars/parse/location.hpp"

namespace scars::metrics {

struct FunctionMetric {
    std::string name;  ///< "(anonymous)" when no name can be derived.
    parse::Location location;
    std::size_t complexity = 1;  ///< Cyclomatic complexity.
    std::size_t fan_in = 0;      ///< Distinct callers in the call graph.
    std::size_t fan_out = 0;     ///< Distinct functions it calls.
    parse::Location end;         ///< Just past the function's last character.
};

}  // namespace scars::metrics
