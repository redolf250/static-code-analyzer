#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "parse/syntax_tree.hpp"

namespace scars::semantic {

enum class SymbolKind { Variable, Parameter, Import, Function, Class, Other };

struct Symbol {
    std::string name;
    SymbolKind kind = SymbolKind::Other;
    parse::Location location;
    std::size_t scope = 0;    ///< 0 is the file's top-level scope.
    std::size_t reads = 0;    ///< Includes type references and compound assignments.
    std::size_t writes = 0;   ///< Plain assignments after the declaration.
    bool exported = false;
    bool ambient = false;       ///< Inside a `declare` block.
    bool rest_sibling = false;  ///< Destructured next to `...rest`, to omit it.
    bool documented = false;    ///< Import named in a `/** ... {X} */` comment.
    bool captured = false;      ///< Accessed from a function nested in its owner.
    bool function_scoped = false;  ///< Declared with `var`.
    /// Declared without a value (`let x;`), which stores `undefined` at that point.
    bool uninitialized_declaration = false;
    std::uint32_t declaration_end = 0;  ///< End byte of such a declaration.
    std::uint32_t declaration_start = 0;  ///< Start byte of the declaring identifier.
    const void* owner = nullptr;  ///< Node id of the function or program declaring it.
};

/// A runtime read or write of a symbol.
struct Access {
    std::uint32_t position;  ///< Start byte of the identifier.
    std::uint32_t order;     ///< Sorts accesses of one expression by evaluation.
    std::size_t symbol;
    parse::Location location;
    bool use;         ///< Reads the current value.
    bool def;         ///< Stores a new value.
    bool kills;       ///< A def that happens whenever the expression runs.
    bool reportable;  ///< A plain assignment that could be removed if unread.
    bool type_only;   ///< Read inside a type (`typeof x`): needs the declaration, not its value.
};

struct Model {
    std::vector<Symbol> symbols;
    std::vector<Access> accesses;  ///< Sorted by position.
    /// `let x;` declarations as (end byte, symbol), sorted, so a function need not
    /// search every symbol in the file.
    std::vector<std::pair<std::uint32_t, std::size_t>> bare_declarations;
    /// Symbol declared by the identifier that starts at a byte offset.
    std::unordered_map<std::uint32_t, std::size_t> declarations;
    /// Per scope: true where `eval` or `with` can reach names invisibly.
    std::vector<bool> dynamic_scopes;
    bool is_module = false;  ///< Uses import/export or CommonJS.
    bool has_jsx = false;
};

/// Builds the lexical scopes of one file and resolves references to them.
Model build(const parse::SyntaxTree& tree);

}  // namespace scars::semantic
