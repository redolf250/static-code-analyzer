#include "scars/analysis/analyzer.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

#include "analysis/file_cache.hpp"
#include "analysis/impact.hpp"
#include "analysis/rules/rule.hpp"
#include "graph/call_summary.hpp"
#include "graph/module_aliases.hpp"
#include "metrics/complexity.hpp"
#include "parse/syntax_tree.hpp"
#include "scars/core/path_utils.hpp"
#include "scars/core/process_memory.hpp"

namespace fs = std::filesystem;

namespace scars::analysis {
namespace {

using Clock = std::chrono::steady_clock;

double milliseconds_since(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

std::string read_file(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("cannot open file");
    std::string content(static_cast<std::size_t>(fs::file_size(path)), '\0');
    stream.read(content.data(), static_cast<std::streamsize>(content.size()));
    if (stream.bad()) throw std::runtime_error("error while reading file");
    content.resize(static_cast<std::size_t>(stream.gcount()));
    return content;
}

/// TypeScript declaration files only describe code defined elsewhere.
bool is_declaration_file(const fs::path& path) {
    const std::string name = to_utf8(path.filename());
    return name.ends_with(".d.ts") || name.ends_with(".d.mts") || name.ends_with(".d.cts");
}

graph::FileSummary apply_rules(const std::vector<std::unique_ptr<Rule>>& rules,
                               FileResult& result, Timings& timings) {
    auto step = Clock::now();
    const auto graphs = graph::build_control_flow(*result.parsed.tree);
    timings.graph_ms += milliseconds_since(step);

    step = Clock::now();
    const semantic::Model model = semantic::build(*result.parsed.tree);
    result.functions = metrics::measure(*result.parsed.tree);
    result.loops = metrics::find_loops(*result.parsed.tree);
    for (const graph::ControlFlowGraph& graph : graphs) {
        result.cfg_nodes += graph.node_count();
        result.cfg_edges += graph.edge_count();
    }
    const FileContext context{result.path, model, result.functions, *result.parsed.tree, graphs};
    for (const auto& rule : rules) rule->run(context, result.findings);
    timings.analysis_ms += milliseconds_since(step);
    result.rules_applied = true;

    step = Clock::now();
    graph::FileSummary summary =
        graph::summarize(result.path, *result.parsed.tree, model, result.functions);
    timings.graph_ms += milliseconds_since(step);
    return summary;
}

/// "'a'", "'a' and 'b'", or the first few names of a longer list.
std::string list_names(const graph::CallGraph& graph, const std::vector<std::size_t>& group) {
    constexpr std::size_t shown = 4;
    std::string text;
    for (std::size_t i = 0; i < group.size() && i < shown; ++i) {
        if (i > 0) text += i + 1 == group.size() ? " and " : ", ";
        text += "'" + graph.nodes[group[i]].name + "'";
    }
    if (group.size() > shown) text += " and " + std::to_string(group.size() - shown) + " more";
    return text;
}

/// Links the calls between files and reports what only the whole project shows.
void analyze_calls(ProjectReport& report,
                   const std::vector<std::optional<graph::FileSummary>>& summaries,
                   const std::vector<std::string>& exclusions,
                   const std::optional<graph::ModuleAliases>& aliases) {
    std::vector<graph::ProjectFile> files;
    std::unordered_map<std::string, FileResult*> by_path;
    for (std::size_t i = 0; i < report.files.size(); ++i) {
        files.push_back({report.files[i].path, summaries[i] ? &*summaries[i] : nullptr});
        by_path.emplace(report.files[i].path, &report.files[i]);
    }
    graph::LinkedCalls linked = graph::link_calls(files, exclusions, aliases);
    report.call_graph = std::move(linked.graph);
    const graph::CallGraph& calls = report.call_graph;

    std::vector<std::size_t> fan_in(calls.nodes.size(), 0);
    std::vector<std::size_t> fan_out(calls.nodes.size(), 0);
    for (const graph::CallEdge& edge : calls.edges) {
        ++fan_out[edge.caller];
        ++fan_in[edge.callee];
    }
    for (std::size_t i = 0; i < report.files.size(); ++i) {
        if (!summaries[i]) continue;
        std::vector<metrics::FunctionMetric>& functions = report.files[i].functions;
        for (std::size_t f = 0; f < functions.size(); ++f) {
            functions[f].fan_in = fan_in[linked.first_node[i] + f];
            functions[f].fan_out = fan_out[linked.first_node[i] + f];
        }
    }

    const auto groups = graph::recursive_groups(calls);
    std::vector<std::size_t> group_of(calls.nodes.size(), groups.size());
    for (std::size_t g = 0; g < groups.size(); ++g) {
        for (const std::size_t node : groups[g]) group_of[node] = g;
    }
    std::vector<Confidence> confidence(groups.size(), Confidence::Confirmed);
    for (const graph::CallEdge& edge : calls.edges) {
        const std::size_t g = group_of[edge.caller];
        if (g < groups.size() && g == group_of[edge.callee]) {
            confidence[g] = std::min(confidence[g], edge.confidence);
        }
    }
    for (std::size_t g = 0; g < groups.size(); ++g) {
        const graph::CallNode& first = calls.nodes[groups[g].front()];
        const std::string description =
            groups[g].size() == 1
                ? "Function " + list_names(calls, groups[g]) + " calls itself."
                : "Functions " + list_names(calls, groups[g]) + " call each other recursively.";
        by_path.at(first.file)->findings.push_back(
            {"RECURSIVE_FUNCTION", first.file, first.location, Severity::Informational,
             confidence[g], description,
             "Make sure every path reaches a base case and the depth stays bounded."});
    }
}

/// Whether `directory` is the analyzed folder or somewhere below it.
bool is_inside(const fs::path& directory, const fs::path& root) {
    std::error_code error;
    fs::path probe = fs::absolute(directory, error).lexically_normal();
    while (true) {
        if (fs::exists(probe, error) && fs::equivalent(probe, root, error)) return true;
        const fs::path parent = probe.parent_path();
        if (parent == probe || parent.empty()) return false;
        probe = parent;
    }
}

template <typename Predicate>
std::size_t count_files(const std::vector<FileResult>& files, Predicate predicate) {
    return static_cast<std::size_t>(std::count_if(files.begin(), files.end(), predicate));
}

}  // namespace

std::size_t ProjectReport::files_parsed_cleanly() const {
    return count_files(files, [](const FileResult& f) { return f.clean(); });
}

std::size_t ProjectReport::files_with_syntax_errors() const {
    return count_files(files, [](const FileResult& f) { return !f.parsed.errors.empty(); });
}

std::size_t ProjectReport::files_failed() const {
    return count_files(files, [](const FileResult& f) { return !f.failure.empty(); });
}

std::size_t ProjectReport::files_without_rules() const {
    return count_files(files, [](const FileResult& f) { return !f.rules_applied; });
}

std::size_t ProjectReport::syntax_errors() const {
    std::size_t total = 0;
    for (const FileResult& f : files) total += f.parsed.errors.size();
    return total;
}

std::size_t ProjectReport::functions() const {
    std::size_t total = 0;
    for (const FileResult& f : files) total += f.parsed.functions;
    return total;
}

std::size_t ProjectReport::cfg_nodes() const {
    std::size_t total = 0;
    for (const FileResult& f : files) total += f.cfg_nodes;
    return total;
}

std::size_t ProjectReport::cfg_edges() const {
    std::size_t total = 0;
    for (const FileResult& f : files) total += f.cfg_edges;
    return total;
}

std::size_t ProjectReport::classes() const {
    std::size_t total = 0;
    for (const FileResult& f : files) total += f.parsed.classes;
    return total;
}

parse::ConstructCounts ProjectReport::constructs() const {
    parse::ConstructCounts total;
    for (const FileResult& f : files) total += f.parsed.constructs;
    return total;
}

std::vector<Finding> ProjectReport::ranked_findings(Severity minimum) const {
    FindingFilter filter;
    filter.minimum_severity = minimum;
    return ranked_findings(filter);
}

std::vector<Finding> ProjectReport::ranked_findings(const FindingFilter& filter,
                                                    FindingOrder order) const {
    std::vector<Finding> result;
    for (const FileResult& file : files) {
        for (const Finding& finding : file.findings) {
            if (filter.matches(finding)) result.push_back(finding);
        }
    }
    const auto by_severity = [](const Finding& a, const Finding& b) {
        return std::tie(b.severity, b.confidence, a.file, a.location.line, a.location.column) <
               std::tie(a.severity, a.confidence, b.file, b.location.line, b.location.column);
    };
    if (order == FindingOrder::File) {
        std::stable_sort(result.begin(), result.end(), [](const Finding& a, const Finding& b) {
            return std::tie(a.file, a.location.line, a.location.column, b.severity) <
                   std::tie(b.file, b.location.line, b.location.column, a.severity);
        });
    } else if (order == FindingOrder::Impact) {
        std::stable_sort(result.begin(), result.end(), [&](const Finding& a, const Finding& b) {
            if (a.impact.score != b.impact.score) return a.impact.score > b.impact.score;
            return by_severity(a, b);
        });
    } else {
        // Higher severity and confidence first, then source order.
        std::stable_sort(result.begin(), result.end(), by_severity);
    }
    return result;
}

ProjectReport analyze(const fs::path& root, const Options& options) {
    const auto started = Clock::now();
    ProjectReport report;

    ingest::DiscoveryResult found = ingest::discover(root, options.exclusions);
    report.timings.discovery_ms = milliseconds_since(started);
    report.warnings = std::move(found.warnings);

    // "." and trailing slashes have no usable file name until made absolute.
    fs::path absolute = fs::absolute(root).lexically_normal();
    if (!absolute.has_filename()) absolute = absolute.parent_path();
    report.project = to_utf8(absolute.filename());

    // Path aliases come from a tsconfig.json at the root of a project.
    std::optional<graph::ModuleAliases> aliases;
    std::error_code directory_error;
    if (fs::is_directory(root, directory_error)) {
        aliases = graph::read_module_aliases(root, report.warnings);
        if (aliases) {
            report.module_aliases = {true, aliases->paths.size(), aliases->base_url};
        }
    }

    std::optional<FileCache> cache;
    if (options.cache_directory) {
        std::error_code cache_error;
        if (fs::is_directory(root, cache_error) && is_inside(*options.cache_directory, root)) {
            throw std::runtime_error("the cache folder must be outside the analyzed folder");
        }
        cache.emplace(*options.cache_directory);
        report.cache.enabled = true;
    }

    parse::Parser parser;
    const auto rules = default_rules();
    report.files.reserve(found.files.size());
    std::vector<std::optional<graph::FileSummary>> summaries(found.files.size());
    for (const ingest::SourceFile& file : found.files) {
        FileResult result;
        result.path = to_utf8(file.relative);
        std::optional<graph::FileSummary>& summary = summaries[report.files.size()];
        bool reused = false;
        std::uint64_t hash = 0;
        try {
            auto step = Clock::now();
            const std::string content = read_file(file.path);
            if (cache) {
                hash = content_hash(content);
                reused = cache->load(result.path, hash, result, summary);
            }
            report.timings.read_ms += milliseconds_since(step);

            if (!reused) {
                step = Clock::now();
                result.parsed = parser.parse(content, file.language);
                report.timings.parse_ms += milliseconds_since(step);

                // Error recovery yields unreliable scopes, so rules need valid syntax.
                if (result.parsed.errors.empty() && !is_declaration_file(file.relative)) {
                    summary = apply_rules(rules, result, report.timings);
                }
            }
        } catch (const std::exception& error) {
            result.failure = error.what();
        }
        result.parsed.tree.reset();  // Keeps memory use independent of project size.
        if (cache && !reused && result.failure.empty()) cache->store(result.path, hash, result, summary);
        report.files.push_back(std::move(result));
    }

    if (cache) {
        report.cache = cache->statistics();
        report.cache.enabled = true;
        if (report.cache.write_failures > 0) {
            report.warnings.push_back("cache: could not write " +
                                      std::to_string(report.cache.write_failures) + " entries");
        }
    }

    const auto linking = Clock::now();
    analyze_calls(report, summaries, options.exclusions, aliases);
    report.timings.graph_ms += milliseconds_since(linking);

    const auto estimating = Clock::now();
    for (FileResult& file : report.files) estimate_impact(file);
    report.timings.analysis_ms += milliseconds_since(estimating);

    report.timings.total_ms = milliseconds_since(started);
    report.timings.peak_memory_bytes = peak_memory_bytes();
    return report;
}

}  // namespace scars::analysis
