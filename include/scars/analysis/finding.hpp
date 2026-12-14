#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "scars/parse/location.hpp"

namespace scars::analysis {

/// Ordered from least to most severe, so levels can be compared.
enum class Severity { Informational, Low, Medium, High, Critical };

/// Potential findings need a developer to verify them (NFR-016).
enum class Confidence { Potential, Confirmed };

std::string_view to_string(Severity severity);
std::string_view to_string(Confidence confidence);
std::optional<Severity> parse_severity(std::string_view text);

struct Finding {
    std::string rule;  ///< Stable identifier such as UNUSED_VARIABLE.
    std::string file;  ///< Relative to the analysis root.
    parse::Location location;
    Severity severity = Severity::Informational;
    Confidence confidence = Confidence::Potential;
    std::string description;
    std::string suggestion;
};

}  // namespace scars::analysis
