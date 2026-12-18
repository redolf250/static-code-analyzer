#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "graph/module_aliases.hpp"
#include "parse/syntax_tree.hpp"
#include "scars/graph/call_graph.hpp"
#include "scars/metrics/function_metric.hpp"
#include "semantic/semantic_model.hpp"

namespace scars::graph {

/// The caller of code outside any function.
inline constexpr std::size_t module_caller = static_cast<std::size_t>(-1);

struct Import {
    std::string module;  ///< Specifier as written, such as "./parser".
    std::string name;    ///< Exported name, "default", or "*" for the whole module.
};

/// What a module exports under one name: exactly one member is set.
struct Export {
    std::optional<std::size_t> symbol;
    std::optional<std::size_t> function;
    std::optional<Import> from;  ///< Re-export.
};

/// What a class offers to callers.
struct ClassInfo {
    std::optional<std::size_t> constructor;                ///< Function index.
    std::unordered_map<std::string, std::size_t> statics;  ///< Static methods by name.
};

struct CallSite {
    enum class Kind {
        Function,    ///< A function of this file, known directly.
        Symbol,      ///< A name bound in this file.
        Member,      ///< `symbol.member()`.
        Construct,   ///< `new symbol()`, or `new symbol.member()` with `member` set.
        External,    ///< A global.
        Unresolved,  ///< `reason` says why.
    };
    Kind kind;
    std::size_t caller;  ///< Function index, or module_caller.
    std::size_t target = 0;  ///< Function or symbol index.
    std::string member;
    std::string reason;
    bool potential = false;
};

/// Everything needed about one file to link calls after its tree is freed.
struct FileSummary {
    std::vector<CallNode> functions;  ///< In the order of metrics::measure.
    std::vector<CallSite> calls;
    std::unordered_map<std::size_t, std::size_t> symbol_functions;
    std::unordered_map<std::size_t, ClassInfo> classes;  ///< By the symbol of the class.
    std::unordered_map<std::size_t, Import> imports;  ///< By local symbol.
    std::unordered_map<std::string, Export> exports;
    std::vector<std::string> star_exports;  ///< `export * from "..."`.
    std::vector<bool> reassigned;           ///< Per symbol.
    std::vector<DynamicImport> dynamic_imports;
};

FileSummary summarize(const std::string& path, const parse::SyntaxTree& tree,
                      const semantic::Model& model,
                      const std::vector<metrics::FunctionMetric>& functions);

struct ProjectFile {
    std::string path;            ///< Relative, with forward slashes.
    const FileSummary* summary;  ///< Null if the file was not analyzed.
};

struct LinkedCalls {
    CallGraph graph;
    std::vector<std::size_t> first_node;  ///< Per file, the node of its first function.
};

/// Resolves imports between the files and connects callers to callees.
LinkedCalls link_calls(const std::vector<ProjectFile>& files,
                       const std::vector<std::string>& excluded_names,
                       const std::optional<ModuleAliases>& aliases = std::nullopt);

/// Groups of nodes that call each other, including a node that calls itself.
/// Each group is sorted; the groups are in order of their first node.
std::vector<std::vector<std::size_t>> recursive_groups(const CallGraph& graph);

}  // namespace scars::graph
