#include "scars/analysis/finding.hpp"

#include <algorithm>
#include <array>

namespace scars::analysis {
namespace {

constexpr std::array<std::string_view, 5> severity_names = {"informational", "low", "medium",
                                                            "high", "critical"};

struct RuleCategory {
    std::string_view rule;
    std::string_view category;
};

constexpr std::array<RuleCategory, 8> rule_categories = {{
    {"UNUSED_VARIABLE", "dead-code"},
    {"UNUSED_IMPORT", "dead-code"},
    {"UNREACHABLE_CODE", "dead-code"},
    {"DEAD_ASSIGNMENT", "dead-code"},
    {"HIGH_COMPLEXITY", "complexity"},
    {"REDUNDANT_COMPUTATION", "performance"},
    {"UNINITIALIZED_VARIABLE", "correctness"},
    {"RECURSIVE_FUNCTION", "structure"},
}};

/// Forward slashes, no leading "./" and no trailing slash.
std::string normalized(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    while (path.starts_with("./")) path.erase(0, 2);
    while (path.size() > 1 && path.ends_with('/')) path.pop_back();
    return path;
}

bool within(const std::string& file, const std::string& prefix) {
    if (prefix == "." || prefix.empty()) return true;
    return file == prefix || (file.size() > prefix.size() && file.starts_with(prefix) &&
                              file[prefix.size()] == '/');
}

}  // namespace

std::string_view category_of(std::string_view rule) {
    for (const RuleCategory& entry : rule_categories) {
        if (entry.rule == rule) return entry.category;
    }
    return {};
}

bool is_known_category_or_rule(std::string_view name) {
    return std::any_of(rule_categories.begin(), rule_categories.end(),
                       [&](const RuleCategory& entry) {
                           return entry.rule == name || entry.category == name;
                       });
}

bool FindingFilter::matches(const Finding& finding) const {
    if (finding.severity < minimum_severity) return false;
    if (!categories.empty()) {
        const std::string_view category = category_of(finding.rule);
        const bool found = std::any_of(categories.begin(), categories.end(),
                                       [&](const std::string& wanted) {
                                           return wanted == finding.rule || wanted == category;
                                       });
        if (!found) return false;
    }
    if (!files.empty()) {
        const std::string file = normalized(finding.file);
        const bool found = std::any_of(files.begin(), files.end(), [&](const std::string& wanted) {
            return within(file, normalized(wanted));
        });
        if (!found) return false;
    }
    return true;
}

std::string_view to_string(Severity severity) {
    return severity_names[static_cast<std::size_t>(severity)];
}

std::string_view to_string(Confidence confidence) {
    return confidence == Confidence::Confirmed ? "confirmed" : "potential";
}

std::optional<Severity> parse_severity(std::string_view text) {
    for (std::size_t i = 0; i < severity_names.size(); ++i) {
        if (severity_names[i] == text) return static_cast<Severity>(i);
    }
    return std::nullopt;
}

}  // namespace scars::analysis
