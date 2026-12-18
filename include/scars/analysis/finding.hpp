#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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

/// A rough estimate of how much a finding matters, from how risky the kind of
/// problem is, how deeply it sits in loops, and how many callers its function has.
/// It is a heuristic, not a measurement.
struct Impact {
    double score = 0;
    std::size_t loop_depth = 0;  ///< Loops around it inside its function.
    std::size_t callers = 0;     ///< Callers of its function.
};

/// "low", "medium" or "high".
std::string_view impact_level(double score);

struct Finding {
    std::string rule;  ///< Stable identifier such as UNUSED_VARIABLE.
    std::string file;  ///< Relative to the analysis root.
    parse::Location location;
    Severity severity = Severity::Informational;
    Confidence confidence = Confidence::Potential;
    std::string description;
    std::string suggestion;
    Impact impact;  ///< Filled in once the call graph is known.

    Finding() = default;
    Finding(std::string rule_id, std::string file_path, parse::Location where, Severity level,
            Confidence certainty, std::string what, std::string advice)
        : rule(std::move(rule_id)),
          file(std::move(file_path)),
          location(where),
          severity(level),
          confidence(certainty),
          description(std::move(what)),
          suggestion(std::move(advice)) {}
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
