#include "metrics/complexity.hpp"

#include <string_view>

#include "parse/walk.hpp"

namespace scars::metrics {
namespace {

using parse::Path;
using parse::Visit;

bool is_decision(const Visit& visit, const parse::SyntaxTree& tree) {
    const std::string_view type = visit.type;
    if (type == "if_statement" || type == "ternary_expression" || type == "for_statement" ||
        type == "for_in_statement" || type == "while_statement" || type == "do_statement" ||
        type == "switch_case" || type == "catch_clause") {
        return true;
    }
    if (type != "binary_expression" && type != "augmented_assignment_expression") return false;
    const TSNode node = parse::child(visit.node, "operator");
    if (ts_node_is_null(node)) return false;
    const std::string_view op = tree.text(node);
    return op == "&&" || op == "||" || op == "??" || op == "&&=" || op == "||=" || op == "?\?=";
}

std::string name_of(const Path& path, const parse::SyntaxTree& tree) {
    const TSNode own = parse::child(path.back().node, "name");
    if (!ts_node_is_null(own)) return std::string(tree.text(own));
    if (path.size() < 2) return "(anonymous)";

    // Otherwise use what the function is assigned to.
    const Visit& parent = path[path.size() - 2];
    std::string_view field;
    if (parent.type == "variable_declarator" || parent.type == "public_field_definition") {
        field = "name";
    } else if (parent.type == "field_definition") {
        field = "property";
    } else if (parent.type == "pair") {
        field = "key";
    } else if (parent.type == "assignment_expression") {
        field = "left";
    } else {
        return "(anonymous)";
    }
    const TSNode target = parse::child(parent.node, field);
    return ts_node_is_null(target) ? "(anonymous)" : std::string(tree.text(target));
}

}  // namespace

std::vector<FunctionMetric> measure(const parse::SyntaxTree& tree) {
    std::vector<FunctionMetric> functions;
    std::vector<std::size_t> open;  // Indices of the enclosing functions.

    parse::walk(
        tree.root(),
        [&](const Path& path) {
            const Visit& visit = path.back();
            if (!visit.named) return;
            if (parse::is_function_node(visit.type)) {
                open.push_back(functions.size());
                functions.push_back({name_of(path, tree), tree.location(visit.node), 1, 0, 0, {}});
            } else if (!open.empty() && is_decision(visit, tree)) {
                ++functions[open.back()].complexity;
            }
        },
        [&](const Path& path) {
            if (path.back().named && parse::is_function_node(path.back().type)) {
                functions[open.back()].end = tree.end_location(path.back().node);
                open.pop_back();
            }
        });
    return functions;
}

std::vector<parse::Range> find_loops(const parse::SyntaxTree& tree) {
    std::vector<parse::Range> loops;
    std::vector<std::size_t> open;
    parse::walk(
        tree.root(),
        [&](const Path& path) {
            const Visit& visit = path.back();
            if (!visit.named) return;
            const std::string_view type = visit.type;
            if (type == "for_statement" || type == "for_in_statement" ||
                type == "while_statement" || type == "do_statement") {
                open.push_back(loops.size());
                loops.push_back({tree.location(visit.node), {}});
            }
        },
        [&](const Path& path) {
            const Visit& visit = path.back();
            if (!visit.named) return;
            const std::string_view type = visit.type;
            if (type == "for_statement" || type == "for_in_statement" ||
                type == "while_statement" || type == "do_statement") {
                loops[open.back()].end = tree.end_location(visit.node);
                open.pop_back();
            }
        });
    return loops;
}

}  // namespace scars::metrics
