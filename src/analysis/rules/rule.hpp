#pragma once

#include <memory>
#include <string>
#include <vector>

#include "graph/control_flow_graph.hpp"
#include "parse/syntax_tree.hpp"
#include "scars/analysis/finding.hpp"
#include "scars/metrics/function_metric.hpp"
#include "semantic/semantic_model.hpp"

namespace scars::analysis {

/// Everything a rule may inspect about one syntactically valid file.
struct FileContext {
    const std::string& path;
    const semantic::Model& model;
    const std::vector<metrics::FunctionMetric>& functions;
    const parse::SyntaxTree& tree;
    const std::vector<graph::ControlFlowGraph>& graphs;
};

class Rule {
public:
    virtual ~Rule() = default;
    virtual void run(const FileContext& file, std::vector<Finding>& findings) const = 0;
};

std::unique_ptr<Rule> make_unused_declaration_rule();
std::unique_ptr<Rule> make_complexity_rule();
std::unique_ptr<Rule> make_unreachable_code_rule();
std::unique_ptr<Rule> make_dead_assignment_rule();
std::unique_ptr<Rule> make_redundant_computation_rule();
std::unique_ptr<Rule> make_uninitialized_variable_rule();

/// New rules are registered here.
std::vector<std::unique_ptr<Rule>> default_rules();

}  // namespace scars::analysis
