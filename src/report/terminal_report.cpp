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
        << " unresolved, " << report.call_graph.external_calls << " external\n"
        << "Findings:                 " << findings.size();
    const std::size_t hidden = report.ranked_findings().size() - findings.size();
    if (hidden > 0) out << " (" << hidden << " hidden by filters)";
    out << "\nRules skipped for:        " << report.files_without_rules() << " file(s)\n"
        << std::fixed << std::setprecision(1)
        << "Time (ms):                " << report.timings.total_ms << " (discovery "
        << report.timings.discovery_ms << ", read " << report.timings.read_ms << ", parse "
        << report.timings.parse_ms << ", graph " << report.timings.graph_ms << ", analysis " << report.timings.analysis_ms << ")\n";
}

}  // namespace scars::report
