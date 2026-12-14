#include "scars/analysis/finding.hpp"

#include <array>

namespace scars::analysis {
namespace {

constexpr std::array<std::string_view, 5> severity_names = {"informational", "low", "medium",
                                                            "high", "critical"};

}  // namespace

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
