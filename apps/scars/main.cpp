#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// shellapi.h must follow windows.h.
#include <shellapi.h>
#endif

#include "scars/analysis/analyzer.hpp"
#include "scars/report/report.hpp"

namespace fs = std::filesystem;

namespace {

constexpr const char* usage =
    "Usage: scars analyze <path> [options]\n"
    "\n"
    "  <path>                    a JavaScript/TypeScript file or project directory\n"
    "\n"
    "Options:\n"
    "  --format <terminal|json>  report format (default: terminal)\n"
    "  --output <file>           write the report to a file\n"
    "  --exclude <name>          also skip this name or relative path (repeatable)\n"
    "  --severity <level>        show findings at this level or above: informational,\n"
    "                            low, medium, high, critical\n"
    "  --category <name>         show only this category (dead-code, complexity,\n"
    "                            performance, correctness, structure) or rule, such as\n"
    "                            UNUSED_IMPORT (repeatable)\n"
    "  --file <path>             show only findings in this file or directory, relative\n"
    "                            to <path> above (repeatable)\n"
    "\n"
    "  --exclude drops files before the call graph is built, so calls into them are\n"
    "  not linked. --severity, --category and --file only choose which findings are\n"
    "  shown. Findings that pass every option are shown; a finding must match one of\n"
    "  the values given for --category and one for --file.\n"
    "\n"
    "  --sort <order>            list findings by severity (default), impact (estimated\n"
    "                            from the rule, loops around it and callers of its\n"
    "                            function) or file\n"
    "  --cache <folder>          reuse results for unchanged files between runs; the\n"
    "                            folder must be outside <path>\n"
    "  --calls                   list the callers and callees of every function\n"
    "  --metrics                 include each function's complexity, callers and callees\n"
    "  --help                    show this help\n";

struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Arguments {
    fs::path target;
    std::optional<fs::path> output;
    bool json = false;
    scars::analysis::Options options;
    scars::report::ReportOptions report;
};

/// Arguments arrive as paths so that non-ASCII names survive on Windows.
Arguments parse_arguments(const std::vector<fs::path>& args) {
    if (args.empty() || args[0] != "analyze") throw UsageError("expected the 'analyze' command");

    Arguments result;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const fs::path& arg = args[i];
        const auto value = [&]() -> const fs::path& {
            if (i + 1 >= args.size()) throw UsageError(arg.string() + " needs a value");
            return args[++i];
        };

        if (arg == "--format") {
            const fs::path& format = value();
            if (format != "json" && format != "terminal") {
                throw UsageError("--format must be 'terminal' or 'json'");
            }
            result.json = format == "json";
        } else if (arg == "--output") {
            result.output = value();
        } else if (arg == "--exclude") {
            const std::u8string name = value().generic_u8string();
            result.options.exclusions.emplace_back(name.begin(), name.end());
        } else if (arg == "--severity") {
            const auto level = scars::analysis::parse_severity(value().string());
            if (!level) throw UsageError("unknown severity level");
            result.report.filter.minimum_severity = *level;
        } else if (arg == "--category") {
            const std::string name = value().string();
            if (!scars::analysis::is_known_category_or_rule(name)) {
                throw UsageError("unknown category or rule: " + name);
            }
            result.report.filter.categories.push_back(name);
        } else if (arg == "--file") {
            const std::u8string name = value().generic_u8string();
            result.report.filter.files.emplace_back(name.begin(), name.end());
        } else if (arg == "--sort") {
            const std::string order = value().string();
            if (order == "severity") {
                result.report.order = scars::analysis::FindingOrder::Severity;
            } else if (order == "impact") {
                result.report.order = scars::analysis::FindingOrder::Impact;
            } else if (order == "file") {
                result.report.order = scars::analysis::FindingOrder::File;
            } else {
                throw UsageError("--sort must be 'severity', 'impact' or 'file'");
            }
        } else if (arg == "--cache") {
            result.options.cache_directory = value();
        } else if (arg == "--calls") {
            result.report.calls = true;
        } else if (arg == "--metrics") {
            result.report.metrics = true;
        } else if (arg.native().starts_with('-')) {
            throw UsageError("unknown option: " + arg.string());
        } else if (result.target.empty()) {
            result.target = arg;
        } else {
            throw UsageError("only one path can be analyzed");
        }
    }
    if (result.target.empty()) throw UsageError("no path given");
    return result;
}

int run(const std::vector<fs::path>& args) {
    for (const fs::path& arg : args) {
        if (arg == "--help" || arg == "-h") {
            std::cout << usage;
            return 0;
        }
    }

    const Arguments arguments = parse_arguments(args);
    const auto report = scars::analysis::analyze(arguments.target, arguments.options);

    std::ofstream file;
    if (arguments.output) {
        file.open(*arguments.output, std::ios::binary);
        if (!file) throw std::runtime_error("cannot write the output file");
    }
    std::ostream& out = arguments.output ? file : std::cout;

    if (arguments.json) {
        out << scars::report::to_json(report, arguments.report) << '\n';
    } else {
        scars::report::write_terminal(out, report, arguments.report);
    }
    out.flush();
    if (!out) throw std::runtime_error("failed while writing the report");
    return 0;
}

std::vector<fs::path> command_line([[maybe_unused]] int argc, [[maybe_unused]] char** argv) {
    std::vector<fs::path> args;
#ifdef _WIN32
    int count = 0;
    wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wide == nullptr) throw std::runtime_error("cannot read the command line");
    for (int i = 1; i < count; ++i) args.emplace_back(wide[i]);
    LocalFree(wide);
#else
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
#endif
    return args;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        return run(command_line(argc, argv));
    } catch (const UsageError& error) {
        std::cerr << "error: " << error.what() << "\n\n" << usage;
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
