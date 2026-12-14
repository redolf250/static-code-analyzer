#include "scars/parse/parser.hpp"

#include <limits>
#include <stdexcept>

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

Location SyntaxTree::location(TSNode node) const {
    const TSPoint point = ts_node_start_point(node);
    const std::size_t start = ts_node_start_byte(node);
    if (point.row != row_ || start < byte_) {
        row_ = point.row;
        byte_ = start - point.column;
        column_ = 1;
    }
    for (; byte_ < start && byte_ < source_.size(); ++byte_) {
        // Skip UTF-8 continuation bytes.
        if ((static_cast<unsigned char>(source_[byte_]) & 0xC0) != 0x80) ++column_;
    }
    return {point.row + 1, column_};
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
