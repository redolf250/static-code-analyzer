#include "graph/control_flow_graph.hpp"

#include <optional>
#include <string_view>

#include "parse/walk.hpp"

namespace scars::graph {
namespace {

using parse::child;

/// Keeps the recursive construction well inside the default stack size.
constexpr int max_nesting = 1000;

std::string_view type_of(TSNode node) { return ts_node_type(node); }

std::vector<bool> reachable_from(const std::vector<BasicBlock>& blocks, std::size_t start) {
    std::vector<bool> seen(blocks.size(), false);
    std::vector<std::size_t> pending = {start};
    seen[start] = true;
    while (!pending.empty()) {
        const std::size_t block = pending.back();
        pending.pop_back();
        for (const std::size_t next : blocks[block].successors) {
            if (!seen[next]) {
                seen[next] = true;
                pending.push_back(next);
            }
        }
    }
    return seen;
}

class Builder {
public:
    explicit Builder(const parse::SyntaxTree& tree) : tree_(tree) {
        new_block();  // entry
        new_block();  // exit
    }

    /// `body` is a program, a statement block or an arrow function's expression.
    ControlFlowGraph run(TSNode body) {
        const std::string_view type = type_of(body);
        if (type == "program" || type == "statement_block") {
            statements(body);
        } else {
            append(body, ts_node_end_byte(body));
            evaluate(body);
        }
        edge(current_, ControlFlowGraph::exit);
        return std::move(graph_);
    }

private:
    struct Jump {
        std::size_t target;
        std::size_t finally_depth;  ///< Number of `finally` blocks around the target.
    };
    struct Target {
        std::vector<std::string_view> labels;
        std::optional<Jump> on_break;
        std::optional<Jump> on_continue;
        bool unlabeled_break;  ///< A loop or switch, as opposed to a labeled block.
    };
    struct Finally {
        std::size_t entry;
        std::vector<Jump> pending;  ///< Where control goes after it, if not onwards.
    };

    std::size_t new_block() {
        graph_.blocks.emplace_back();
        return graph_.blocks.size() - 1;
    }

    void edge(std::size_t from, std::size_t to) { graph_.blocks[from].successors.push_back(to); }

    /// A new block with an edge from `from`.
    std::size_t branch(std::size_t from) {
        const std::size_t block = new_block();
        edge(from, block);
        return block;
    }

    void append(TSNode node, std::uint32_t list_end) {
        graph_.blocks[current_].statements.push_back({node, list_end});
    }

    void evaluate(TSNode node) {
        if (ts_node_is_null(node)) return;
        graph_.blocks[current_].evaluations.push_back(
            {ts_node_start_byte(node), ts_node_end_byte(node), try_depth_ > 0, node});
    }

    /// Routes a jump through the innermost `finally` it leaves, if any.
    void jump(Jump destination) {
        if (finally_.size() > destination.finally_depth) {
            edge(current_, finally_.back().entry);
            finally_.back().pending.push_back(destination);
        } else {
            edge(current_, destination.target);
        }
        current_ = new_block();  // Nothing leads here.
    }

    void statements(TSNode list) {
        const std::uint32_t end = ts_node_end_byte(list);
        const std::uint32_t count = ts_node_named_child_count(list);
        const bool in_case = type_of(list) == "switch_case" || type_of(list) == "switch_default";
        for (std::uint32_t i = 0; i < count; ++i) {
            const TSNode node = ts_node_named_child(list, i);
            const std::string_view type = type_of(node);
            if (type == "comment" || type == "hash_bang_line") continue;
            // The first child of `case x:` is the value, not a statement.
            if (in_case && ts_node_eq(node, child(list, "value"))) continue;
            statement(node, end);
        }
    }

    void statement(TSNode node, std::uint32_t list_end,
                   std::vector<std::string_view> labels = {}) {
        if (ts_node_is_null(node)) return;
        if (++depth_ > max_nesting) graph_.complete = false;
        if (graph_.complete) visit(node, list_end, std::move(labels));
        --depth_;
    }

    void visit(TSNode node, std::uint32_t list_end, std::vector<std::string_view> labels) {
        const std::string_view type = type_of(node);
        if (type == "statement_block") return statements(node);

        append(node, list_end);
        if (type == "export_statement") return evaluate(node);
        if (type == "if_statement") return conditional(node, list_end);
        if (type == "while_statement" || type == "for_statement" || type == "for_in_statement" ||
            type == "do_statement") {
            return loop(node, list_end, std::move(labels));
        }
        if (type == "switch_statement") return switch_statement(node, std::move(labels));
        if (type == "try_statement") return try_statement(node, list_end);
        if (type == "with_statement") {
            evaluate(child(node, "object"));
            return statement(child(node, "body"), list_end);
        }
        if (type == "labeled_statement") return labeled(node, list_end, std::move(labels));
        evaluate(node);
        if (type == "return_statement") return jump({ControlFlowGraph::exit, 0});
        if (type == "throw_statement") {
            return jump(catch_ ? *catch_ : Jump{ControlFlowGraph::exit, 0});
        }
        if (type == "break_statement" || type == "continue_statement") {
            return break_or_continue(node, type == "break_statement");
        }
    }

    void conditional(TSNode node, std::uint32_t list_end) {
        evaluate(child(node, "condition"));
        const std::size_t condition = current_;
        const std::size_t after = new_block();

        current_ = branch(condition);
        statement(child(node, "consequence"), list_end);
        edge(current_, after);

        const TSNode alternative = child(node, "alternative");  // else_clause
        if (ts_node_is_null(alternative)) {
            edge(condition, after);
        } else {
            current_ = branch(condition);
            statements(alternative);
            edge(current_, after);
        }
        current_ = after;
    }

    bool always_true(TSNode condition) const {
        if (ts_node_is_null(condition)) return true;
        std::string_view text = tree_.text(condition);
        while (!text.empty() && (text.front() == '(' || text.front() == ' ')) {
            text.remove_prefix(1);
        }
        while (!text.empty() && (text.back() == ')' || text.back() == ' ' || text.back() == ';')) {
            text.remove_suffix(1);
        }
        return text.empty() || text == "true" || text == "1";
    }

    void loop(TSNode node, std::uint32_t list_end, std::vector<std::string_view> labels) {
        const std::string_view type = type_of(node);
        const bool post_test = type == "do_statement";

        if (type == "for_statement") evaluate(child(node, "initializer"));
        if (type == "for_in_statement") evaluate(child(node, "right"));
        const std::size_t before = current_;
        const std::size_t condition = new_block();
        const std::size_t body = new_block();
        const std::size_t after = new_block();
        std::size_t again = condition;  // Where `continue` goes.

        edge(before, post_test ? body : condition);
        edge(condition, body);
        const bool endless =
            type != "for_in_statement" && always_true(child(node, "condition"));
        if (!endless) edge(condition, after);
        if (type == "for_statement" && !ts_node_is_null(child(node, "increment"))) {
            again = new_block();
            edge(again, condition);
            current_ = again;
            evaluate(child(node, "increment"));
        }
        current_ = condition;
        if (type != "for_in_statement") evaluate(child(node, "condition"));

        targets_.push_back({std::move(labels), Jump{after, finally_.size()},
                            Jump{again, finally_.size()}, true});
        current_ = body;
        if (type == "for_in_statement") evaluate(child(node, "left"));
        statement(child(node, "body"), list_end);
        edge(current_, again);
        targets_.pop_back();
        current_ = after;
    }

    void switch_statement(TSNode node, std::vector<std::string_view> labels) {
        evaluate(child(node, "value"));
        const std::size_t value = current_;
        const std::size_t after = new_block();
        targets_.push_back(
            {std::move(labels), Jump{after, finally_.size()}, std::nullopt, true});

        const TSNode body = child(node, "body");
        const std::uint32_t count = ts_node_named_child_count(body);
        std::optional<std::size_t> falls_from;
        bool has_default = false;
        for (std::uint32_t i = 0; i < count; ++i) {
            const TSNode label = ts_node_named_child(body, i);
            if (type_of(label) == "comment") continue;
            has_default = has_default || type_of(label) == "switch_default";
            current_ = branch(value);
            if (falls_from) edge(*falls_from, current_);
            evaluate(child(label, "value"));
            statements(label);
            falls_from = current_;
        }
        if (falls_from) edge(*falls_from, after);
        if (!has_default) edge(value, after);

        targets_.pop_back();
        current_ = after;
    }

    void labeled(TSNode node, std::uint32_t list_end, std::vector<std::string_view> labels) {
        const TSNode body = child(node, "body");
        labels.push_back(tree_.text(child(node, "label")));
        const std::string_view type = type_of(body);
        if (type == "while_statement" || type == "for_statement" || type == "for_in_statement" ||
            type == "do_statement" || type == "switch_statement" || type == "labeled_statement") {
            return statement(body, list_end, std::move(labels));
        }
        const std::size_t after = new_block();
        targets_.push_back(
            {std::move(labels), Jump{after, finally_.size()}, std::nullopt, false});
        statement(body, list_end);
        edge(current_, after);
        targets_.pop_back();
        current_ = after;
    }

    void break_or_continue(TSNode node, bool is_break) {
        const TSNode label_node = child(node, "label");
        const std::string_view label =
            ts_node_is_null(label_node) ? std::string_view{} : tree_.text(label_node);

        for (auto it = targets_.rbegin(); it != targets_.rend(); ++it) {
            const std::optional<Jump>& destination = is_break ? it->on_break : it->on_continue;
            if (!destination) continue;
            if (label.empty()) {
                if (is_break && !it->unlabeled_break) continue;
                return jump(*destination);
            }
            for (const std::string_view own : it->labels) {
                if (own == label) return jump(*destination);
            }
        }
        // Invalid code; treat it as leaving the function.
        jump({ControlFlowGraph::exit, 0});
    }

    void try_statement(TSNode node, std::uint32_t list_end) {
        const TSNode handler = child(node, "handler");
        const TSNode finalizer = child(node, "finalizer");
        const std::size_t before = current_;
        const std::size_t after = new_block();
        const bool guarded = !ts_node_is_null(handler) || !ts_node_is_null(finalizer);
        try_depth_ += guarded;

        std::optional<std::size_t> finally_entry;
        if (!ts_node_is_null(finalizer)) {
            finally_entry = new_block();
            edge(before, *finally_entry);  // An exception can skip everything else.
            finally_.push_back({*finally_entry, {}});
        }

        // Any statement in the body may throw, so the handler is always possible.
        std::optional<std::size_t> catch_entry;
        if (!ts_node_is_null(handler)) catch_entry = branch(before);

        const std::optional<Jump> outer_catch = catch_;
        if (catch_entry) catch_ = Jump{*catch_entry, finally_.size()};
        current_ = branch(before);
        statement(child(node, "body"), list_end);
        const std::size_t body_end = current_;
        catch_ = outer_catch;

        std::optional<std::size_t> handler_end;
        if (catch_entry) {
            current_ = *catch_entry;
            statement(child(handler, "body"), list_end);
            handler_end = current_;
        }

        if (!finally_entry) {
            try_depth_ -= guarded;
            edge(body_end, after);
            if (handler_end) edge(*handler_end, after);
            current_ = after;
            return;
        }

        const std::vector<bool> seen = reachable_from(graph_.blocks, before);
        const bool completes = seen[body_end] || (handler_end && seen[*handler_end]);
        edge(body_end, *finally_entry);
        if (handler_end) edge(*handler_end, *finally_entry);

        const std::vector<Jump> pending = std::move(finally_.back().pending);
        finally_.pop_back();
        current_ = *finally_entry;
        statements(child(finalizer, "body"));
        const std::size_t finally_end = current_;

        if (completes) edge(finally_end, after);
        for (const Jump& destination : pending) {
            current_ = finally_end;
            jump(destination);
        }
        try_depth_ -= guarded;
        current_ = after;
    }

    const parse::SyntaxTree& tree_;
    ControlFlowGraph graph_;
    std::size_t current_ = ControlFlowGraph::entry;
    std::vector<Target> targets_;
    std::vector<Finally> finally_;
    std::optional<Jump> catch_;
    int depth_ = 0;
    int try_depth_ = 0;
};

}  // namespace

std::vector<bool> ControlFlowGraph::reachable() const { return reachable_from(blocks, entry); }

std::size_t ControlFlowGraph::node_count() const {
    const std::vector<bool> seen = reachable();
    std::size_t count = 0;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        if (seen[i] || i == exit || !blocks[i].statements.empty()) ++count;
    }
    return count;
}

std::size_t ControlFlowGraph::edge_count() const {
    const std::vector<bool> seen = reachable();
    std::size_t count = 0;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        if (seen[i] || !blocks[i].statements.empty()) count += blocks[i].successors.size();
    }
    return count;
}

std::vector<ControlFlowGraph> build_control_flow(const parse::SyntaxTree& tree) {
    std::vector<ControlFlowGraph> graphs;
    parse::walk(
        tree.root(),
        [&](const parse::Path& path) {
            const parse::Visit& visit = path.back();
            if (!visit.named) return;
            if (visit.type == "program") {
                graphs.push_back(Builder(tree).run(visit.node));
            } else if (parse::is_function_node(visit.type)) {
                graphs.push_back(Builder(tree).run(child(visit.node, "body")));
            } else {
                return;
            }
            graphs.back().owner = visit.node.id;
        },
        [](const parse::Path&) {});
    return graphs;
}

}  // namespace scars::graph
