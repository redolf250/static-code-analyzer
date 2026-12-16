#include "analysis/reaching_definitions.hpp"

#include <algorithm>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "graph/dataflow.hpp"

namespace scars::analysis {
namespace {

using graph::Bitset;

/// Blocks times definitions; larger functions are skipped.
constexpr std::size_t max_cells = 50'000'000;

struct Event {
    enum class Kind { Use, Define };  // A use comes first when they tie.
    std::uint32_t order;
    Kind kind;
    std::size_t symbol;
    std::size_t bit;       ///< For Define: the definition's bit.
    bool kills;            ///< The definition replaces the earlier ones.
    semantic::Access access;
};

struct Bit {
    std::size_t symbol;
    Definition definition;
};

class Analysis {
public:
    Analysis(const semantic::Model& model, const graph::ControlFlowGraph& graph)
        : model_(model), graph_(graph), events_(graph.blocks.size()) {}

    std::optional<std::vector<ReachingRead>> run() {
        find_symbols_assigned_in_try();
        for (std::size_t b = 0; b < graph_.blocks.size(); ++b) {
            if (!collect(b)) return std::nullopt;
        }
        if (bits_.empty() || bits_.size() * graph_.blocks.size() > max_cells) {
            return bits_.empty() ? std::optional(std::vector<ReachingRead>{}) : std::nullopt;
        }

        // At entry `var`s are undefined, and `let` and `const` are in their dead zone.
        Bitset entry = graph::make_set(bits_.size(), false);
        for (const auto& [symbol, bit] : entry_bit_) graph::insert(entry, bit);

        const std::vector<Bitset> reaching = graph::solve_forward(
            graph_, bits_.size(), graph::Meet::Union, entry,
            [this](std::size_t block, Bitset& set) { replay(block, set, nullptr); });

        std::vector<ReachingRead> reads;
        const std::vector<bool> reachable = graph_.reachable();
        for (std::size_t b = 0; b < graph_.blocks.size(); ++b) {
            if (!reachable[b]) continue;
            Bitset set = reaching[b];
            replay(b, set, &reads);
        }
        return reads;
    }

private:
    bool candidate(const semantic::Symbol& symbol) const {
        return symbol.kind == semantic::SymbolKind::Variable && symbol.owner == graph_.owner &&
               !symbol.captured && !symbol.exported && !symbol.ambient &&
               !model_.dynamic_scopes[symbol.scope] &&
               (symbol.scope != 0 || model_.is_module);
    }

    std::vector<semantic::Access> accesses_in(const graph::Evaluation& evaluation) const {
        const auto& all = model_.accesses;
        auto it = std::lower_bound(
            all.begin(), all.end(), evaluation.begin,
            [](const semantic::Access& a, std::uint32_t at) { return a.position < at; });
        std::vector<semantic::Access> result;
        for (; it != all.end() && it->position < evaluation.end; ++it) result.push_back(*it);
        return result;
    }

    /// A handler can see a variable half-way through the `try` body, which the
    /// graph does not model.
    void find_symbols_assigned_in_try() {
        for (const graph::BasicBlock& block : graph_.blocks) {
            for (const graph::Evaluation& evaluation : block.evaluations) {
                if (!evaluation.in_try) continue;
                for (const semantic::Access& access : accesses_in(evaluation)) {
                    if (access.def) excluded_.insert(access.symbol);
                }
            }
        }
    }

    /// The bit for the "not assigned yet" state of a variable.
    std::size_t pseudo_bit(std::size_t symbol) {
        const auto found = pseudo_.find(symbol);
        if (found != pseudo_.end()) return found->second;
        const bool is_var = model_.symbols[symbol].function_scoped;
        const std::size_t bit = add_bit(symbol, {is_var ? Definition::Kind::Undefined
                                                         : Definition::Kind::Uninitialized,
                                                 0});
        pseudo_.emplace(symbol, bit);
        entry_bit_.emplace(symbol, bit);
        return bit;
    }

    /// The bit for "stored undefined by `let x;`".
    std::size_t undefined_bit(std::size_t symbol) {
        const auto found = undefined_.find(symbol);
        if (found != undefined_.end()) return found->second;
        const std::size_t bit = add_bit(symbol, {Definition::Kind::Undefined, 0});
        undefined_.emplace(symbol, bit);
        return bit;
    }

    std::size_t add_bit(std::size_t symbol, Definition definition) {
        bits_.push_back({symbol, definition});
        symbol_bits_[symbol].push_back(bits_.size() - 1);
        return bits_.size() - 1;
    }

    bool collect(std::size_t b) {
        std::vector<Event>& events = events_[b];
        for (const graph::Evaluation& evaluation : graph_.blocks[b].evaluations) {
            for (const semantic::Access& access : accesses_in(evaluation)) {
                const semantic::Symbol& symbol = model_.symbols[access.symbol];
                if (!candidate(symbol) || excluded_.contains(access.symbol)) continue;
                pseudo_bit(access.symbol);
                if (access.use) {
                    events.push_back({access.order, Event::Kind::Use, access.symbol, 0, false,
                                      access});
                }
                if (access.def) {
                    const std::size_t bit = add_bit(
                        access.symbol, {Definition::Kind::Assignment, access.position});
                    events.push_back({access.order, Event::Kind::Define, access.symbol, bit,
                                      access.kills, access});
                }
            }
        }
        collect_declarations(b);
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& c) {
            return std::tie(a.order, a.kind) < std::tie(c.order, c.kind);
        });
        // Stop early rather than numbering the definitions of an enormous function.
        return bits_.size() * graph_.blocks.size() <= max_cells;
    }

    /// `let x;` is a definition of `undefined` at that point.
    void collect_declarations(std::size_t b) {
        if (!declarations_ready_) {
            for (std::size_t s = 0; s < model_.symbols.size(); ++s) {
                const semantic::Symbol& symbol = model_.symbols[s];
                if (symbol.uninitialized_declaration && !symbol.function_scoped &&
                    candidate(symbol) && !excluded_.contains(s)) {
                    declarations_.emplace_back(symbol.declaration_end, s);
                }
            }
            std::sort(declarations_.begin(), declarations_.end());
            declarations_ready_ = true;
        }
        for (const graph::Evaluation& evaluation : graph_.blocks[b].evaluations) {
            auto it = std::lower_bound(declarations_.begin(), declarations_.end(),
                                       std::make_pair(evaluation.begin, std::size_t{0}));
            for (; it != declarations_.end() && it->first <= evaluation.end; ++it) {
                if (it->first < evaluation.begin) continue;
                pseudo_bit(it->second);
                events_[b].push_back({it->first, Event::Kind::Define, it->second,
                                      undefined_bit(it->second), true, {}});
            }
        }
    }

    void replay(std::size_t block, Bitset& set, std::vector<ReachingRead>* reads) const {
        for (const Event& event : events_[block]) {
            const std::vector<std::size_t>& all = symbol_bits_.at(event.symbol);
            if (event.kind == Event::Kind::Use) {
                if (reads != nullptr) record(event, set, *reads);
                continue;
            }
            if (event.kills) {
                for (const std::size_t bit : all) graph::erase(set, bit);
            }
            graph::insert(set, event.bit);
        }
    }

    void record(const Event& event, const Bitset& set, std::vector<ReachingRead>& reads) const {
        ReachingRead read{event.symbol, event.access.location, {}};
        for (const std::size_t bit : symbol_bits_.at(event.symbol)) {
            if (graph::contains(set, bit)) read.definitions.push_back(bits_[bit].definition);
        }
        if (!read.definitions.empty()) reads.push_back(std::move(read));
    }

    const semantic::Model& model_;
    const graph::ControlFlowGraph& graph_;
    std::unordered_set<std::size_t> excluded_;
    std::vector<std::vector<Event>> events_;
    std::vector<Bit> bits_;
    std::unordered_map<std::size_t, std::vector<std::size_t>> symbol_bits_;
    std::unordered_map<std::size_t, std::size_t> pseudo_;
    std::unordered_map<std::size_t, std::size_t> undefined_;
    std::unordered_map<std::size_t, std::size_t> entry_bit_;
    std::vector<std::pair<std::uint32_t, std::size_t>> declarations_;
    bool declarations_ready_ = false;
};

}  // namespace

std::optional<std::vector<ReachingRead>> reaching_definitions(
    const semantic::Model& model, const graph::ControlFlowGraph& graph) {
    return Analysis(model, graph).run();
}

}  // namespace scars::analysis
