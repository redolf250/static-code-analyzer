#include <algorithm>
#include <cstdint>
#include <tuple>
#include <unordered_map>

#include "analysis/rules/rule.hpp"

namespace scars::analysis {
namespace {

/// One access to a tracked variable, in evaluation order within its block.
struct Event {
    const semantic::Access* access;
    std::size_t variable;  ///< Dense index within the graph.
    bool in_try;
};

using Set = std::vector<std::uint64_t>;

bool contains(const Set& set, std::size_t i) { return (set[i / 64] >> (i % 64)) & 1U; }
void insert(Set& set, std::size_t i) { set[i / 64] |= std::uint64_t{1} << (i % 64); }
void erase(Set& set, std::size_t i) { set[i / 64] &= ~(std::uint64_t{1} << (i % 64)); }

/// Moves `live` backwards over one access.
void step(Set& live, const Event& event) {
    if (event.access->kills) erase(live, event.variable);
    if (event.access->use) insert(live, event.variable);
}

/// Variables whose assignments can be judged from their own function's graph.
bool trackable(const semantic::Model& model, const semantic::Symbol& symbol) {
    return symbol.kind == semantic::SymbolKind::Variable && symbol.reads > 0 &&
           !symbol.captured && !symbol.exported && !symbol.ambient &&
           !symbol.name.starts_with('_') && !model.dynamic_scopes[symbol.scope] &&
           (symbol.scope != 0 || model.is_module);
}

/// Live-variable analysis of one function, reporting values nothing reads.
void analyze_graph(const FileContext& file, const graph::ControlFlowGraph& graph,
                   std::vector<Finding>& findings) {
    const std::vector<semantic::Access>& accesses = file.model.accesses;
    std::unordered_map<std::size_t, std::size_t> variables;  // Symbol to dense index.
    std::vector<std::vector<Event>> events(graph.blocks.size());

    for (std::size_t b = 0; b < graph.blocks.size(); ++b) {
        for (const graph::Evaluation& evaluation : graph.blocks[b].evaluations) {
            const auto first = std::lower_bound(
                accesses.begin(), accesses.end(), evaluation.begin,
                [](const semantic::Access& a, std::uint32_t at) { return a.position < at; });
            const std::size_t start = events[b].size();
            for (auto it = first; it != accesses.end() && it->position < evaluation.end; ++it) {
                const semantic::Symbol& symbol = file.model.symbols[it->symbol];
                if (symbol.owner != graph.owner || !trackable(file.model, symbol)) continue;
                const auto entry = variables.try_emplace(it->symbol, variables.size()).first;
                events[b].push_back({&*it, entry->second, evaluation.in_try});
            }
            // The right side of `x = x + 1` is read before x is written.
            std::stable_sort(events[b].begin() + static_cast<std::ptrdiff_t>(start),
                             events[b].end(), [](const Event& a, const Event& c) {
                                 return std::tie(a.access->order, a.access->def) <
                                        std::tie(c.access->order, c.access->def);
                             });
        }
    }
    if (variables.empty()) return;

    const std::size_t words = (variables.size() + 63) / 64;
    std::vector<Set> live_in(graph.blocks.size(), Set(words, 0));
    const auto live_out = [&](std::size_t block) {
        Set live(words, 0);
        for (const std::size_t next : graph.blocks[block].successors) {
            for (std::size_t w = 0; w < words; ++w) live[w] |= live_in[next][w];
        }
        return live;
    };

    std::vector<std::vector<std::size_t>> predecessors(graph.blocks.size());
    for (std::size_t b = 0; b < graph.blocks.size(); ++b) {
        for (const std::size_t next : graph.blocks[b].successors) predecessors[next].push_back(b);
    }

    // Blocks are roughly in source order, so popping from the back suits a
    // backward problem.
    std::vector<std::size_t> pending;
    std::vector<bool> queued(graph.blocks.size(), true);
    for (std::size_t b = 0; b < graph.blocks.size(); ++b) pending.push_back(b);
    while (!pending.empty()) {
        const std::size_t b = pending.back();
        pending.pop_back();
        queued[b] = false;

        Set live = live_out(b);
        for (auto it = events[b].rbegin(); it != events[b].rend(); ++it) step(live, *it);
        if (live == live_in[b]) continue;
        live_in[b] = std::move(live);
        for (const std::size_t previous : predecessors[b]) {
            if (!queued[previous]) {
                queued[previous] = true;
                pending.push_back(previous);
            }
        }
    }

    const std::vector<bool> reachable = graph.reachable();
    for (std::size_t b = 0; b < graph.blocks.size(); ++b) {
        if (!reachable[b]) continue;  // Reported as unreachable code instead.
        Set live = live_out(b);
        for (auto it = events[b].rbegin(); it != events[b].rend(); ++it) {
            // An exception can expose a value that normal flow overwrites.
            if (it->access->reportable && !it->in_try && !contains(live, it->variable)) {
                findings.push_back(
                    {"DEAD_ASSIGNMENT", file.path, it->access->location, Severity::Medium,
                     Confidence::Confirmed,
                     "Value assigned to '" + file.model.symbols[it->access->symbol].name +
                         "' is never read.",
                     "Remove the assignment, keeping any side effects of its value."});
            }
            step(live, *it);
        }
    }
}

class DeadAssignmentRule final : public Rule {
public:
    void run(const FileContext& file, std::vector<Finding>& findings) const override {
        for (const graph::ControlFlowGraph& graph : file.graphs) {
            if (graph.complete) analyze_graph(file, graph, findings);
        }
    }
};

}  // namespace

std::unique_ptr<Rule> make_dead_assignment_rule() { return std::make_unique<DeadAssignmentRule>(); }

}  // namespace scars::analysis
