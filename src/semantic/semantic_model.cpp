#include "semantic/semantic_model.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "parse/walk.hpp"

namespace scars::semantic {
namespace {

using parse::Path;
using parse::Visit;

constexpr std::size_t no_scope = static_cast<std::size_t>(-1);

struct Scope {
    std::size_t parent;
    bool holds_var;  ///< Function-like scopes receive `var` declarations.
    const void* node;
    std::unordered_map<std::string_view, std::size_t> names;
};

struct Reference {
    std::string_view name;
    std::size_t scope;
    bool write;
    bool exports;                  ///< Named in `export { ... }`.
    bool deferred;                 ///< Runs later, as in a class field.
    std::optional<Access> use;     ///< Runtime read; its symbol is filled in later.
    std::optional<Access> define;  ///< Runtime write.
    bool type_only;                ///< Inside a type, such as `typeof x`: erased at run time.
    /// Span of the declarator whose destructuring pattern holds this read (0 if none).
    std::uint32_t pattern_start;
    std::uint32_t pattern_end;
    std::uint32_t element_start;  ///< Start of the pattern element holding the read.
};

bool holds_var(std::string_view type) {
    return parse::is_function_node(type) || type == "program" || type == "internal_module" ||
           type == "class_static_block";
}

bool opens_scope(std::string_view type) {
    return holds_var(type) || type == "statement_block" || type == "for_statement" ||
           type == "for_in_statement" || type == "catch_clause" || type == "switch_body" ||
           type == "class";
}

/// True if the node at `index` passes a binding on to the pattern around it.
bool inside_pattern(const Path& path, std::size_t index) {
    const std::string_view parent = path[index - 1].type;
    const std::string_view field = path[index].field;
    return parent == "object_pattern" || parent == "array_pattern" || parent == "rest_pattern" ||
           (parent == "pair_pattern" && field == "value") ||
           ((parent == "assignment_pattern" || parent == "object_assignment_pattern") &&
            field == "left");
}

bool has_rest(TSNode pattern) {
    const std::uint32_t count = ts_node_named_child_count(pattern);
    return count > 0 &&
           std::string_view(ts_node_type(ts_node_named_child(pattern, count - 1))) ==
               "rest_pattern";
}

bool is_logical(TSNode node, const parse::SyntaxTree& tree) {
    const TSNode op = parse::child(node, "operator");
    if (ts_node_is_null(op)) return false;
    const std::string_view text = tree.text(op);
    return text == "&&" || text == "||" || text == "??" || text == "&&=" || text == "||=" ||
           text == "?\?=";
}

bool is_exported(const Path& path) {
    for (std::size_t i = path.size() - 1; i-- > 0;) {
        const std::string_view type = path[i].type;
        if (type == "export_statement") return true;
        if (type == "statement_block" || type == "program" || type == "class_body") break;
    }
    return false;
}

class Builder {
public:
    explicit Builder(const parse::SyntaxTree& tree) : tree_(tree) {}

    Model run() {
        parse::walk(
            tree_.root(), [this](const Path& path) { enter(path); },
            [this](const Path& path) { leave(path.back()); });
        resolve();
        return std::move(model_);
    }

private:
    void enter(const Path& path) {
        const Visit& visit = path.back();
        if (!visit.named) return;  // Keywords such as "class" share node type names.
        const std::string_view type = visit.type;

        // Whether this node only runs some of the time within its expression.
        bool optional = false;
        if (path.size() > 1) {
            const Visit& parent = path[path.size() - 2];
            if (parent.type == "ternary_expression") {
                optional = visit.field == "consequence" || visit.field == "alternative";
            } else if (parent.type == "binary_expression" ||
                       parent.type == "augmented_assignment_expression") {
                optional = visit.field == "right" && is_logical(parent.node, tree_);
            }
        }
        optional_.push_back(optional);
        optional_depth_ += optional;

        // A function has its own locals, even when it is a class field's value.
        bool deferred = !deferred_.empty() && deferred_.back();
        if (path.size() > 1 && visit.field == "value") {
            const std::string_view parent = path[path.size() - 2].type;
            deferred = deferred || parent == "public_field_definition" ||
                       parent == "field_definition";
        }
        deferred_.push_back(deferred && !parse::is_function_node(type));

        if (type == "comment") return documentation(tree_.text(visit.node));
        if (type == "ambient_declaration") ++ambient_;
        if (type == "import_statement" || type == "export_statement") model_.is_module = true;
        if (type.starts_with("jsx_")) model_.has_jsx = true;
        if (type == "with_statement") mark_dynamic();

        if (opens_scope(type)) {
            scopes_.push_back({current_, holds_var(type), visit.node.id, {}});
            model_.dynamic_scopes.push_back(false);
            current_ = scopes_.size() - 1;
        }

        if (type == "identifier" || type == "type_identifier" ||
            type == "shorthand_property_identifier" ||
            type == "shorthand_property_identifier_pattern") {
            identifier(path);
        }
    }

    /// Collects the names inside braces in a JSDoc comment, as in `{@link Name}`
    /// or `@type {Name}`. TypeScript counts these as uses of an import.
    void documentation(std::string_view comment) {
        if (!comment.starts_with("/**")) return;
        const auto is_name = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                   c == '_' || c == '$';
        };
        int depth = 0;
        for (std::size_t i = 0; i < comment.size();) {
            if (comment[i] == '{') ++depth;
            if (comment[i] == '}' && depth > 0) --depth;
            if (depth == 0 || !is_name(comment[i])) {
                ++i;
                continue;
            }
            const std::size_t start = i;
            while (i < comment.size() && is_name(comment[i])) ++i;
            documented_.insert(comment.substr(start, i - start));
        }
    }

    void leave(const Visit& visit) {
        if (!visit.named) return;
        if (opens_scope(visit.type)) current_ = scopes_[current_].parent;
        if (visit.type == "ambient_declaration") --ambient_;
        optional_depth_ -= optional_.back();
        optional_.pop_back();
        deferred_.pop_back();
    }

    void identifier(const Path& path) {
        const std::size_t self = path.size() - 1;
        if (self == 0) return;
        const Visit& visit = path[self];
        const Visit& parent = path[self - 1];
        const std::string_view name = tree_.text(visit.node);

        if (name == "require" || name == "module" || name == "exports") model_.is_module = true;
        if (name == "eval" && parent.type == "call_expression" && visit.field == "function") {
            mark_dynamic();
        }

        // Names of functions, classes, enums and namespaces.
        if (visit.field == "name") {
            if (parent.type == "function_declaration" ||
                parent.type == "generator_function_declaration") {
                // The function's own scope is already open.
                return declare(path, SymbolKind::Function, scopes_[current_].parent);
            }
            if (parent.type == "function_expression" || parent.type == "generator_function" ||
                parent.type == "class") {
                return declare(path, SymbolKind::Other, current_);
            }
            if (parent.type == "class_declaration" ||
                parent.type == "abstract_class_declaration") {
                return declare(path, SymbolKind::Class, current_);
            }
            if (parent.type == "enum_declaration") {
                return declare(path, SymbolKind::Other, current_);
            }
            if (parent.type == "internal_module") {
                return declare(path, SymbolKind::Other, scopes_[current_].parent);
            }
            if (parent.type == "function_signature") return;
        }

        // Imports.
        if (parent.type == "import_clause" || parent.type == "namespace_import" ||
            parent.type == "import_require_clause") {
            return declare(path, SymbolKind::Import, current_);
        }
        if (parent.type == "import_alias") {
            if (ts_node_eq(ts_node_named_child(parent.node, 0), visit.node)) {
                return declare(path, SymbolKind::Import, current_);
            }
            return reference(path, name, false);
        }
        if (parent.type == "import_specifier") {
            const bool aliased = !ts_node_is_null(parse::child(parent.node, "alias"));
            if (visit.field == (aliased ? "alias" : "name")) {
                declare(path, SymbolKind::Import, current_);
            }
            return;
        }
        if (parent.type == "export_specifier") {
            // `export { a } from "b"` does not refer to anything local.
            const bool re_export =
                self >= 3 && !ts_node_is_null(parse::child(path[self - 3].node, "source"));
            if (visit.field == "name" && !re_export) reference(path, name, false, true);
            return;
        }

        binding(path, name);
    }

    /// Handles identifiers that may be part of a plain or destructuring binding.
    void binding(const Path& path, std::string_view name) {
        std::size_t index = path.size() - 1;
        bool rest_sibling = false;
        while (index > 0 && inside_pattern(path, index)) {
            if (path[index - 1].type == "object_pattern" && path[index].type != "rest_pattern" &&
                has_rest(path[index - 1].node)) {
                rest_sibling = true;
            }
            --index;
        }
        if (index == 0) return reference(path, name, false);

        const std::string_view parent = path[index - 1].type;
        const std::string_view field = path[index].field;

        if (parent == "variable_declarator" && field == "name") {
            const bool is_var = index >= 2 && path[index - 2].type == "variable_declaration";
            return declare(path, SymbolKind::Variable, is_var ? var_scope() : current_,
                           rest_sibling, is_var);
        }
        if ((parent == "required_parameter" || parent == "optional_parameter") &&
            field == "pattern") {
            // Parameter lists in types (function types, signatures) bind nothing.
            if (index >= 3 && parse::is_function_node(path[index - 3].type)) {
                declare(path, SymbolKind::Parameter, current_);
            }
            return;
        }
        if (parent == "formal_parameters") {
            if (index >= 2 && parse::is_function_node(path[index - 2].type)) {
                declare(path, SymbolKind::Parameter, current_);
            }
            return;
        }
        if ((parent == "arrow_function" && field == "parameter") ||
            (parent == "catch_clause" && field == "parameter")) {
            return declare(path, SymbolKind::Parameter, current_);
        }
        if (parent == "for_in_statement" && field == "left") {
            const TSNode kind = parse::child(path[index - 1].node, "kind");
            if (ts_node_is_null(kind)) return reference(path, name, true);
            const bool is_var = tree_.text(kind) == "var";
            return declare(path, SymbolKind::Variable, is_var ? var_scope() : current_,
                           rest_sibling, is_var);
        }
        reference(path, name, parent == "assignment_expression" && field == "left");
    }

    std::size_t var_scope() const {
        std::size_t scope = current_;
        while (!scopes_[scope].holds_var) scope = scopes_[scope].parent;
        return scope;
    }

    void declare(const Path& path, SymbolKind kind, std::size_t scope, bool rest_sibling = false,
                 bool function_scoped = false) {
        const std::string_view name = tree_.text(path.back().node);
        const auto [entry, inserted] = scopes_[scope].names.try_emplace(name, model_.symbols.size());
        if (inserted) {
            Symbol symbol;
            symbol.name = std::string(name);
            symbol.kind = kind;
            symbol.location = tree_.location(path.back().node);
            symbol.scope = scope;
            symbol.declaration_start = ts_node_start_byte(path.back().node);
            symbol.ambient = ambient_ > 0;
            symbol.rest_sibling = rest_sibling;
            symbol.function_scoped = function_scoped;
            model_.symbols.push_back(std::move(symbol));
        }
        model_.declarations.emplace(ts_node_start_byte(path.back().node), entry->second);
        define_declared(path, kind, entry->second);
        // Declarations can be merged; any exported one exports the name.
        if (is_exported(path)) model_.symbols[entry->second].exported = true;
    }

    Access access(const Path& path, std::uint32_t order) const {
        const TSNode node = path.back().node;
        return {ts_node_start_byte(node), order, 0, tree_.location(node), false, false, false,
                false, false};
    }

    void reference(const Path& path, std::string_view name, bool write, bool exports = false) {
        Reference ref{name,    current_,     write,       exports,
                      deferred_.back() != 0, std::nullopt, std::nullopt, false, 0, 0, 0};
        for (std::size_t i = path.size() - 1; i > 0; --i) {
            const std::string_view type = path[i].type;
            if (type == "type_query" || type == "type_annotation" || type == "type_arguments" ||
                type == "type_alias_declaration" || type == "interface_declaration") {
                ref.type_only = true;
            }
            if (ref.element_start == 0 &&
                (path[i - 1].type == "object_pattern" || path[i - 1].type == "array_pattern")) {
                ref.element_start = ts_node_start_byte(path[i].node);
            }
            // `const { a, b = a } = value`: `a` is already initialized when `b`'s default runs.
            if (ref.pattern_end == 0 && path[i - 1].type == "variable_declarator" &&
                path[i].field == "name") {
                ref.pattern_start = ts_node_start_byte(path[i - 1].node);
                ref.pattern_end = ts_node_end_byte(path[i - 1].node);
            }
        }
        const std::uint32_t end = ts_node_end_byte(path.back().node);

        std::size_t index = path.size() - 1;
        while (index > 0 && inside_pattern(path, index)) --index;
        const bool destructured = index != path.size() - 1;
        const std::string_view parent = index > 0 ? path[index - 1].type : "";
        const std::string_view field = path[index].field;
        // A write takes effect once the whole assignment has been evaluated.
        const std::uint32_t whole = index > 0 ? ts_node_end_byte(path[index - 1].node) : end;

        const bool compound =
            (parent == "augmented_assignment_expression" && field == "left") ||
            (parent == "update_expression" && field == "argument");
        if (!write) ref.use = access(path, end);
        if (write || compound) {
            const bool loop_target = parent == "for_in_statement";
            Access define = access(path, loop_target ? end : whole);
            define.def = true;
            const bool logical = compound && is_logical(path[index - 1].node, tree_);
            define.kills = optional_depth_ == 0 && !logical;
            define.reportable =
                define.kills && write && !destructured && parent == "assignment_expression";
            ref.define = define;
        }
        if (ref.use) ref.use->use = true;
        references_.push_back(std::move(ref));
    }

    /// A declaration that also stores a value counts as a write of it.
    void define_declared(const Path& path, SymbolKind kind, std::size_t symbol) {
        if (kind != SymbolKind::Variable) return;
        std::size_t index = path.size() - 1;
        while (index > 0 && inside_pattern(path, index)) --index;
        if (index == 0) return;
        const Visit& parent = path[index - 1];

        std::optional<Access> define;
        if (parent.type == "for_in_statement") {
            define = access(path, ts_node_end_byte(path.back().node));
        } else if (parent.type == "variable_declarator") {
            const TSNode value = parse::child(parent.node, "value");
            if (ts_node_is_null(value)) {
                model_.symbols[symbol].uninitialized_declaration = true;
                model_.symbols[symbol].declaration_end = ts_node_end_byte(parent.node);
                return;
            }
            define = access(path, ts_node_end_byte(parent.node));
            // Starting from null or undefined is a common, harmless habit.
            const std::string_view text = tree_.text(value);
            define->reportable =
                index == path.size() - 1 && text != "null" && text != "undefined";
        } else {
            return;
        }
        define->def = true;
        define->kills = true;
        define->symbol = symbol;
        model_.accesses.push_back(*define);
    }

    void mark_dynamic() {
        for (std::size_t s = current_; s != no_scope; s = scopes_[s].parent) {
            model_.dynamic_scopes[s] = true;
        }
    }

    std::size_t owner_of(std::size_t scope) const {
        while (!scopes_[scope].holds_var) scope = scopes_[scope].parent;
        return scope;
    }

    /// Runs after the walk so that hoisted and later declarations are visible.
    void resolve() {
        for (Symbol& symbol : model_.symbols) {
            symbol.owner = scopes_[owner_of(symbol.scope)].node;
        }
        for (Reference& ref : references_) {
            for (std::size_t s = ref.scope; s != no_scope; s = scopes_[s].parent) {
                const auto found = scopes_[s].names.find(ref.name);
                if (found == scopes_[s].names.end()) continue;
                Symbol& symbol = model_.symbols[found->second];
                ref.write ? ++symbol.writes : ++symbol.reads;
                if (ref.exports) symbol.exported = true;
                if (ref.deferred || scopes_[owner_of(ref.scope)].node != symbol.owner) {
                    symbol.captured = true;
                }
                if (ref.use && ref.pattern_end != 0 && symbol.declaration_start >= ref.pattern_start &&
                    symbol.declaration_start < ref.element_start) {
                    // Declared in an earlier element of the same pattern, so it holds its value by now.
                    ref.use->order = ref.pattern_end + 1;
                }
                for (std::optional<Access>* made : {&ref.use, &ref.define}) {
                    if (!*made) continue;
                    (*made)->symbol = found->second;
                    (*made)->type_only = ref.type_only;
                    model_.accesses.push_back(**made);
                }
                break;
            }
        }
        for (Symbol& symbol : model_.symbols) {
            symbol.documented =
                symbol.kind == SymbolKind::Import && documented_.contains(symbol.name);
        }
        std::stable_sort(model_.accesses.begin(), model_.accesses.end(),
                         [](const Access& a, const Access& b) { return a.position < b.position; });
        for (std::size_t s = 0; s < model_.symbols.size(); ++s) {
            const Symbol& symbol = model_.symbols[s];
            if (symbol.uninitialized_declaration && !symbol.function_scoped) {
                model_.bare_declarations.emplace_back(symbol.declaration_end, s);
            }
        }
        std::sort(model_.bare_declarations.begin(), model_.bare_declarations.end());
    }

    const parse::SyntaxTree& tree_;
    Model model_;
    std::vector<Scope> scopes_;
    std::vector<Reference> references_;
    std::unordered_set<std::string_view> documented_;
    std::size_t current_ = no_scope;
    int ambient_ = 0;
    std::vector<char> optional_;
    std::vector<char> deferred_;
    int optional_depth_ = 0;
};

}  // namespace

Model build(const parse::SyntaxTree& tree) { return Builder(tree).run(); }

}  // namespace scars::semantic
