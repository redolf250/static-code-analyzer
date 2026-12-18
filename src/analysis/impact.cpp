#include "analysis/impact.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace scars::analysis {
namespace {

constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

double weight_of(std::string_view rule) {
    if (rule == "UNINITIALIZED_VARIABLE") return 5;
    if (rule == "HIGH_COMPLEXITY") return 3;
    if (rule == "REDUNDANT_COMPUTATION" || rule == "UNREACHABLE_CODE" ||
        rule == "DEAD_ASSIGNMENT") {
        return 2;
    }
    return 1;  // Unused declarations and recursion.
}

/// Finds the innermost range around a point among ranges sorted by their start,
/// where ranges either nest or do not overlap.
class Nesting {
public:
    explicit Nesting(std::vector<parse::Range> ranges) : ranges_(std::move(ranges)) {
        parent_.assign(ranges_.size(), none);
        depth_.assign(ranges_.size(), 1);
        std::vector<std::size_t> open;
        for (std::size_t i = 0; i < ranges_.size(); ++i) {
            while (!open.empty() && ranges_[open.back()].end < ranges_[i].begin) open.pop_back();
            if (!open.empty()) {
                parent_[i] = open.back();
                depth_[i] = depth_[open.back()] + 1;
            }
            open.push_back(i);
        }
    }

    /// Index of the innermost range containing the point, or `none`.
    std::size_t innermost(const parse::Location& point) const {
        const auto after = std::upper_bound(
            ranges_.begin(), ranges_.end(), point,
            [](const parse::Location& p, const parse::Range& r) { return p < r.begin; });
        std::size_t i = after == ranges_.begin()
                            ? none
                            : static_cast<std::size_t>(after - ranges_.begin()) - 1;
        while (i != none && ranges_[i].end < point) i = parent_[i];
        return i;
    }

    /// How many ranges contain the point.
    std::size_t depth_at(const parse::Location& point) const {
        const std::size_t i = innermost(point);
        return i == none ? 0 : depth_[i];
    }

private:
    std::vector<parse::Range> ranges_;
    std::vector<std::size_t> parent_;
    std::vector<std::size_t> depth_;
};

}  // namespace

std::string_view impact_level(double score) {
    if (score < 2) return "low";
    return score < 8 ? "medium" : "high";
}

void estimate_impact(FileResult& file) {
    if (file.findings.empty()) return;

    std::vector<parse::Range> extents;
    for (const metrics::FunctionMetric& function : file.functions) {
        extents.push_back({function.location, function.end});
    }
    const Nesting functions(std::move(extents));
    const Nesting loops(file.loops);

    for (Finding& finding : file.findings) {
        const std::size_t function = functions.innermost(finding.location);
        std::size_t depth = loops.depth_at(finding.location);
        std::size_t callers = 0;
        if (function != none) {
            // Loops that surround the function itself do not count.
            depth -= std::min(depth, loops.depth_at(file.functions[function].location));
            callers = file.functions[function].fan_in;
        }
        const double raw = weight_of(finding.rule) * static_cast<double>(1 + depth) *
                           (1 + std::log2(1 + static_cast<double>(callers)));
        finding.impact = {std::round(raw * 10) / 10, depth, callers};
    }
}

}  // namespace scars::analysis
