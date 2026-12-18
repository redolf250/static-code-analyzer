#include "analysis/rules/rule.hpp"

namespace scars::analysis {

std::vector<std::unique_ptr<Rule>> default_rules() {
    std::vector<std::unique_ptr<Rule>> rules;
    rules.push_back(make_unused_declaration_rule());
    rules.push_back(make_complexity_rule());
    rules.push_back(make_unreachable_code_rule());
    rules.push_back(make_dead_assignment_rule());
    rules.push_back(make_redundant_computation_rule());
    rules.push_back(make_uninitialized_variable_rule());
    return rules;
}

}  // namespace scars::analysis
