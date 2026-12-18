#include <iomanip>

#include "scars/report/report.hpp"

namespace scars::report {

void write_terminal(std::ostream& out, const analysis::ProjectReport& report,
                    const ReportOptions& options) {
    out << "Project: " << report.project << "\n\n";

    for (const analysis::FileResult& file : report.files) {
        if (!file.failure.empty()) {
            out << file.path << ": " << file.failure << '\n';
        }
        for (const parse::SyntaxError& error : file.parsed.errors) {
            out << file.path << ':' << error.location.line << ':' << error.location.column
                << ": syntax error: " << error.message << '\n';
        }
    }
    for (const std::string& warning : report.warnings) {
        out << "warning: " << warning << '\n';
    }
    if (report.syntax_errors() > 0 || report.files_failed() > 0 || !report.warnings.empty()) {
        out << '\n';
    }

    const auto findings = report.ranked_findings(options.filter, options.order);
    for (const analysis::Finding& finding : findings) {
        out << finding.file << ':' << finding.location.line << ':' << finding.location.column
            << ": [" << analysis::to_string(finding.severity) << "] " << finding.rule << ": "
            << finding.description;
        if (finding.confidence == analysis::Confidence::Potential) out << " (potential)";
        if (options.order == analysis::FindingOrder::Impact) {
            out << " (estimated impact " << analysis::impact_level(finding.impact.score) << ", "
                << finding.impact.score << ')';
        }
        out << "\n    " << finding.suggestion << '\n';
    }
    if (!findings.empty()) out << '\n';

    if (options.metrics) {
        out << "Functions (complexity, callers, callees):\n";
        for (const analysis::FileResult& file : report.files) {
            for (const metrics::FunctionMetric& function : file.functions) {
                out << std::setw(5) << function.complexity << std::setw(5) << function.fan_in
                    << std::setw(5) << function.fan_out << "  " << file.path << ':'
                    << function.location.line << "  " << function.name << '\n';
            }
        }
        out << '\n';

        const parse::ConstructCounts c = report.constructs();
        out << "Constructs:\n"
            << "  variable declarations   " << c.variable_declarations << '\n'
            << "  function declarations   " << c.function_declarations << '\n'
            << "  function expressions    " << c.function_expressions << '\n'
            << "  arrow functions         " << c.arrow_functions << '\n'
            << "  methods                 " << c.methods << '\n'
            << "  class declarations      " << c.class_declarations << '\n'
            << "  class expressions       " << c.class_expressions << '\n'
            << "  conditional statements  " << c.conditional_statements << '\n'
            << "  conditional expressions " << c.conditional_expressions << '\n'
            << "  loops                   " << c.loops << '\n'
            << "  return statements       " << c.return_statements << '\n'
            << "  function calls          " << c.function_calls << '\n'
            << "  expression statements   " << c.expression_statements << '\n'
            << "  assignments             " << c.assignments << "\n\n";
    }

    if (options.calls) {
        const graph::CallGraph& graph = report.call_graph;
        std::vector<std::vector<const graph::CallEdge*>> callers(graph.nodes.size());
        std::vector<std::vector<const graph::CallEdge*>> callees(graph.nodes.size());
        for (const graph::CallEdge& edge : graph.edges) {
            callees[edge.caller].push_back(&edge);
            callers[edge.callee].push_back(&edge);
        }
        const auto name = [&](std::size_t node, const graph::CallEdge& edge) {
            std::string text = graph.nodes[node].file;
            if (graph.nodes[node].location.line > 0) {
                text += ':' + std::to_string(graph.nodes[node].location.line);
            }
            text += ' ' + graph.nodes[node].name;
            if (edge.calls > 1) text += " (" + std::to_string(edge.calls) + " calls)";
            if (edge.confidence == analysis::Confidence::Potential) text += " (potential)";
            return text;
        };
        out << "Function dependencies:\n";
        for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
            if (callers[i].empty() && callees[i].empty()) continue;
            out << graph.nodes[i].file << ':' << graph.nodes[i].location.line << ' '
                << graph.nodes[i].name << '\n';
            const char* label = "  called by: ";
            for (const graph::CallEdge* edge : callers[i]) {
                out << label << name(edge->caller, *edge) << '\n';
                label = "             ";
            }
            label = "  calls:     ";
            for (const graph::CallEdge* edge : callees[i]) {
                out << label << name(edge->callee, *edge) << '\n';
                label = "             ";
            }
        }
        out << '\n';
    }

    out << "Files analyzed:           " << report.files.size() << '\n'
        << "Files parsed cleanly:     " << report.files_parsed_cleanly() << '\n'
        << "Files with syntax errors: " << report.files_with_syntax_errors() << '\n'
        << "Files failed:             " << report.files_failed() << '\n'
        << "Syntax errors:            " << report.syntax_errors() << '\n'
        << "Functions:                " << report.functions() << '\n'
        << "Classes:                  " << report.classes() << '\n'
        << "Control flow graph:       " << report.cfg_nodes() << " nodes, "
        << report.cfg_edges() << " edges\n"
        << "Call graph:               " << report.call_graph.nodes.size() << " nodes, "
        << report.call_graph.edges.size() << " edges\n"
        << "Calls not linked:         " << report.call_graph.unresolved_calls()
        << " unresolved, " << report.call_graph.external_calls << " external"
        << (report.call_graph.implicit_constructor_calls > 0
                ? ", " + std::to_string(report.call_graph.implicit_constructor_calls) +
                      " to implicit constructors"
                : std::string())
        << '\n'
        << "Findings:                 " << findings.size();
    const std::size_t hidden = report.ranked_findings().size() - findings.size();
    if (hidden > 0) out << " (" << hidden << " hidden by filters)";
    if (report.cache.enabled) {
        out << "\nCache:                    " << report.cache.hits << " reused, "
            << report.cache.misses << " analyzed";
        if (report.cache.damaged > 0) out << " (" << report.cache.damaged << " damaged entries replaced)";
    }
    out << "\nRules skipped for:        " << report.files_without_rules() << " file(s)\n"
        << std::fixed << std::setprecision(1)
        << "Time (ms):                " << report.timings.total_ms << " (discovery "
        << report.timings.discovery_ms << ", read " << report.timings.read_ms << ", parse "
        << report.timings.parse_ms << ", graph " << report.timings.graph_ms << ", analysis " << report.timings.analysis_ms << ")\n";
    if (report.timings.peak_memory_bytes > 0) {
        out << "Peak memory (MiB):        "
            << static_cast<double>(report.timings.peak_memory_bytes) / (1024.0 * 1024.0) << '\n';
    }
}

}  // namespace scars::report
