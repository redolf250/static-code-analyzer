#include "analysis/rules/rule.hpp"

namespace scars::analysis {
namespace {

// McCabe's suggested limit, and twice that.
constexpr std::size_t complexity_limit = 10;
constexpr std::size_t high_complexity_limit = 20;

class ComplexityRule final : public Rule {
public:
    void run(const FileContext& file, std::vector<Finding>& findings) const override {
        for (const metrics::FunctionMetric& function : file.functions) {
            if (function.complexity <= complexity_limit) continue;
            findings.push_back(
                {"HIGH_COMPLEXITY", file.path, function.location,
                 function.complexity > high_complexity_limit ? Severity::High : Severity::Medium,
                 Confidence::Confirmed,
                 "Function '" + function.name + "' has cyclomatic complexity " +
                     std::to_string(function.complexity) + " (limit " +
                     std::to_string(complexity_limit) + ").",
                 "Split it into smaller functions or simplify its branches."});
        }
    }
};

}  // namespace

std::unique_ptr<Rule> make_complexity_rule() { return std::make_unique<ComplexityRule>(); }

}  // namespace scars::analysis
