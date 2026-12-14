#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "scars/ingest/file_discovery.hpp"
#include "scars/parse/location.hpp"

struct TSParser;

namespace scars::parse {

class SyntaxTree;  // Internal; see src/parse/syntax_tree.hpp.

struct SyntaxError {
    Location location;
    std::string message;
};

struct ParseResult {
    std::vector<SyntaxError> errors;
    std::size_t functions = 0;  ///< Declarations, expressions, arrows and methods.
    std::size_t classes = 0;
    std::shared_ptr<const SyntaxTree> tree;
};

/// Wraps a tree-sitter parser. Reuse one instance for many files; an instance
/// must not be shared between threads.
class Parser {
public:
    Parser();
    ~Parser();
    Parser(const Parser&) = delete;
    Parser& operator=(const Parser&) = delete;

    /// Parses `source` (UTF-8). Syntax errors are returned in the result;
    /// std::runtime_error is thrown only if parsing cannot run at all.
    ParseResult parse(std::string_view source, ingest::Language language);

private:
    struct Deleter {
        void operator()(TSParser* parser) const noexcept;
    };
    std::unique_ptr<TSParser, Deleter> parser_;
};

}  // namespace scars::parse
