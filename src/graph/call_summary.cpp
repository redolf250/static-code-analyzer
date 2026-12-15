#include <algorithm>
#include <string_view>

#include "graph/call_summary.hpp"
#include "parse/walk.hpp"

namespace scars::graph {
namespace {

using parse::child;
using parse::Path;
using parse::Visit;

constexpr std::size_t none = static_cast<std::size_t>(-1);

std::string_view type_of(TSNode node) { return ts_node_type(node); }

struct Class {
    std::unordered_map<std::string_view, std::size_t> methods;
    std::vector<std::pair<std::size_t, std::string_view>> calls;  ///< Call index and name.
};

struct Scope {
    std::size_t caller;
    std::size_t self;  ///< Class that `this` refers to, or none.
};

class Extractor {
public:
    Extractor(const std::string& path, const parse::SyntaxTree& tree, const semantic::Model& model,
              const std::vector<metrics::FunctionMetric>& functions)
        : tree_(tree), model_(model) {
        for (const metrics::FunctionMetric& function : functions) {
            summary_.functions.push_back({path, function.name, function.location});
        }
        for (const semantic::Symbol& symbol : model.symbols) {
            summary_.reassigned.push_back(symbol.writes > 0);
        }
        path_ = path;
        scopes_.push_back({module_caller, none});
    }

    FileSummary run() {
        parse::walk(
            tree_.root(), [this](const Path& path) { enter(path); },
            [this](const Path& path) { leave(path.back()); });
        link_this_calls();
        return std::move(summary_);
    }

private:
    void enter(const Path& path) {
        const Visit& visit = path.back();
        if (!visit.named) return;
        const std::string_view type = visit.type;

        if (parse::is_function_node(type)) return enter_function(path);
        if (type == "class_body") {
            class_stack_.push_back(classes_.size());
            classes_.emplace_back();
            scopes_.push_back({scopes_.back().caller, class_stack_.back()});
        } else if (type == "call_expression") {
            call(visit.node);
        } else if (type == "import_statement") {
            import_statement(visit.node);
        } else if (type == "export_statement") {
            export_statement(visit.node);
        } else if (type == "variable_declarator") {
            require_declarator(visit.node);
        } else if (type == "assignment_expression") {
            commonjs_export(visit.node);
        }
    }

    void leave(const Visit& visit) {
        if (!visit.named) return;
        if (parse::is_function_node(visit.type)) scopes_.pop_back();
        if (visit.type == "class_body") {
            scopes_.pop_back();
            class_stack_.pop_back();
        }
    }

    void enter_function(const Path& path) {
        const Visit& visit = path.back();
        const std::size_t index = next_function_++;
        const std::string_view parent = path.size() > 1 ? path[path.size() - 2].type : "";

        // Arrow functions keep the surrounding `this`; methods take their class's.
        std::size_t self = none;
        if (visit.type == "arrow_function") {
            self = scopes_.back().self;
        } else if (visit.type == "method_definition" && parent == "class_body") {
            self = class_stack_.back();
            const TSNode name = child(visit.node, "name");
            classes_[self].methods.emplace(tree_.text(name), index);
        }
        if ((parent == "public_field_definition" || parent == "field_definition") &&
            !class_stack_.empty()) {
            const TSNode field = path[path.size() - 2].node;
            TSNode name = child(field, "name");
            if (ts_node_is_null(name)) name = child(field, "property");
            if (!ts_node_is_null(name)) {
                classes_[class_stack_.back()].methods.emplace(tree_.text(name), index);
            }
        }
        scopes_.push_back({index, self});

        // Remember which name calls this function.
        TSNode name = {};
        if (visit.type == "function_declaration" ||
            visit.type == "generator_function_declaration") {
            name = child(visit.node, "name");
        } else if (parent == "variable_declarator" && visit.field == "value") {
            name = child(path[path.size() - 2].node, "name");
        }
        if (const auto symbol = declared(name)) summary_.symbol_functions.emplace(*symbol, index);
    }

    std::optional<std::size_t> declared(TSNode name) const {
        if (ts_node_is_null(name)) return std::nullopt;
        const auto found = model_.declarations.find(ts_node_start_byte(name));
        if (found == model_.declarations.end()) return std::nullopt;
        return found->second;
    }

    /// The symbol that a use of an identifier refers to.
    std::optional<std::size_t> used(TSNode identifier) const {
        const std::uint32_t at = ts_node_start_byte(identifier);
        auto it = std::lower_bound(
            model_.accesses.begin(), model_.accesses.end(), at,
            [](const semantic::Access& a, std::uint32_t p) { return a.position < p; });
        for (; it != model_.accesses.end() && it->position == at; ++it) {
            if (it->use) return it->symbol;
        }
        return std::nullopt;
    }

    /// The text of a string literal without its quotes.
    std::optional<std::string> literal(TSNode node) const {
        if (ts_node_is_null(node) || type_of(node) != "string") return std::nullopt;
        const std::string_view text = tree_.text(node);
        if (text.size() < 2) return std::nullopt;
        return std::string(text.substr(1, text.size() - 2));
    }

    /// The module of `require("x")`, if `node` is such a call.
    std::optional<std::string> required_module(TSNode node) const {
        if (ts_node_is_null(node) || type_of(node) != "call_expression") return std::nullopt;
        const TSNode function = child(node, "function");
        if (type_of(function) != "identifier" || tree_.text(function) != "require" ||
            used(function)) {
            return std::nullopt;
        }
        return literal(ts_node_named_child(child(node, "arguments"), 0));
    }

    void record(CallSite::Kind kind, std::size_t target = 0, std::string member = {},
                std::string reason = {}) {
        summary_.calls.push_back(
            {kind, scopes_.back().caller, target, std::move(member), std::move(reason), false});
    }

    void unresolved(std::string reason) {
        record(CallSite::Kind::Unresolved, 0, {}, std::move(reason));
    }

    void call(TSNode node) {
        TSNode function = child(node, "function");
        while (!ts_node_is_null(function) && type_of(function) == "parenthesized_expression") {
            function = ts_node_named_child(function, 0);
        }
        if (ts_node_is_null(function)) return;
        const std::string_view type = type_of(function);
        const bool is_require =
            type == "identifier" && tree_.text(function) == "require" && !used(function);

        if (type == "import" || is_require) {  // Loading a module is not a call.
            if (!literal(ts_node_named_child(child(node, "arguments"), 0))) {
                summary_.dynamic_imports.push_back({path_, tree_.location(node)});
            }
        } else if (type == "identifier") {
            if (const auto symbol = used(function)) {
                record(CallSite::Kind::Symbol, *symbol);
            } else {
                record(CallSite::Kind::External);
            }
        } else if (type == "member_expression") {
            member_call(function);
        } else if (parse::is_function_node(type)) {
            // The function is called where it is written; it is visited next.
            record(CallSite::Kind::Function, next_function_);
        } else if (type == "super") {
            unresolved("call through super");
        } else if (type == "subscript_expression") {
            unresolved("computed member");
        } else {
            unresolved("call of an expression");
        }
    }

    void member_call(TSNode function) {
        const TSNode object = child(function, "object");
        const TSNode property = child(function, "property");
        const std::string_view type = type_of(object);
        if (type == "this") {
            const std::size_t self = scopes_.back().self;
            if (self == none) return unresolved("method of an unknown object");
            classes_[self].calls.emplace_back(summary_.calls.size(), tree_.text(property));
            record(CallSite::Kind::Unresolved, 0, {}, "method not found in the class");
        } else if (type == "super") {
            unresolved("call through super");
        } else if (type == "identifier") {
            if (const auto symbol = used(object)) {
                record(CallSite::Kind::Member, *symbol, std::string(tree_.text(property)));
            } else {
                record(CallSite::Kind::External);
            }
        } else {
            unresolved("method of an unknown object");
        }
    }

    /// `this.m()` may precede the method, so it is linked after the walk.
    void link_this_calls() {
        for (const Class& owner : classes_) {
            for (const auto& [index, name] : owner.calls) {
                const auto method = owner.methods.find(name);
                if (method == owner.methods.end()) continue;
                CallSite& site = summary_.calls[index];
                site.kind = CallSite::Kind::Function;
                site.target = method->second;
                site.potential = true;  // A subclass can override the method.
            }
        }
    }

    void add_import(TSNode local, std::string module, std::string name) {
        if (const auto symbol = declared(local)) {
            summary_.imports.emplace(*symbol, Import{std::move(module), std::move(name)});
        }
    }

    void import_statement(TSNode node) {
        const std::uint32_t count = ts_node_named_child_count(node);
        const auto source = literal(child(node, "source"));
        for (std::uint32_t i = 0; i < count; ++i) {
            const TSNode part = ts_node_named_child(node, i);
            if (type_of(part) == "import_require_clause") {
                if (const auto module = literal(child(part, "source"))) {
                    add_import(ts_node_named_child(part, 0), *module, "*");
                }
            }
            if (type_of(part) != "import_clause" || !source) continue;
            const std::uint32_t clauses = ts_node_named_child_count(part);
            for (std::uint32_t j = 0; j < clauses; ++j) {
                const TSNode clause = ts_node_named_child(part, j);
                if (type_of(clause) == "identifier") {
                    add_import(clause, *source, "default");
                } else if (type_of(clause) == "namespace_import") {
                    add_import(ts_node_named_child(clause, 0), *source, "*");
                } else if (type_of(clause) == "named_imports") {
                    const std::uint32_t names = ts_node_named_child_count(clause);
                    for (std::uint32_t k = 0; k < names; ++k) {
                        const TSNode specifier = ts_node_named_child(clause, k);
                        const TSNode name = child(specifier, "name");
                        if (ts_node_is_null(name)) continue;
                        const TSNode alias = child(specifier, "alias");
                        add_import(ts_node_is_null(alias) ? name : alias, *source,
                                   std::string(tree_.text(name)));
                    }
                }
            }
        }
    }

    void export_name(std::string name, Export target) {
        summary_.exports.insert_or_assign(std::move(name), std::move(target));
    }

    /// Exports `name` as whatever `value` is: a name or a function.
    void export_value(std::string name, TSNode value) {
        if (ts_node_is_null(value)) return;
        if (parse::is_function_node(type_of(value))) {
            // Not yet visited, so it will get the next index.
            export_name(std::move(name), {std::nullopt, next_function_, std::nullopt});
        } else if (type_of(value) == "identifier" ||
                   type_of(value) == "shorthand_property_identifier") {
            if (const auto symbol = used(value)) {
                export_name(std::move(name), {symbol, std::nullopt, std::nullopt});
            }
        }
    }

    void export_statement(TSNode node) {
        const auto source = literal(child(node, "source"));
        bool is_default = false;
        bool star = false;
        const std::uint32_t tokens = ts_node_child_count(node);
        for (std::uint32_t i = 0; i < tokens; ++i) {
            const std::string_view token = type_of(ts_node_child(node, i));
            is_default = is_default || token == "default";
            star = star || token == "*";
        }

        const TSNode declaration = child(node, "declaration");
        if (!ts_node_is_null(declaration)) return export_declaration(declaration, is_default);
        if (is_default) return export_value("default", child(node, "value"));
        if (star && source) summary_.star_exports.push_back(*source);

        const std::uint32_t count = ts_node_named_child_count(node);
        for (std::uint32_t i = 0; i < count; ++i) {
            const TSNode part = ts_node_named_child(node, i);
            if (type_of(part) == "namespace_export" && source) {
                export_name(std::string(tree_.text(ts_node_named_child(part, 0))),
                            {std::nullopt, std::nullopt, Import{*source, "*"}});
            }
            if (type_of(part) != "export_clause") continue;
            const std::uint32_t names = ts_node_named_child_count(part);
            for (std::uint32_t j = 0; j < names; ++j) {
                const TSNode specifier = ts_node_named_child(part, j);
                const TSNode name = child(specifier, "name");
                if (ts_node_is_null(name)) continue;
                const TSNode alias = child(specifier, "alias");
                std::string exported(tree_.text(ts_node_is_null(alias) ? name : alias));
                if (source) {
                    export_name(std::move(exported),
                                {std::nullopt, std::nullopt,
                                 Import{*source, std::string(tree_.text(name))}});
                } else {
                    export_value(std::move(exported), name);
                }
            }
        }
    }

    void export_declaration(TSNode declaration, bool is_default) {
        const std::string_view type = type_of(declaration);
        if (type == "lexical_declaration" || type == "variable_declaration") {
            const std::uint32_t count = ts_node_named_child_count(declaration);
            for (std::uint32_t i = 0; i < count; ++i) {
                const TSNode name = child(ts_node_named_child(declaration, i), "name");
                if (const auto symbol = declared(name)) {
                    export_name(std::string(tree_.text(name)),
                                {symbol, std::nullopt, std::nullopt});
                }
            }
            return;
        }
        const TSNode name = child(declaration, "name");
        if (const auto symbol = declared(name)) {
            export_name(is_default ? "default" : std::string(tree_.text(name)),
                        {symbol, std::nullopt, std::nullopt});
        } else if (is_default) {
            export_value("default", declaration);
        }
    }

    /// `const a = require("x")` and `const {b, c: d} = require("x")`.
    void require_declarator(TSNode node) {
        const auto module = required_module(child(node, "value"));
        if (!module) return;
        const TSNode name = child(node, "name");
        if (type_of(name) == "identifier") return add_import(name, *module, "*");
        if (type_of(name) != "object_pattern") return;
        const std::uint32_t count = ts_node_named_child_count(name);
        for (std::uint32_t i = 0; i < count; ++i) {
            const TSNode part = ts_node_named_child(name, i);
            if (type_of(part) == "shorthand_property_identifier_pattern") {
                add_import(part, *module, std::string(tree_.text(part)));
            } else if (type_of(part) == "pair_pattern") {
                add_import(child(part, "value"), *module,
                           std::string(tree_.text(child(part, "key"))));
            }
        }
    }

    /// `module.exports = ...`, `module.exports.a = ...` and `exports.a = ...`.
    void commonjs_export(TSNode node) {
        const TSNode left = child(node, "left");
        const TSNode right = child(node, "right");
        if (type_of(left) != "member_expression") return;
        const std::string_view target = tree_.text(left);
        const std::string property(tree_.text(child(left, "property")));

        if (target == "module.exports") {
            if (type_of(right) != "object") return export_value("default", right);
            const std::uint32_t count = ts_node_named_child_count(right);
            for (std::uint32_t i = 0; i < count; ++i) {
                const TSNode part = ts_node_named_child(right, i);
                if (type_of(part) == "shorthand_property_identifier") {
                    export_value(std::string(tree_.text(part)), part);
                } else if (type_of(part) == "pair") {
                    const TSNode value = child(part, "value");
                    // Functions are numbered as they are visited; only names are
                    // safe to link from here.
                    if (type_of(value) == "identifier") {
                        export_value(std::string(tree_.text(child(part, "key"))), value);
                    }
                }
            }
        } else if (target.starts_with("exports.") || target.starts_with("module.exports.")) {
            export_value(property, right);
        }
    }

    const parse::SyntaxTree& tree_;
    const semantic::Model& model_;
    std::string path_;
    FileSummary summary_;
    std::size_t next_function_ = 0;
    std::vector<Scope> scopes_;
    std::vector<Class> classes_;
    std::vector<std::size_t> class_stack_;
};

}  // namespace

FileSummary summarize(const std::string& path, const parse::SyntaxTree& tree,
                      const semantic::Model& model,
                      const std::vector<metrics::FunctionMetric>& functions) {
    return Extractor(path, tree, model, functions).run();
}

}  // namespace scars::graph
