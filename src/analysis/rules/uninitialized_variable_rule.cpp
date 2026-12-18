#include <algorithm>
#include <unordered_set>

#include "analysis/reaching_definitions.hpp"
#include "analysis/rules/rule.hpp"

namespace scars::analysis {
namespace {

using Kind = Definition::Kind;

/// UNINITIALIZED_VARIABLE: a read where every value that can arrive is "not
/// assigned yet". Reads that only might be unassigned are common and often
/// deliberate, so they are not reported.
class UninitializedVariableRule final : public Rule {
public:
    void run(const FileContext& file, std::vector<Finding>& findings) const override {
        for (const graph::ControlFlowGraph& graph : file.graphs) {
            if (!graph.complete) continue;
            const auto reads = reaching_definitions(file.model, graph);
            if (!reads) continue;

            std::vector<const ReachingRead*> definite;
            for (const ReachingRead& read : *reads) {
                const bool assigned = std::any_of(
                    read.definitions.begin(), read.definitions.end(),
                    [](const Definition& d) { return d.kind == Kind::Assignment; });
                if (!assigned) definite.push_back(&read);
            }
            std::sort(definite.begin(), definite.end(),
                      [](const ReachingRead* a, const ReachingRead* b) {
                          return std::tie(a->location.line, a->location.column) <
                                 std::tie(b->location.line, b->location.column);
                      });

            // One report per variable is enough to find the problem.
            std::unordered_set<std::size_t> reported;
            for (const ReachingRead* read : definite) {
                if (!reported.insert(read->symbol).second) continue;
                const std::string& name = file.model.symbols[read->symbol].name;
                const bool dead_zone =
                    std::all_of(read->definitions.begin(), read->definitions.end(),
                                [](const Definition& d) { return d.kind == Kind::Uninitialized; });
                if (dead_zone) {
                    findings.push_back(
                        {"UNINITIALIZED_VARIABLE", file.path, read->location, Severity::High,
                         Confidence::Confirmed,
                         "'" + name + "' is read before its declaration, which throws a "
                                      "ReferenceError.",
                         "Move the declaration above its first use."});
                } else {
                    findings.push_back(
                        {"UNINITIALIZED_VARIABLE", file.path, read->location, Severity::Medium,
                         Confidence::Potential,
                         "'" + name + "' is read before anything is assigned to it, so it is "
                                      "always undefined.",
                         "Assign a value first, or remove the read."});
                }
            }
        }
    }
};

}  // namespace

std::unique_ptr<Rule> make_uninitialized_variable_rule() {
    return std::make_unique<UninitializedVariableRule>();
}

}  // namespace scars::analysis
