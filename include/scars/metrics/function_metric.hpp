#pragma once

#include <cstddef>
#include <string>

#include "scars/parse/location.hpp"

namespace scars::metrics {

struct FunctionMetric {
    std::string name;  ///< "(anonymous)" when no name can be derived.
    parse::Location location;
    std::size_t complexity = 1;  ///< Cyclomatic complexity.
};

}  // namespace scars::metrics
