#include "scars/parse/parser.hpp"

#include <array>
#include <limits>
#include <stdexcept>
#include <unordered_map>

#include "parse/syntax_tree.hpp"
#include "parse/walk.hpp"

extern "C" {
const TSLanguage* tree_sitter_javascript(void);
const TSLanguage* tree_sitter_typescript(void);
const TSLanguage* tree_sitter_tsx(void);
}

namespace scars::parse {
namespace {

const TSLanguage* grammar_for(ingest::Language language) {
    switch (language) {
        case ingest::Language::JavaScript: return tree_sitter_javascript();
        case ingest::Language::TypeScript: return tree_sitter_typescript();
        case ingest::Language::Tsx: return tree_sitter_tsx();
    }
    throw std::runtime_error("unknown language");
}

bool is_class(std::string_view type) {
    return type == "class_declaration" || type == "class" ||
           type == "abstract_class_declaration";
}

using Counter = std::size_t ConstructCounts::*;

/// Which count a node type adds to.
const std::unordered_map<std::string_view, Counter>& counters() {
    static const std::unordered_map<std::string_view, Counter> table = {
        {"lexical_declaration", &ConstructCounts::variable_declarations},
        {"variable_declaration", &ConstructCounts::variable_declarations},
        {"function_declaration", &ConstructCounts::function_declarations},
        {"generator_function_declaration", &ConstructCounts::function_declarations},
        {"function_expression", &ConstructCounts::function_expressions},
        {"generator_function", &ConstructCounts::function_expressions},
        {"arrow_function", &ConstructCounts::arrow_functions},
        {"method_definition", &ConstructCounts::methods},
        {"class_declaration", &ConstructCounts::class_declarations},
        {"abstract_class_declaration", &ConstructCounts::class_declarations},
        {"class", &ConstructCounts::class_expressions},
        {"if_statement", &ConstructCounts::conditional_statements},
        {"switch_statement", &ConstructCounts::conditional_statements},
        {"ternary_expression", &ConstructCounts::conditional_expressions},
        {"for_statement", &ConstructCounts::loops},
        {"for_in_statement", &ConstructCounts::loops},
        {"while_statement", &ConstructCounts::loops},
        {"do_statement", &ConstructCounts::loops},
        {"return_statement", &ConstructCounts::return_statements},
        {"call_expression", &ConstructCounts::function_calls},
        {"expression_statement", &ConstructCounts::expression_statements},
        {"assignment_expression", &ConstructCounts::assignments},
        {"augmented_assignment_expression", &ConstructCounts::assignments},
    };
    return table;
}

constexpr std::array<Counter, 14> all_counters = {
    &ConstructCounts::variable_declarations, &ConstructCounts::function_declarations,
    &ConstructCounts::function_expressions,  &ConstructCounts::arrow_functions,
    &ConstructCounts::methods,               &ConstructCounts::class_declarations,
    &ConstructCounts::class_expressions,     &ConstructCounts::conditional_statements,
    &ConstructCounts::conditional_expressions, &ConstructCounts::loops,
    &ConstructCounts::return_statements,     &ConstructCounts::function_calls,
    &ConstructCounts::expression_statements, &ConstructCounts::assignments,
};

bool has_error_child(TSNode node) {
    const std::uint32_t count = ts_node_child_count(node);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (ts_node_has_error(ts_node_child(node, i))) return true;
    }
    return false;
}

/// Counts constructs and collects syntax errors. Only the innermost errors are
/// reported: an ERROR node can cover a whole function while the actual mistake
/// is deep inside it.
void inspect(const SyntaxTree& tree, ParseResult& result) {
    walk(
        tree.root(),
        [&](const Path& path) {
            const Visit& visit = path.back();
            if (visit.named) {
                if (is_function_node(visit.type)) ++result.functions;
                if (is_class(visit.type)) ++result.classes;
                // `for (const k of xs)` declares k without a declaration node.
                if (visit.type == "for_in_statement" && !ts_node_is_null(child(visit.node, "kind"))) {
                    ++result.constructs.variable_declarations;
                }
                const auto counter = counters().find(visit.type);
                if (counter != counters().end()) ++(result.constructs.*(counter->second));
            }
            if (ts_node_is_missing(visit.node)) {
                result.errors.push_back(
                    {tree.location(visit.node), "missing '" + std::string(visit.type) + "'"});
            } else if (ts_node_is_error(visit.node) && !has_error_child(visit.node)) {
                result.errors.push_back({tree.location(visit.node), "unexpected syntax"});
            }
        },
        [](const Path&) {});
}

}  // namespace

Location SyntaxTree::locate(Memo& memo, TSPoint point, std::size_t byte) const {
    if (point.row != memo.row || byte < memo.byte) {
        memo.row = point.row;
        memo.byte = byte - point.column;
        memo.column = 1;
    }
    for (; memo.byte < byte && memo.byte < source_.size(); ++memo.byte) {
        // Skip UTF-8 continuation bytes.
        if ((static_cast<unsigned char>(source_[memo.byte]) & 0xC0) != 0x80) ++memo.column;
    }
    return {point.row + 1, memo.column};
}

Location SyntaxTree::location(TSNode node) const {
    return locate(start_, ts_node_start_point(node), ts_node_start_byte(node));
}

Location SyntaxTree::end_location(TSNode node) const {
    return locate(end_, ts_node_end_point(node), ts_node_end_byte(node));
}

ConstructCounts& ConstructCounts::operator+=(const ConstructCounts& other) {
    for (const Counter counter : all_counters) this->*counter += other.*counter;
    return *this;
}

void Parser::Deleter::operator()(TSParser* parser) const noexcept { ts_parser_delete(parser); }

Parser::Parser() : parser_(ts_parser_new()) {
    if (!parser_) throw std::runtime_error("could not create a parser");
}

Parser::~Parser() = default;

ParseResult Parser::parse(std::string_view source, ingest::Language language) {
    // A byte order mark would shift the columns on the first line.
    if (source.starts_with("\xEF\xBB\xBF")) source.remove_prefix(3);

    if (source.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("file is too large to parse");
    }
    if (!ts_parser_set_language(parser_.get(), grammar_for(language))) {
        throw std::runtime_error("grammar is incompatible with the tree-sitter library");
    }
    std::string text(source);
    TSTree* tree = ts_parser_parse_string(parser_.get(), nullptr, text.data(),
                                          static_cast<std::uint32_t>(text.size()));
    if (tree == nullptr) throw std::runtime_error("parsing failed");

    const auto syntax_tree = std::make_shared<const SyntaxTree>(std::move(text), tree);
    ParseResult result;
    inspect(*syntax_tree, result);
    result.tree = syntax_tree;
    return result;
}

}  // namespace scars::parse
