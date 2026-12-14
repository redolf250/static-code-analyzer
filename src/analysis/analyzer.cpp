#include "scars/analysis/analyzer.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <tuple>

#include "analysis/rules/rule.hpp"
#include "metrics/complexity.hpp"
#include "parse/syntax_tree.hpp"
#include "scars/core/path_utils.hpp"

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

void apply_rules(const std::vector<std::unique_ptr<Rule>>& rules, FileResult& result,
                 Timings& timings) {
    auto step = Clock::now();
    const auto graphs = graph::build_control_flow(*result.parsed.tree);
    timings.graph_ms += milliseconds_since(step);

    step = Clock::now();
    const semantic::Model model = semantic::build(*result.parsed.tree);
    result.functions = metrics::measure(*result.parsed.tree);
    for (const graph::ControlFlowGraph& graph : graphs) {
        result.cfg_nodes += graph.node_count();
        result.cfg_edges += graph.edge_count();
    }
    const FileContext context{result.path, model, result.functions, *result.parsed.tree, graphs};
    for (const auto& rule : rules) rule->run(context, result.findings);
    timings.analysis_ms += milliseconds_since(step);
    result.rules_applied = true;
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

std::vector<Finding> ProjectReport::ranked_findings(Severity minimum) const {
    std::vector<Finding> result;
    for (const FileResult& file : files) {
        for (const Finding& finding : file.findings) {
            if (finding.severity >= minimum) result.push_back(finding);
        }
    }
    // Higher severity and confidence first, then source order.
    std::stable_sort(result.begin(), result.end(), [](const Finding& a, const Finding& b) {
        return std::tie(b.severity, b.confidence, a.file, a.location.line, a.location.column) <
               std::tie(a.severity, a.confidence, b.file, b.location.line, b.location.column);
    });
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

    parse::Parser parser;
    const auto rules = default_rules();
    report.files.reserve(found.files.size());
    for (const ingest::SourceFile& file : found.files) {
        FileResult result;
        result.path = to_utf8(file.relative);
        try {
            auto step = Clock::now();
            const std::string content = read_file(file.path);
            report.timings.read_ms += milliseconds_since(step);

            step = Clock::now();
            result.parsed = parser.parse(content, file.language);
            report.timings.parse_ms += milliseconds_since(step);

            // Error recovery yields unreliable scopes, so rules need valid syntax.
            if (result.parsed.errors.empty() && !is_declaration_file(file.relative)) {
                apply_rules(rules, result, report.timings);
            }
        } catch (const std::exception& error) {
            result.failure = error.what();
        }
        result.parsed.tree.reset();  // Keeps memory use independent of project size.
        report.files.push_back(std::move(result));
    }

    report.timings.total_ms = milliseconds_since(started);
    return report;
}

}  // namespace scars::analysis
