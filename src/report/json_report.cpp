#include <nlohmann/json.hpp>

#include "scars/report/report.hpp"

namespace scars::report {

std::string to_json(const analysis::ProjectReport& report, const ReportOptions& options) {
    using Json = nlohmann::ordered_json;

    Json findings = Json::array();
    for (const analysis::Finding& finding : report.ranked_findings(options.filter, options.order)) {
        findings.push_back({{"rule", finding.rule},
                            {"file", finding.file},
                            {"line", finding.location.line},
                            {"column", finding.location.column},
                            {"category", analysis::category_of(finding.rule)},
                            {"severity", analysis::to_string(finding.severity)},
                            {"confidence", analysis::to_string(finding.confidence)},
                            {"description", finding.description},
                            {"suggestion", finding.suggestion},
                            {"estimated_impact",
                             {{"level", analysis::impact_level(finding.impact.score)},
                              {"score", finding.impact.score},
                              {"loop_depth", finding.impact.loop_depth},
                              {"callers", finding.impact.callers}}}});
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
                               {"complexity", function.complexity},
                               {"fan_in", function.fan_in},
                               {"fan_out", function.fan_out}});
        }
    }

    const graph::CallGraph& calls = report.call_graph;
    Json nodes = Json::array();
    for (std::size_t i = 0; i < calls.nodes.size(); ++i) {
        nodes.push_back({{"id", i},
                         {"file", calls.nodes[i].file},
                         {"function", calls.nodes[i].name},
                         {"line", calls.nodes[i].location.line}});
    }
    Json edges = Json::array();
    for (const graph::CallEdge& edge : calls.edges) {
        edges.push_back({{"from", edge.caller},
                         {"to", edge.callee},
                         {"calls", edge.calls},
                         {"confidence", analysis::to_string(edge.confidence)}});
    }
    Json dynamic_imports = Json::array();
    for (const graph::DynamicImport& import : calls.dynamic_imports) {
        dynamic_imports.push_back({{"file", import.file},
                                   {"line", import.location.line},
                                   {"column", import.location.column}});
    }
    Json call_graph = {{"nodes", nodes},
                       {"edges", edges},
                       {"external_calls", calls.external_calls},
                       {"implicit_constructor_calls", calls.implicit_constructor_calls},
                       {"unresolved_calls", calls.unresolved},
                       {"dynamic_imports", dynamic_imports}};
    if (options.calls) {
        // FR-030: what each function depends on, and what depends on it.
        Json dependencies = Json::array();
        const auto reference = [&](std::size_t node, const graph::CallEdge& edge) {
            return Json{{"file", calls.nodes[node].file},
                        {"function", calls.nodes[node].name},
                        {"line", calls.nodes[node].location.line},
                        {"calls", edge.calls},
                        {"confidence", analysis::to_string(edge.confidence)}};
        };
        std::vector<Json> callers(calls.nodes.size(), Json::array());
        std::vector<Json> callees(calls.nodes.size(), Json::array());
        for (const graph::CallEdge& edge : calls.edges) {
            callees[edge.caller].push_back(reference(edge.callee, edge));
            callers[edge.callee].push_back(reference(edge.caller, edge));
        }
        for (std::size_t i = 0; i < calls.nodes.size(); ++i) {
            if (callers[i].empty() && callees[i].empty()) continue;
            dependencies.push_back({{"id", i},
                                    {"file", calls.nodes[i].file},
                                    {"function", calls.nodes[i].name},
                                    {"line", calls.nodes[i].location.line},
                                    {"callers", callers[i]},
                                    {"callees", callees[i]}});
        }
        call_graph["dependencies"] = dependencies;
    }

    const parse::ConstructCounts constructs = report.constructs();
    const Json construct_counts = {
        {"variable_declarations", constructs.variable_declarations},
        {"function_declarations", constructs.function_declarations},
        {"function_expressions", constructs.function_expressions},
        {"arrow_functions", constructs.arrow_functions},
        {"methods", constructs.methods},
        {"class_declarations", constructs.class_declarations},
        {"class_expressions", constructs.class_expressions},
        {"conditional_statements", constructs.conditional_statements},
        {"conditional_expressions", constructs.conditional_expressions},
        {"loops", constructs.loops},
        {"return_statements", constructs.return_statements},
        {"function_calls", constructs.function_calls},
        {"expression_statements", constructs.expression_statements},
        {"assignments", constructs.assignments}};

    Json document = {
        {"project", report.project},
        {"tool_version", SCARS_VERSION},
        {"files_analyzed", report.files.size()},
        {"files_parsed", report.files_parsed_cleanly()},
        {"files_with_syntax_errors", report.files_with_syntax_errors()},
        {"files_failed", report.files_failed()},
        {"functions_identified", report.functions()},
        {"classes_identified", report.classes()},
        {"constructs", construct_counts},
        {"cfg_nodes", report.cfg_nodes()},
        {"cfg_edges", report.cfg_edges()},
        {"call_graph_nodes", calls.nodes.size()},
        {"call_graph_edges", calls.edges.size()},
        {"findings_count", findings.size()},
        {"findings", findings},
        {"rules_skipped_files", skipped},
        {"syntax_errors", errors},
        {"failures", failures},
        {"warnings", report.warnings},
        {"call_graph", call_graph},
        {"module_aliases",
         {{"tsconfig", report.module_aliases.found},
          {"path_patterns", report.module_aliases.path_patterns},
          {"base_url", report.module_aliases.base_url ? Json(*report.module_aliases.base_url)
                                                      : Json(nullptr)}}},
        {"timings_ms",
         {{"discovery", report.timings.discovery_ms},
          {"read", report.timings.read_ms},
          {"parse", report.timings.parse_ms},
          {"graph", report.timings.graph_ms},
          {"analysis", report.timings.analysis_ms},
          {"total", report.timings.total_ms}}}};
    if (options.metrics) document["metrics"] = metrics;
    if (report.cache.enabled) {
        document["cache"] = {{"hits", report.cache.hits},
                             {"misses", report.cache.misses},
                             {"damaged", report.cache.damaged},
                             {"stored", report.cache.stored}};
    }
    document["resources"] = {{"peak_memory_bytes", report.timings.peak_memory_bytes}};
    document["sorted_by"] = options.order == analysis::FindingOrder::Impact ? "impact"
                            : options.order == analysis::FindingOrder::File   ? "file"
                                                                              : "severity";
    if (options.filter.active()) {
        document["filters"] = {{"severity", analysis::to_string(options.filter.minimum_severity)},
                               {"categories", options.filter.categories},
                               {"files", options.filter.files},
                               {"findings_before_filtering", report.ranked_findings().size()}};
    }

    // Replace invalid UTF-8 (possible in file names on Linux) instead of throwing.
    return document.dump(2, ' ', false, Json::error_handler_t::replace);
}

}  // namespace scars::report
