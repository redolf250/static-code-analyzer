#include <algorithm>
#include <string_view>

#include "analysis/rules/rule.hpp"
#include "parse/walk.hpp"

namespace scars::analysis {
namespace {

/// Statements that still take effect although control never reaches them.
bool is_hoisted_or_type_only(TSNode node) {
    std::string_view type = ts_node_type(node);
    if (type == "export_statement") {
        const TSNode declaration = parse::child(node, "declaration");
        if (!ts_node_is_null(declaration)) {
            node = declaration;
            type = ts_node_type(node);
        }
    }
    if (type == "import_statement" || type == "function_declaration" ||
        type == "generator_function_declaration" || type == "function_signature" || type == "interface_declaration" ||
        type == "type_alias_declaration" || type == "ambient_declaration" ||
        type == "empty_statement") {
        return true;
    }
    if (type != "variable_declaration") return false;  // `var`
    const std::uint32_t count = ts_node_named_child_count(node);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!ts_node_is_null(parse::child(ts_node_named_child(node, i), "value"))) return false;
    }
    return true;
}

class UnreachableCodeRule final : public Rule {
public:
    void run(const FileContext& file, std::vector<Finding>& findings) const override {
        std::vector<graph::Statement> dead;
        for (const graph::ControlFlowGraph& graph : file.graphs) {
            if (!graph.complete) continue;
            const std::vector<bool> reachable = graph.reachable();
            for (std::size_t i = 0; i < graph.blocks.size(); ++i) {
                if (reachable[i]) continue;
                for (const graph::Statement& statement : graph.blocks[i].statements) {
                    if (!is_hoisted_or_type_only(statement.node)) dead.push_back(statement);
                }
            }
        }
        std::sort(dead.begin(), dead.end(),
                  [](const graph::Statement& a, const graph::Statement& b) {
                      return ts_node_start_byte(a.node) < ts_node_start_byte(b.node);
                  });

        // One finding per dead region: the first statement covers the rest of its list.
        std::uint32_t covered_to = 0;
        for (const graph::Statement& statement : dead) {
            if (ts_node_start_byte(statement.node) < covered_to) continue;
            covered_to = statement.list_end;
            findings.push_back({"UNREACHABLE_CODE", file.path, file.tree.location(statement.node),
                                Severity::Medium, Confidence::Confirmed,
                                "Code can never be executed.",
                                "Remove it, or fix the control flow that skips it."});
        }
    }
};

}  // namespace

std::unique_ptr<Rule> make_unreachable_code_rule() {
    return std::make_unique<UnreachableCodeRule>();
}

}  // namespace scars::analysis
