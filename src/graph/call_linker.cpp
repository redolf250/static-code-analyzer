#include <algorithm>
#include <array>
#include <filesystem>
#include <map>
#include <string_view>
#include <unordered_set>

#include "graph/call_summary.hpp"
#include "scars/core/path_utils.hpp"

namespace scars::graph {
namespace {

using analysis::Confidence;

/// Re-export chains longer than this are treated as unresolved.
constexpr int max_re_exports = 100;

constexpr std::array<std::string_view, 8> extensions = {".ts",  ".tsx", ".js",  ".jsx",
                                                        ".mjs", ".cjs", ".mts", ".cts"};

/// Where a name leads.
struct Target {
    enum class Kind { Function, Class, Module, External, Unresolved, ImplicitConstructor };
    Kind kind = Kind::Unresolved;
    std::size_t file = 0;      ///< For Function, Class and Module.
    std::size_t function = 0;  ///< For Function.
    std::size_t symbol = 0;    ///< For Class: the symbol the class is bound to.
    bool potential = false;
    std::string reason = "not a known function";
};

Target failed(std::string reason) {
    Target target;
    target.reason = std::move(reason);
    return target;
}

Target external() {
    Target target;
    target.kind = Target::Kind::External;
    return target;
}

class Linker {
public:
    Linker(const std::vector<ProjectFile>& files, const std::vector<std::string>& excluded,
           const std::optional<ModuleAliases>& aliases)
        : files_(files), excluded_(excluded.begin(), excluded.end()), aliases_(aliases) {
        for (std::size_t i = 0; i < files.size(); ++i) paths_.emplace(files[i].path, i);
    }

    LinkedCalls run() {
        CallGraph& graph = result_.graph;
        for (const ProjectFile& file : files_) {
            result_.first_node.push_back(graph.nodes.size());
            if (file.summary == nullptr) continue;
            graph.nodes.insert(graph.nodes.end(), file.summary->functions.begin(),
                               file.summary->functions.end());
            graph.dynamic_imports.insert(graph.dynamic_imports.end(),
                                         file.summary->dynamic_imports.begin(),
                                         file.summary->dynamic_imports.end());
        }
        for (std::size_t i = 0; i < files_.size(); ++i) {
            if (files_[i].summary != nullptr) link_file(i);
        }
        for (const auto& [ends, edge] : edges_) graph.edges.push_back(edge);
        return std::move(result_);
    }

private:
    void link_file(std::size_t index) {
        const FileSummary& file = *files_[index].summary;
        std::size_t module_node = module_caller;

        for (const CallSite& site : file.calls) {
            const Target target = resolve(index, site);
            if (target.kind == Target::Kind::External) {
                ++result_.graph.external_calls;
                continue;
            }
            if (target.kind == Target::Kind::ImplicitConstructor) {
                ++result_.graph.implicit_constructor_calls;
                continue;
            }
            if (target.kind != Target::Kind::Function) {
                ++result_.graph.unresolved[target.reason];
                continue;
            }

            std::size_t caller = 0;
            if (site.caller != module_caller) {
                caller = result_.first_node[index] + site.caller;
            } else {
                if (module_node == module_caller) {
                    module_node = result_.graph.nodes.size();
                    result_.graph.nodes.push_back({files_[index].path, "<module>", {}});
                }
                caller = module_node;
            }
            const std::size_t callee = result_.first_node[target.file] + target.function;
            const Confidence confidence =
                target.potential ? Confidence::Potential : Confidence::Confirmed;
            auto [entry, inserted] =
                edges_.try_emplace({caller, callee}, CallEdge{caller, callee, 0, confidence});
            ++entry->second.calls;
            // One certain call site is enough to make the dependency certain.
            entry->second.confidence = std::max(entry->second.confidence, confidence);
        }
    }

    Target resolve(std::size_t index, const CallSite& site) const {
        const FileSummary& file = *files_[index].summary;
        Target target;
        switch (site.kind) {
            case CallSite::Kind::External: return external();
            case CallSite::Kind::Unresolved: return failed(site.reason);
            case CallSite::Kind::Function:
                target.kind = Target::Kind::Function;
                target.file = index;
                target.function = site.target;
                target.potential = site.potential;
                return target;
            case CallSite::Kind::Symbol:
                target = resolve_symbol(index, site.target, 0);
                // Calling a CommonJS module itself calls what it assigns to module.exports.
                if (target.kind == Target::Kind::Module) {
                    target = resolve_export(target.file, "default", 0);
                }
                if (target.kind == Target::Kind::Class) return failed("class called without new");
                return target;
            case CallSite::Kind::Member:
                // Only a member of an imported module, or a static method of a class, can
                // be followed.
                if (!file.imports.contains(site.target) && !file.classes.contains(site.target)) {
                    return failed("method of an unknown object");
                }
                target = resolve_symbol(index, site.target, 0);
                if (target.kind == Target::Kind::Module) {
                    target = resolve_export(target.file, site.member, 0);
                    return target.kind == Target::Kind::Class ? failed("class called without new")
                                                              : target;
                }
                if (target.kind == Target::Kind::Class) return static_method(target, site.member);
                if (target.kind == Target::Kind::External) return target;
                return failed("method of an unknown object");
            case CallSite::Kind::Construct:
                return resolve_construct(index, site);
        }
        return target;
    }

    /// `new X()` where X is a class, or an old-style constructor function.
    Target resolve_construct(std::size_t index, const CallSite& site) const {
        const FileSummary& file = *files_[index].summary;
        Target target;
        if (site.member.empty()) {
            target = resolve_symbol(index, site.target, 0);
            if (target.kind == Target::Kind::Module) {  // module.exports = class
                target = resolve_export(target.file, "default", 0);
            }
        } else {
            if (!file.imports.contains(site.target)) return failed("constructor of an unknown class");
            target = resolve_symbol(index, site.target, 0);
            if (target.kind == Target::Kind::Module) {
                target = resolve_export(target.file, site.member, 0);
            } else if (target.kind != Target::Kind::External) {
                return failed("constructor of an unknown class");
            }
        }
        if (target.kind != Target::Kind::Class) return target;

        const ClassInfo& info = files_[target.file].summary->classes.at(target.symbol);
        Target constructor;
        constructor.potential = target.potential;
        if (!info.constructor) {
            constructor.kind = Target::Kind::ImplicitConstructor;
            return constructor;
        }
        constructor.kind = Target::Kind::Function;
        constructor.file = target.file;
        constructor.function = *info.constructor;
        return constructor;
    }

    Target static_method(const Target& cls, const std::string& name) const {
        const ClassInfo& info = files_[cls.file].summary->classes.at(cls.symbol);
        const auto found = info.statics.find(name);
        if (found == info.statics.end()) return failed("method of an unknown object");
        Target target;
        target.kind = Target::Kind::Function;
        target.file = cls.file;
        target.function = found->second;
        target.potential = cls.potential;
        return target;
    }

    Target resolve_symbol(std::size_t index, std::size_t symbol, int depth) const {
        const FileSummary& file = *files_[index].summary;
        const auto function = file.symbol_functions.find(symbol);
        if (function != file.symbol_functions.end()) {
            Target target;
            target.kind = Target::Kind::Function;
            target.file = index;
            target.function = function->second;
            target.potential = file.reassigned[symbol];
            return target;
        }
        const auto import = file.imports.find(symbol);
        if (import != file.imports.end()) return resolve_import(index, import->second, depth);
        if (file.classes.contains(symbol)) {
            Target target;
            target.kind = Target::Kind::Class;
            target.file = index;
            target.symbol = symbol;
            target.potential = file.reassigned[symbol];
            return target;
        }
        return failed("parameter or variable");
    }

    Target resolve_import(std::size_t from, const Import& import, int depth) const {
        Target module = resolve_module(from, import.module);
        if (module.kind != Target::Kind::Module || import.name == "*") return module;
        return resolve_export(module.file, import.name, depth + 1);
    }

    Target resolve_export(std::size_t index, const std::string& name, int depth) const {
        std::unordered_set<std::size_t> visited;
        return find_export(index, name, depth, visited);
    }

    Target find_export(std::size_t index, const std::string& name, int depth,
                       std::unordered_set<std::size_t>& visited) const {
        if (depth > max_re_exports || !visited.insert(index).second) {
            return failed("export not found");
        }
        const FileSummary* file = files_[index].summary;
        if (file == nullptr) return failed("target file was not analyzed");

        const auto found = file->exports.find(name);
        if (found != file->exports.end()) {
            const Export& entry = found->second;
            if (entry.function) {
                Target target;
                target.kind = Target::Kind::Function;
                target.file = index;
                target.function = *entry.function;
                return target;
            }
            if (entry.symbol) return resolve_symbol(index, *entry.symbol, depth + 1);
            Target module = resolve_module(index, entry.from->module);
            if (module.kind != Target::Kind::Module || entry.from->name == "*") return module;
            return find_export(module.file, entry.from->name, depth + 1, visited);
        }
        if (name != "default") {
            for (const std::string& specifier : file->star_exports) {
                const Target module = resolve_module(index, specifier);
                if (module.kind != Target::Kind::Module) continue;
                Target target = find_export(module.file, name, depth + 1, visited);
                if (target.kind != Target::Kind::Unresolved) return target;
            }
        }
        return failed("export not found");
    }

    Target resolve_module(std::size_t from, const std::string& specifier) const {
        const auto as_path = [](const std::string& text) {
            return std::filesystem::path(std::u8string(text.begin(), text.end()));
        };
        if (specifier.starts_with('.')) {
            return locate((as_path(files_[from].path).parent_path() / as_path(specifier))
                              .lexically_normal());
        }
        if (!aliases_) return external();  // A package.

        // A path alias or a name relative to baseUrl, if it leads to a file we have;
        // anything else is a package. The answer does not depend on the importer.
        const auto cached = alias_cache_.find(specifier);
        if (cached != alias_cache_.end()) return cached->second;
        Target result = external();
        for (const std::string& candidate : alias_candidates(*aliases_, specifier)) {
            const Target found = locate(as_path(candidate.empty() ? "." : candidate));
            if (found.kind == Target::Kind::Module || found.reason == "target file was not analyzed") {
                result = found;
                break;
            }
        }
        alias_cache_.emplace(specifier, result);
        return result;
    }

    /// The file a path (relative to the root, without an extension) refers to.
    Target locate(const std::filesystem::path& joined) const {
        std::string base = to_utf8(joined);
        if (base == ".") base.clear();
        if (base.ends_with('/')) base.pop_back();
        for (const std::filesystem::path& part : joined) {
            if (excluded_.contains(to_utf8(part))) return external();
        }

        std::vector<std::string> candidates = {base};
        // TypeScript sources import "./x.js" to mean x.ts.
        for (const auto& [written, source] :
             {std::pair<std::string_view, std::string_view>{".js", ".ts"},
              {".js", ".tsx"}, {".jsx", ".tsx"}, {".mjs", ".mts"}, {".cjs", ".cts"}}) {
            if (base.ends_with(written)) {
                candidates.push_back(base.substr(0, base.size() - written.size()) +
                                     std::string(source));
            }
        }
        for (const std::string_view extension : extensions) {
            candidates.push_back(base + std::string(extension));
        }
        for (const std::string_view extension : extensions) {
            candidates.push_back((base.empty() ? "index" : base + "/index") +
                                 std::string(extension));
        }

        for (const std::string& candidate : candidates) {
            const auto found = paths_.find(candidate);
            if (found == paths_.end()) continue;
            Target target;
            target.kind = Target::Kind::Module;
            target.file = found->second;
            if (files_[target.file].summary == nullptr) {
                return failed("target file was not analyzed");
            }
            return target;
        }
        // Data and style files are not code this graph could follow.
        const std::string extension = to_utf8(joined.extension());
        if (extension == ".json" || extension == ".css" || extension == ".wasm") return external();
        return failed("module not found");
    }

    const std::vector<ProjectFile>& files_;
    std::unordered_set<std::string> excluded_;
    std::unordered_map<std::string, std::size_t> paths_;
    std::map<std::pair<std::size_t, std::size_t>, CallEdge> edges_;
    const std::optional<ModuleAliases>& aliases_;
    mutable std::unordered_map<std::string, Target> alias_cache_;
    LinkedCalls result_;
};

}  // namespace

LinkedCalls link_calls(const std::vector<ProjectFile>& files,
                       const std::vector<std::string>& excluded_names,
                       const std::optional<ModuleAliases>& aliases) {
    return Linker(files, excluded_names, aliases).run();
}

std::vector<std::vector<std::size_t>> recursive_groups(const CallGraph& graph) {
    // Tarjan's strongly connected components, with an explicit stack so that
    // long call chains cannot overflow.
    const std::size_t count = graph.nodes.size();
    std::vector<std::vector<std::size_t>> callees(count);
    std::vector<bool> calls_itself(count, false);
    for (const CallEdge& edge : graph.edges) {
        callees[edge.caller].push_back(edge.callee);
        if (edge.caller == edge.callee) calls_itself[edge.caller] = true;
    }

    constexpr std::size_t unvisited = static_cast<std::size_t>(-1);
    std::vector<std::size_t> order(count, unvisited);
    std::vector<std::size_t> low(count, 0);
    std::vector<bool> on_stack(count, false);
    std::vector<std::size_t> stack;
    std::vector<std::pair<std::size_t, std::size_t>> work;  // Node and next callee.
    std::vector<std::vector<std::size_t>> groups;
    std::size_t next = 0;

    const auto visit = [&](std::size_t node) {
        order[node] = low[node] = next++;
        stack.push_back(node);
        on_stack[node] = true;
        work.emplace_back(node, 0);
    };

    for (std::size_t root = 0; root < count; ++root) {
        if (order[root] != unvisited) continue;
        visit(root);
        while (!work.empty()) {
            const std::size_t node = work.back().first;
            if (work.back().second < callees[node].size()) {
                const std::size_t callee = callees[node][work.back().second++];
                if (order[callee] == unvisited) {
                    visit(callee);
                } else if (on_stack[callee]) {
                    low[node] = std::min(low[node], order[callee]);
                }
                continue;
            }
            work.pop_back();
            if (!work.empty()) {
                const std::size_t parent = work.back().first;
                low[parent] = std::min(low[parent], low[node]);
            }
            if (low[node] != order[node]) continue;

            std::vector<std::size_t> group;
            while (true) {
                const std::size_t member = stack.back();
                stack.pop_back();
                on_stack[member] = false;
                group.push_back(member);
                if (member == node) break;
            }
            if (group.size() > 1 || calls_itself[node]) {
                std::sort(group.begin(), group.end());
                groups.push_back(std::move(group));
            }
        }
    }
    std::sort(groups.begin(), groups.end());
    return groups;
}

}  // namespace scars::graph
