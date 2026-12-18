#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "analysis/rules/rule.hpp"
#include "graph/dataflow.hpp"
#include "parse/walk.hpp"

namespace scars::analysis {
namespace {

using graph::Bitset;
using parse::Path;
using parse::Visit;

/// Smaller expressions are cheap enough that repeating them is not worth a report.
constexpr std::size_t min_operators = 2;
/// Larger ones are not tracked; they would cost more to compare than they save.
constexpr std::size_t max_operators = 40;
constexpr std::size_t max_operands = 16;
constexpr std::size_t max_literal = 32;

/// An expression, identified by its structure and by the symbols it reads.
struct Expr {
    std::size_t operators = 0;
    std::vector<std::size_t> symbols;  ///< Sorted, without duplicates.
    TSNode first;                      ///< Earliest occurrence in the source.
};

/// Gives equal expressions the same number, without building long key strings.
class Interner {
public:
    std::uint32_t intern(const std::string& key, std::size_t operators,
                         std::vector<std::size_t> symbols, TSNode node) {
        const auto [entry, inserted] = ids_.try_emplace(key, exprs_.size());
        if (inserted) {
            exprs_.push_back({operators, std::move(symbols), node});
        } else if (ts_node_start_byte(node) < ts_node_start_byte(exprs_[entry->second].first)) {
            exprs_[entry->second].first = node;
        }
        return static_cast<std::uint32_t>(entry->second);
    }
    const Expr& operator[](std::uint32_t id) const { return exprs_[id]; }

private:
    std::unordered_map<std::string, std::size_t> ids_;
    std::vector<Expr> exprs_;
};

struct Event {
    enum class Kind { Compute, Define };  // A computation comes first when they tie.
    std::uint32_t order;
    Kind kind;
    std::uint32_t expr;    ///< For Compute.
    std::size_t symbol;    ///< For Define.
    bool optional;         ///< Only runs on some paths through its expression.
    TSNode node;
};

bool is_binary_operator(std::string_view op) {
    static const std::unordered_set<std::string_view> allowed = {
        "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", ">>>",
        "<", ">", "<=", ">=", "==", "!=", "===", "!=="};
    return allowed.contains(op);
}

bool is_unary_operator(std::string_view op) {
    return op == "-" || op == "+" || op == "!" || op == "~" || op == "typeof";
}

std::string normalized(std::string_view text) {
    std::string result;
    bool space = false;
    for (const char c : text) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
            space = !result.empty();
        } else {
            if (space) result += ' ';
            space = false;
            result += c;
        }
    }
    return result.size() > 50 ? result.substr(0, 47) + "..." : result;
}

class Analysis {
public:
    Analysis(const FileContext& file, const graph::ControlFlowGraph& graph,
             std::vector<Finding>& findings)
        : file_(file), graph_(graph), findings_(findings), events_(graph.blocks.size()) {}

    void run() {
        taint_symbols_defined_in_try();
        for (std::size_t b = 0; b < graph_.blocks.size(); ++b) collect(b);
        if (columns_.empty()) return;

        // Tell each symbol which tracked expressions its assignment invalidates.
        for (const auto& [expr, column] : columns_) {
            for (const std::size_t symbol : interner_[expr].symbols) {
                killed_by_[symbol].push_back(column);
            }
        }

        const std::vector<Bitset> available = graph::solve_forward_must(
            graph_, columns_.size(), [this](std::size_t block, Bitset& set) {
                replay(block, set, [](const Event&) {});
            });

        std::vector<Event> redundant;
        const std::vector<bool> reachable = graph_.reachable();
        for (std::size_t b = 0; b < graph_.blocks.size(); ++b) {
            if (!reachable[b]) continue;
            Bitset set = available[b];
            replay(b, set, [&](const Event& event) { redundant.push_back(event); });
        }
        report(redundant);
    }

private:
    /// A value assigned inside `try` can be seen by the handler half-way through.
    void taint_symbols_defined_in_try() {
        for (const graph::BasicBlock& block : graph_.blocks) {
            for (const graph::Evaluation& evaluation : block.evaluations) {
                if (!evaluation.in_try) continue;
                for (const semantic::Access& access : accesses_in(evaluation)) {
                    if (access.def) tainted_.insert(access.symbol);
                }
            }
        }
    }

    std::vector<semantic::Access> accesses_in(const graph::Evaluation& evaluation) const {
        const auto& all = file_.model.accesses;
        auto it = std::lower_bound(
            all.begin(), all.end(), evaluation.begin,
            [](const semantic::Access& a, std::uint32_t at) { return a.position < at; });
        std::vector<semantic::Access> result;
        for (; it != all.end() && it->position < evaluation.end; ++it) result.push_back(*it);
        return result;
    }

    bool usable(std::size_t symbol_index) const {
        const semantic::Symbol& symbol = file_.model.symbols[symbol_index];
        return (symbol.kind == semantic::SymbolKind::Variable ||
                symbol.kind == semantic::SymbolKind::Parameter) &&
               symbol.owner == graph_.owner && !symbol.captured && !symbol.ambient &&
               !file_.model.dynamic_scopes[symbol.scope] &&
               (symbol.scope != 0 || file_.model.is_module) && !tainted_.contains(symbol_index);
    }

    std::optional<std::size_t> symbol_used_at(TSNode identifier) const {
        const std::uint32_t at = ts_node_start_byte(identifier);
        const auto& all = file_.model.accesses;
        auto it = std::lower_bound(
            all.begin(), all.end(), at,
            [](const semantic::Access& a, std::uint32_t p) { return a.position < p; });
        for (; it != all.end() && it->position == at; ++it) {
            if (it->use) return it->symbol;
        }
        return std::nullopt;
    }

    using Result = std::optional<std::uint32_t>;

    Result leaf(const Visit& visit) {
        const std::string_view type = visit.type;
        if (type == "identifier") {
            const auto symbol = symbol_used_at(visit.node);
            if (!symbol || !usable(*symbol)) return std::nullopt;
            return interner_.intern("s" + std::to_string(*symbol), 0, {*symbol}, visit.node);
        }
        if (type == "number" || type == "string") {
            const std::string_view text = file_.tree.text(visit.node);
            if (text.size() > max_literal) return std::nullopt;
            return interner_.intern(std::string(type == "number" ? "n" : "t") + std::string(text),
                                    0, {}, visit.node);
        }
        if (type == "true" || type == "false" || type == "null") {
            return interner_.intern(std::string(type), 0, {}, visit.node);
        }
        return std::nullopt;
    }

    Result combine(const Visit& visit, const std::vector<Result>& kids) {
        const std::string_view type = visit.type;
        if (type == "parenthesized_expression") return kids.size() == 1 ? kids[0] : std::nullopt;

        const bool binary = type == "binary_expression";
        if (!binary && type != "unary_expression") return leaf(visit);
        if (kids.size() != (binary ? 2U : 1U)) return std::nullopt;
        for (const Result& kid : kids) {
            if (!kid) return std::nullopt;
        }
        const TSNode op_node = parse::child(visit.node, "operator");
        if (ts_node_is_null(op_node)) return std::nullopt;
        const std::string_view op = file_.tree.text(op_node);
        if (!(binary ? is_binary_operator(op) : is_unary_operator(op))) return std::nullopt;

        std::string key(op);
        key += '(';
        std::size_t operators = 1;
        std::vector<std::size_t> symbols;
        for (const Result& kid : kids) {
            const Expr& operand = interner_[*kid];
            key += std::to_string(*kid) + ',';
            operators += operand.operators;
            symbols.insert(symbols.end(), operand.symbols.begin(), operand.symbols.end());
        }
        std::sort(symbols.begin(), symbols.end());
        symbols.erase(std::unique(symbols.begin(), symbols.end()), symbols.end());
        if (operators > max_operators || symbols.size() > max_operands) return std::nullopt;
        return interner_.intern(key, operators, std::move(symbols), visit.node);
    }

    /// Finds the computations and assignments that one block performs.
    void collect(std::size_t b) {
        std::vector<Event>& events = events_[b];
        for (const graph::Evaluation& evaluation : graph_.blocks[b].evaluations) {
            collect_computations(evaluation.node, events);
            for (const semantic::Access& access : accesses_in(evaluation)) {
                if (!access.def) continue;
                events.push_back({access.order, Event::Kind::Define, 0, access.symbol, false,
                                  evaluation.node});
            }
        }
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& c) {
            return std::tie(a.order, a.kind) < std::tie(c.order, c.kind);
        });
    }

    void collect_computations(TSNode root, std::vector<Event>& events) {
        std::vector<std::vector<Result>> frames;
        std::vector<char> optional;
        int optional_depth = 0;
        std::size_t skipping = 0;  // Path depth of a function or class being skipped.

        parse::walk(
            root,
            [&](const Path& path) {
                const Visit& visit = path.back();
                if ((skipping != 0 && path.size() > skipping) || !visit.named) return;
                frames.emplace_back();

                // Whether this part only runs on some paths through the expression.
                bool partial = false;
                if (path.size() > 1) {
                    const Visit& parent = path[path.size() - 2];
                    if (parent.type == "ternary_expression") {
                        partial = visit.field == "consequence" || visit.field == "alternative";
                    } else if (parent.type == "binary_expression" ||
                               parent.type == "augmented_assignment_expression") {
                        const std::string_view op =
                            file_.tree.text(parse::child(parent.node, "operator"));
                        partial = visit.field == "right" &&
                                  (op == "&&" || op == "||" || op == "??" || op == "&&=" ||
                                   op == "||=" || op == "?\?=");
                    }
                }
                optional.push_back(partial);
                optional_depth += partial;

                // These do not run where they are written.
                if (parse::is_function_node(visit.type) || visit.type == "class_body") {
                    skipping = path.size();
                }
            },
            [&](const Path& path) {
                const Visit& visit = path.back();
                if ((skipping != 0 && path.size() > skipping) || !visit.named) return;
                if (skipping == path.size()) skipping = 0;

                Result result = visit.type == "comment" ? std::nullopt
                                                        : combine(visit, frames.back());
                frames.pop_back();
                if (visit.type != "comment" && !frames.empty()) frames.back().push_back(result);

                const bool operation =
                    visit.type == "binary_expression" || visit.type == "unary_expression";
                if (operation && result && interner_[*result].operators >= min_operators) {
                    columns_.try_emplace(*result, columns_.size());
                    events.push_back({ts_node_end_byte(visit.node), Event::Kind::Compute, *result,
                                      0, optional_depth > 0, visit.node});
                }
                optional_depth -= optional.back();
                optional.pop_back();
            });
    }

    /// Applies a block's events to `set`; calls `on_redundant` for repeated computations.
    template <typename OnRedundant>
    void replay(std::size_t block, Bitset& set, OnRedundant&& on_redundant) const {
        for (const Event& event : events_[block]) {
            if (event.kind == Event::Kind::Define) {
                const auto killed = killed_by_.find(event.symbol);
                if (killed == killed_by_.end()) continue;
                for (const std::size_t column : killed->second) graph::erase(set, column);
                continue;
            }
            const std::size_t column = columns_.at(event.expr);
            if (graph::contains(set, column)) {
                on_redundant(event);
            } else if (!event.optional) {  // Not computed on every path otherwise.
                graph::insert(set, column);
            }
        }
    }

    void report(std::vector<Event>& redundant) {
        // Keep only the outermost expression of each nest of repeated ones.
        std::sort(redundant.begin(), redundant.end(), [](const Event& a, const Event& b) {
            const std::uint32_t start_a = ts_node_start_byte(a.node);
            const std::uint32_t start_b = ts_node_start_byte(b.node);
            return std::tie(start_a, b.order) < std::tie(start_b, a.order);
        });
        std::uint32_t covered = 0;
        for (const Event& event : redundant) {
            if (ts_node_start_byte(event.node) < covered) continue;
            covered = event.order;

            const parse::Location here = file_.tree.location(event.node);
            std::string description = "'" + normalized(file_.tree.text(event.node)) +
                                      "' was already computed and nothing it uses has changed";
            const TSNode first = interner_[event.expr].first;
            if (ts_node_start_byte(first) < ts_node_start_byte(event.node)) {
                description += " (first on line " +
                               std::to_string(file_.tree.location(first).line) + ")";
            }
            findings_.push_back({"REDUNDANT_COMPUTATION", file_.path, here, Severity::Low,
                                 Confidence::Potential, description + ".",
                                 "Compute it once and reuse the result."});
        }
    }

    const FileContext& file_;
    const graph::ControlFlowGraph& graph_;
    std::vector<Finding>& findings_;
    Interner interner_;
    std::unordered_set<std::size_t> tainted_;
    std::vector<std::vector<Event>> events_;
    std::unordered_map<std::uint32_t, std::size_t> columns_;  // Expression to bit.
    // Only the symbols this function uses, so the cost does not grow with the file.
    std::unordered_map<std::size_t, std::vector<std::size_t>> killed_by_;
};

class RedundantComputationRule final : public Rule {
public:
    void run(const FileContext& file, std::vector<Finding>& findings) const override {
        for (const graph::ControlFlowGraph& graph : file.graphs) {
            if (graph.complete) Analysis(file, graph, findings).run();
        }
    }
};

}  // namespace

std::unique_ptr<Rule> make_redundant_computation_rule() {
    return std::make_unique<RedundantComputationRule>();
}

}  // namespace scars::analysis
