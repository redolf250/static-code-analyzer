#pragma once

#include <ostream>
#include <string>

#include "scars/analysis/analyzer.hpp"

namespace scars::report {

struct ReportOptions {
    analysis::FindingFilter filter;
    analysis::FindingOrder order = analysis::FindingOrder::Severity;
    bool metrics = false;  ///< Include the complexity of every function.
    bool calls = false;    ///< List the callers and callees of every function.
};

std::string to_json(const analysis::ProjectReport& report, const ReportOptions& options = {});

void write_terminal(std::ostream& out, const analysis::ProjectReport& report,
                    const ReportOptions& options = {});

}  // namespace scars::report
