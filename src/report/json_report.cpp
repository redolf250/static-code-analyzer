#include <nlohmann/json.hpp>

#include "scars/report/report.hpp"

namespace scars::report {

std::string to_json(const analysis::ProjectReport& report, const ReportOptions& options) {
    using Json = nlohmann::ordered_json;

    Json findings = Json::array();
    for (const analysis::Finding& finding : report.ranked_findings(options.minimum_severity)) {
        findings.push_back({{"rule", finding.rule},
                            {"file", finding.file},
                            {"line", finding.location.line},
                            {"column", finding.location.column},
                            {"severity", analysis::to_string(finding.severity)},
                            {"confidence", analysis::to_string(finding.confidence)},
                            {"description", finding.description},
                            {"suggestion", finding.suggestion}});
    }

    Json errors = Json::array();
    Json failures = Json::array();
    Json skipped = Json::array();
    Json metrics = Json::array();
    for (const analysis::FileResult& file : report.files) {
        for (const parse::SyntaxError& error : file.parsed.errors) {
            errors.push_back({{"file", file.path},
                              {"line", error.location.line},
                              {"column", error.location.column},
                              {"message", error.message}});
        }
        if (!file.failure.empty()) {
            failures.push_back({{"file", file.path}, {"message", file.failure}});
        }
        if (!file.rules_applied) skipped.push_back(file.path);
        for (const metrics::FunctionMetric& function : file.functions) {
            metrics.push_back({{"file", file.path},
                               {"function", function.name},
                               {"line", function.location.line},
                               {"complexity", function.complexity}});
        }
    }

    Json document = {
        {"project", report.project},
        {"tool_version", SCARS_VERSION},
        {"files_analyzed", report.files.size()},
        {"files_parsed", report.files_parsed_cleanly()},
        {"files_with_syntax_errors", report.files_with_syntax_errors()},
        {"files_failed", report.files_failed()},
        {"functions_identified", report.functions()},
        {"classes_identified", report.classes()},
        {"cfg_nodes", report.cfg_nodes()},
        {"cfg_edges", report.cfg_edges()},
        {"findings_count", findings.size()},
        {"findings", findings},
        {"rules_skipped_files", skipped},
        {"syntax_errors", errors},
        {"failures", failures},
        {"warnings", report.warnings},
        {"timings_ms",
         {{"discovery", report.timings.discovery_ms},
          {"read", report.timings.read_ms},
          {"parse", report.timings.parse_ms},
          {"graph", report.timings.graph_ms},
          {"analysis", report.timings.analysis_ms},
          {"total", report.timings.total_ms}}}};
    if (options.metrics) document["metrics"] = metrics;

    // Replace invalid UTF-8 (possible in file names on Linux) instead of throwing.
    return document.dump(2, ' ', false, Json::error_handler_t::replace);
}

}  // namespace scars::report
