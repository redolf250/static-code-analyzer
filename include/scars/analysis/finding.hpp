#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "scars/parse/location.hpp"

namespace scars::analysis {

/// Ordered from least to most severe, so levels can be compared.
enum class Severity { Informational, Low, Medium, High, Critical };

/// Potential findings need a developer to verify them (NFR-016).
enum class Confidence { Potential, Confirmed };

std::string_view to_string(Severity severity);
std::string_view to_string(Confidence confidence);
std::optional<Severity> parse_severity(std::string_view text);

/// Every rule belongs to one category: dead-code, complexity, performance,
/// correctness or structure. Empty for an unknown rule.
std::string_view category_of(std::string_view rule);

/// A category name or a rule identifier that `--category` accepts.
bool is_known_category_or_rule(std::string_view name);

struct Finding {
    std::string rule;  ///< Stable identifier such as UNUSED_VARIABLE.
    std::string file;  ///< Relative to the analysis root.
    parse::Location location;
    Severity severity = Severity::Informational;
    Confidence confidence = Confidence::Potential;
    std::string description;
    std::string suggestion;
};

/// Selects findings to report. Different criteria must all hold; the values of one
/// criterion are alternatives. An empty list does not restrict anything.
struct FindingFilter {
    Severity minimum_severity = Severity::Informational;
    std::vector<std::string> categories;  ///< Category names or rule identifiers.
    std::vector<std::string> files;       ///< Files or directories, relative to the root.

    bool active() const {
        return minimum_severity != Severity::Informational || !categories.empty() ||
               !files.empty();
    }
    bool matches(const Finding& finding) const;
};

}  // namespace scars::analysis
