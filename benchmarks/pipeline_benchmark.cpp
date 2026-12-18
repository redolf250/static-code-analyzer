// Benchmarks of each stage of the analysis on generated code, at several sizes.
// Build with -DSCARS_BUILD_BENCHMARKS=ON in a Release configuration.

#include <benchmark/benchmark.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "analysis/rules/rule.hpp"
#include "graph/call_summary.hpp"
#include "graph/control_flow_graph.hpp"
#include "metrics/complexity.hpp"
#include "parse/syntax_tree.hpp"
#include "scars/analysis/analyzer.hpp"
#include "scars/ingest/file_discovery.hpp"
#include "scars/parse/parser.hpp"
#include "semantic/semantic_model.hpp"
#include "synthetic.hpp"

namespace fs = std::filesystem;
using scars::ingest::Language;

namespace {

std::size_t count_of(const benchmark::State& state, int index = 0) {
    return static_cast<std::size_t>(state.range(index));
}

/// One module parsed once, so the benchmarks of later stages leave parsing out.
struct Parsed {
    explicit Parsed(std::size_t functions) {
        scars::parse::Parser parser;
        result = parser.parse(scars::bench::synthetic_module(functions), Language::JavaScript);
    }
    const scars::parse::SyntaxTree& tree() const { return *result.tree; }
    scars::parse::ParseResult result;
};

void sizes(benchmark::Benchmark* b) {
    for (const int n : {100, 1000, 10000}) b->Arg(n);
    b->Complexity(benchmark::oN)->Unit(benchmark::kMillisecond);
}

void BM_Parse(benchmark::State& state) {
    const std::string source = scars::bench::synthetic_module(count_of(state));
    scars::parse::Parser parser;
    for (auto _ : state) {
        auto result = parser.parse(source, Language::JavaScript);
        benchmark::DoNotOptimize(result);
    }
    state.SetComplexityN(state.range(0));
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations() * source.size()));
}
BENCHMARK(BM_Parse)->Apply(sizes);

void BM_ControlFlow(benchmark::State& state) {
    const Parsed parsed(count_of(state));
    for (auto _ : state) {
        auto graphs = scars::graph::build_control_flow(parsed.tree());
        benchmark::DoNotOptimize(graphs);
    }
    state.SetComplexityN(state.range(0));
}
BENCHMARK(BM_ControlFlow)->Apply(sizes);

void BM_SemanticModel(benchmark::State& state) {
    const Parsed parsed(count_of(state));
    for (auto _ : state) {
        auto model = scars::semantic::build(parsed.tree());
        benchmark::DoNotOptimize(model);
    }
    state.SetComplexityN(state.range(0));
}
BENCHMARK(BM_SemanticModel)->Apply(sizes);

void BM_Metrics(benchmark::State& state) {
    const Parsed parsed(count_of(state));
    for (auto _ : state) {
        auto functions = scars::metrics::measure(parsed.tree());
        benchmark::DoNotOptimize(functions);
    }
    state.SetComplexityN(state.range(0));
}
BENCHMARK(BM_Metrics)->Apply(sizes);

/// All rules together, with the model and graphs they read already built.
void BM_Rules(benchmark::State& state) {
    const Parsed parsed(count_of(state));
    const auto graphs = scars::graph::build_control_flow(parsed.tree());
    const auto model = scars::semantic::build(parsed.tree());
    const auto functions = scars::metrics::measure(parsed.tree());
    const auto rules = scars::analysis::default_rules();
    const std::string path = "m.js";
    const scars::analysis::FileContext context{path, model, functions, parsed.tree(), graphs};
    for (auto _ : state) {
        std::vector<scars::analysis::Finding> findings;
        for (const auto& rule : rules) rule->run(context, findings);
        benchmark::DoNotOptimize(findings);
    }
    state.SetComplexityN(state.range(0));
}
BENCHMARK(BM_Rules)->Apply(sizes);

/// One rule at a time, to show which of them a slowdown comes from.
void BM_EachRule(benchmark::State& state, std::unique_ptr<scars::analysis::Rule> (*make)()) {
    const Parsed parsed(count_of(state));
    const auto graphs = scars::graph::build_control_flow(parsed.tree());
    const auto model = scars::semantic::build(parsed.tree());
    const auto functions = scars::metrics::measure(parsed.tree());
    const auto rule = make();
    const std::string path = "m.js";
    const scars::analysis::FileContext context{path, model, functions, parsed.tree(), graphs};
    for (auto _ : state) {
        std::vector<scars::analysis::Finding> findings;
        rule->run(context, findings);
        benchmark::DoNotOptimize(findings);
    }
    state.SetComplexityN(state.range(0));
}

void register_rule_benchmarks() {
    const struct {
        const char* name;
        std::unique_ptr<scars::analysis::Rule> (*make)();
    } rules[] = {
        {"UnusedDeclaration", scars::analysis::make_unused_declaration_rule},
        {"Complexity", scars::analysis::make_complexity_rule},
        {"UnreachableCode", scars::analysis::make_unreachable_code_rule},
        {"DeadAssignment", scars::analysis::make_dead_assignment_rule},
        {"RedundantComputation", scars::analysis::make_redundant_computation_rule},
        {"UninitializedVariable", scars::analysis::make_uninitialized_variable_rule},
    };
    for (const auto& rule : rules) {
        benchmark::RegisterBenchmark(std::string("BM_Rule/") + rule.name, BM_EachRule, rule.make)
            ->Apply(sizes);
    }
}

void BM_CallSummary(benchmark::State& state) {
    const Parsed parsed(count_of(state));
    const auto model = scars::semantic::build(parsed.tree());
    const auto functions = scars::metrics::measure(parsed.tree());
    for (auto _ : state) {
        auto summary = scars::graph::summarize("m.js", parsed.tree(), model, functions);
        benchmark::DoNotOptimize(summary);
    }
    state.SetComplexityN(state.range(0));
}
BENCHMARK(BM_CallSummary)->Apply(sizes);

/// Linking the calls of many files, which is the only stage that sees them all.
void BM_LinkCalls(benchmark::State& state) {
    const std::size_t files = count_of(state);
    scars::parse::Parser parser;
    std::vector<scars::graph::FileSummary> summaries;
    std::vector<std::string> paths;
    for (std::size_t m = 0; m < files; ++m) {
        paths.push_back("m" + std::to_string(m) + ".js");
        const auto parsed = parser.parse(
            scars::bench::synthetic_module(20, m == 0 ? "" : "m" + std::to_string(m - 1)),
            Language::JavaScript);
        const auto model = scars::semantic::build(*parsed.tree);
        const auto functions = scars::metrics::measure(*parsed.tree);
        summaries.push_back(scars::graph::summarize(paths.back(), *parsed.tree, model, functions));
    }
    std::vector<scars::graph::ProjectFile> project;
    for (std::size_t m = 0; m < files; ++m) project.push_back({paths[m], &summaries[m]});
    for (auto _ : state) {
        auto linked = scars::graph::link_calls(project, {});
        benchmark::DoNotOptimize(linked);
    }
    state.SetComplexityN(state.range(0));
}
BENCHMARK(BM_LinkCalls)->Arg(10)->Arg(100)->Arg(1000)->Complexity(benchmark::oN)->Unit(benchmark::kMillisecond);

/// The whole analysis of a folder of 10 modules, from reading the files to the report.
class Folder {
public:
    explicit Folder(std::size_t functions)
        : path_(fs::temp_directory_path() / ("scars-bench-" + std::to_string(functions))) {
        fs::remove_all(path_);
        scars::bench::write_synthetic_project(path_, 10, functions);
    }
    ~Folder() {
        std::error_code error;
        fs::remove_all(path_, error);
    }
    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

void BM_Pipeline(benchmark::State& state) {
    const Folder folder(count_of(state));
    for (auto _ : state) {
        auto report = scars::analysis::analyze(folder.path());
        benchmark::DoNotOptimize(report);
    }
    state.SetComplexityN(state.range(0) * 10);  // Functions in the folder.
}
BENCHMARK(BM_Pipeline)->Arg(10)->Arg(100)->Arg(1000)->Complexity(benchmark::oN)->Unit(benchmark::kMillisecond);

/// The same, with every file already in the cache.
void BM_PipelineWithWarmCache(benchmark::State& state) {
    const Folder folder(count_of(state));
    const fs::path cache = folder.path().parent_path() / ("scars-bench-cache-" + std::to_string(state.range(0)));
    fs::remove_all(cache);
    scars::analysis::Options options;
    options.cache_directory = cache;
    scars::analysis::analyze(folder.path(), options);  // Fill it.
    for (auto _ : state) {
        auto report = scars::analysis::analyze(folder.path(), options);
        benchmark::DoNotOptimize(report);
    }
    std::error_code error;
    fs::remove_all(cache, error);
    state.SetComplexityN(state.range(0) * 10);
}
BENCHMARK(BM_PipelineWithWarmCache)->Arg(10)->Arg(100)->Arg(1000)->Complexity(benchmark::oN)->Unit(benchmark::kMillisecond);

}  // namespace

int main(int argc, char** argv) {
    register_rule_benchmarks();
    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}
