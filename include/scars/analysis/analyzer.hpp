#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "scars/analysis/finding.hpp"
#include "scars/graph/call_graph.hpp"
#include "scars/ingest/file_discovery.hpp"
#include "scars/metrics/function_metric.hpp"
#include "scars/parse/parser.hpp"

namespace scars::analysis {

/// How findings are listed.
enum class FindingOrder {
    Severity,  ///< Severity, then confidence, then position. The default.
    Impact,    ///< Estimated impact, then as above.
    File,      ///< Source order.
};

struct FileResult {
    std::string path;     ///< Relative to the analysis root, UTF-8.
    std::string failure;  ///< Non-empty if the file could not be read or analyzed.
    parse::ParseResult parsed;  ///< The syntax tree is released after analysis.
    std::vector<metrics::FunctionMetric> functions;
    std::vector<Finding> findings;
    std::vector<parse::Range> loops;  ///< Loop extents, for estimating impact.
    std::size_t cfg_nodes = 0;
    std::size_t cfg_edges = 0;
    /// False for files that failed, have syntax errors or only declare types.
    bool rules_applied = false;

    bool clean() const { return failure.empty() && parsed.errors.empty(); }
};

struct Timings {
    double discovery_ms = 0;
    double read_ms = 0;
    double parse_ms = 0;
    double graph_ms = 0;  ///< Control flow and call graph construction.
    double analysis_ms = 0;  ///< Semantic model, metrics and rules.
    double total_ms = 0;
    /// Most physical memory the process had used by the end of the analysis, in
    /// bytes; 0 if unknown. Not a time, but measured for the same run.
    std::size_t peak_memory_bytes = 0;
};

/// How the on-disk cache of per-file results was used, if one was given.
struct CacheStatistics {
    bool enabled = false;
    std::size_t hits = 0;      ///< Files whose stored results were reused.
    std::size_t misses = 0;    ///< Files analyzed afresh (includes damaged entries).
    std::size_t damaged = 0;   ///< Entries that could not be read and were replaced.
    std::size_t stored = 0;    ///< Entries written.
    std::size_t write_failures = 0;
};

/// What the analysis took from a tsconfig.json at the root.
struct ModuleAliasInfo {
    bool found = false;  ///< A tsconfig.json with baseUrl or paths was used.
    std::size_t path_patterns = 0;
    std::optional<std::string> base_url;
};

struct ProjectReport {
    std::string project;
    std::vector<FileResult> files;
    std::vector<std::string> warnings;
    graph::CallGraph call_graph;
    ModuleAliasInfo module_aliases;
    CacheStatistics cache;
    Timings timings;

    std::size_t files_parsed_cleanly() const;
    std::size_t files_with_syntax_errors() const;
    std::size_t files_failed() const;
    std::size_t files_without_rules() const;
    std::size_t syntax_errors() const;
    std::size_t functions() const;
    std::size_t classes() const;
    parse::ConstructCounts constructs() const;  ///< Totals over all files.
    std::size_t cfg_nodes() const;
    std::size_t cfg_edges() const;

    /// Findings that pass the filter, in the given order.
    std::vector<Finding> ranked_findings(const FindingFilter& filter,
                                         FindingOrder order = FindingOrder::Severity) const;
    /// Findings at `minimum` severity or above, most important first.
    std::vector<Finding> ranked_findings(Severity minimum = Severity::Informational) const;
};

struct Options {
    std::vector<std::string> exclusions = ingest::default_exclusions();
    /// Where to keep per-file results between runs. Must be outside the analyzed folder.
    std::optional<std::filesystem::path> cache_directory;
};

/// Runs the pipeline over a file or directory. A failure in one file is
/// recorded in its FileResult and does not stop the others.
ProjectReport analyze(const std::filesystem::path& root, const Options& options = {});

}  // namespace scars::analysis
