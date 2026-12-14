#include "analysis/rules/rule.hpp"

namespace scars::analysis {
namespace {

/// UNUSED_VARIABLE and UNUSED_IMPORT. Parameters, functions and classes are not
/// reported.
class UnusedDeclarationRule final : public Rule {
public:
    void run(const FileContext& file, std::vector<Finding>& findings) const override {
        for (const semantic::Symbol& symbol : file.model.symbols) {
            const bool is_import = symbol.kind == semantic::SymbolKind::Import;
            if (!is_import && symbol.kind != semantic::SymbolKind::Variable) continue;
            if (symbol.reads > 0 || symbol.exported || symbol.ambient || symbol.rest_sibling ||
                symbol.documented || symbol.name.starts_with('_')) {
                continue;
            }
            // JSX can depend on React without naming it.
            if (is_import && symbol.name == "React" && file.model.has_jsx) continue;

            // eval can use the name, and top-level names of a script are global.
            const bool uncertain = file.model.dynamic_scopes[symbol.scope] ||
                                   (symbol.scope == 0 && !file.model.is_module);

            const std::string problem =
                symbol.writes > 0 ? "is assigned but never read" : "is never used";
            findings.push_back(
                {is_import ? "UNUSED_IMPORT" : "UNUSED_VARIABLE", file.path, symbol.location,
                 is_import ? Severity::Low : Severity::Medium,
                 uncertain ? Confidence::Potential : Confidence::Confirmed,
                 std::string(is_import ? "Import '" : "Variable '") + symbol.name + "' " +
                     problem + ".",
                 is_import ? "Remove the import."
                 : symbol.writes > 0
                     ? "Remove the variable together with its assignments, or use its value."
                     : "Remove the declaration, keeping any side effects of its value."});
        }
    }
};

}  // namespace

std::unique_ptr<Rule> make_unused_declaration_rule() {
    return std::make_unique<UnusedDeclarationRule>();
}

}  // namespace scars::analysis
