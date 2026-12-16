#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "graph/control_flow_graph.hpp"

namespace scars::graph {

/// A set of small integers, stored one bit each.
using Bitset = std::vector<std::uint64_t>;

inline Bitset make_set(std::size_t width, bool full) {
    return Bitset((width + 63) / 64, full ? ~std::uint64_t{0} : 0);
}
inline bool contains(const Bitset& set, std::size_t i) { return (set[i / 64] >> (i % 64)) & 1U; }
inline void insert(Bitset& set, std::size_t i) { set[i / 64] |= std::uint64_t{1} << (i % 64); }
inline void erase(Bitset& set, std::size_t i) { set[i / 64] &= ~(std::uint64_t{1} << (i % 64)); }

enum class Meet {
    Intersection,  ///< A fact must hold on every path ("must").
    Union,         ///< A fact must hold on some path ("may").
};

/// Forward analysis over the reachable blocks. `entry` holds at the start of the
/// entry block. `transfer(block, set)` turns the set at the start of a block into
/// the set at its end.
///
/// Returns the set at the start of every block. Unreachable blocks are ignored;
/// their sets stay empty.
template <typename Transfer>
std::vector<Bitset> solve_forward(const ControlFlowGraph& graph, std::size_t width, Meet meet,
                                  const Bitset& entry, Transfer&& transfer) {
    const std::size_t count = graph.blocks.size();
    const std::vector<bool> reachable = graph.reachable();
    std::vector<std::vector<std::size_t>> predecessors(count);
    for (std::size_t b = 0; b < count; ++b) {
        if (!reachable[b]) continue;
        for (const std::size_t next : graph.blocks[b].successors) predecessors[next].push_back(b);
    }

    // Optimistic start for "must", where every fact holds until a path shows
    // otherwise; empty for "may", where facts are only ever added.
    const bool must = meet == Meet::Intersection;
    std::vector<Bitset> in(count, make_set(width, false));
    std::vector<Bitset> out(count, make_set(width, must));
    std::vector<std::size_t> pending;
    std::vector<bool> queued(count, false);
    for (std::size_t b = count; b-- > 0;) {
        if (!reachable[b]) continue;
        pending.push_back(b);
        queued[b] = true;
    }

    while (!pending.empty()) {
        const std::size_t b = pending.back();
        pending.pop_back();
        queued[b] = false;

        Bitset set = b == ControlFlowGraph::entry ? entry : make_set(width, must);
        if (b != ControlFlowGraph::entry) {
            for (const std::size_t previous : predecessors[b]) {
                for (std::size_t w = 0; w < set.size(); ++w) {
                    if (must) {
                        set[w] &= out[previous][w];
                    } else {
                        set[w] |= out[previous][w];
                    }
                }
            }
        }
        in[b] = set;
        transfer(b, set);
        if (set == out[b]) continue;
        out[b] = std::move(set);
        for (const std::size_t next : graph.blocks[b].successors) {
            if (!queued[next]) {
                queued[next] = true;
                pending.push_back(next);
            }
        }
    }
    return in;
}

/// Forward "must" analysis; nothing holds on entry.
template <typename Transfer>
std::vector<Bitset> solve_forward_must(const ControlFlowGraph& graph, std::size_t width,
                                       Transfer&& transfer) {
    return solve_forward(graph, width, Meet::Intersection, make_set(width, false),
                         std::forward<Transfer>(transfer));
}

}  // namespace scars::graph
