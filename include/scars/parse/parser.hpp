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

/// The constructs FR-008 asks for, counted over syntax tree nodes. The tree-sitter
/// node types behind each count are listed beside it.
struct ConstructCounts {
    /// `lexical_declaration` (let, const) and `variable_declaration` (var): one per
    /// statement, however many names it declares. A `for...in` or `for...of` head
    /// that declares its variable counts too.
    std::size_t variable_declarations = 0;
    /// `function_declaration`, `generator_function_declaration`.
    std::size_t function_declarations = 0;
    /// `function_expression`, `generator_function`.
    std::size_t function_expressions = 0;
    std::size_t arrow_functions = 0;  ///< `arrow_function`.
    std::size_t methods = 0;          ///< `method_definition`, in classes and object literals.
    /// `class_declaration`, `abstract_class_declaration`.
    std::size_t class_declarations = 0;
    std::size_t class_expressions = 0;  ///< `class`.
    /// `if_statement`, `switch_statement`.
    std::size_t conditional_statements = 0;
    std::size_t conditional_expressions = 0;  ///< `ternary_expression`.
    /// `for_statement`, `for_in_statement` (also `for...of`), `while_statement`,
    /// `do_statement`.
    std::size_t loops = 0;
    std::size_t return_statements = 0;     ///< `return_statement`.
    std::size_t function_calls = 0;        ///< `call_expression`; `new` is not included.
    std::size_t expression_statements = 0;  ///< `expression_statement`.
    /// `assignment_expression`, `augmented_assignment_expression`; a declaration's
    /// initial value is not an assignment.
    std::size_t assignments = 0;

    ConstructCounts& operator+=(const ConstructCounts& other);
};

struct ParseResult {
    std::vector<SyntaxError> errors;
    std::size_t functions = 0;  ///< Declarations, expressions, arrows and methods.
    std::size_t classes = 0;
    ConstructCounts constructs;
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
