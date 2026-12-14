#pragma once

#include <ostream>
#include <string>

#include "scars/analysis/analyzer.hpp"

namespace scars::report {

struct ReportOptions {
    analysis::Severity minimum_severity = analysis::Severity::Informational;
    bool metrics = false;  ///< Include the complexity of every function.
};

std::string to_json(const analysis::ProjectReport& report, const ReportOptions& options = {});

void write_terminal(std::ostream& out, const analysis::ProjectReport& report,
                    const ReportOptions& options = {});

}  // namespace scars::report
