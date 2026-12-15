#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "scars/analysis/analyzer.hpp"

namespace fs = std::filesystem;
using scars::analysis::Confidence;
using scars::analysis::ProjectReport;

namespace {

const fs::path fixtures = fs::path(SCARS_FIXTURE_DIR) / "call-graph";

const ProjectReport& report() {
    static const ProjectReport result = scars::analysis::analyze(fixtures);
    return result;
}

/// "file:caller -> file:callee", marked with "?" when only potential.
std::vector<std::string> edges_from(const std::string& file) {
    const auto& graph = report().call_graph;
    std::vector<std::string> result;
    for (const auto& edge : graph.edges) {
        const auto& caller = graph.nodes[edge.caller];
        const auto& callee = graph.nodes[edge.callee];
        if (caller.file != file) continue;
        result.push_back(caller.name + " -> " + callee.file + ":" + callee.name +
                         (edge.confidence == Confidence::Potential ? "?" : ""));
    }
    std::sort(result.begin(), result.end());
    return result;
}

using Names = std::vector<std::string>;

TEST(CallGraph, FollowsImportsAndReExports) {
    EXPECT_EQ(edges_from("main.ts"),
              (Names{"main -> even.ts:isEven", "main -> lib/index.ts:run",
                     "main -> lib/math.ts:helper",   // Through `export { helper } from`.
                     "main -> lib/math.ts:square",   // Renamed, and through "./math.js".
                     "shadowed -> main.ts:helper"}));  // The local one, not the import.
}

TEST(CallGraph, DoesNotGuessAtDynamicCalls) {
    const auto& graph = report().call_graph;
    // cb(), obj[key](), obj.method() and loop(), which only re-exports itself.
    EXPECT_EQ(graph.unresolved.at("parameter or variable"), 1u);
    EXPECT_EQ(graph.unresolved.at("computed member"), 1u);
    EXPECT_EQ(graph.unresolved.at("method of an unknown object"), 1u);
    EXPECT_EQ(graph.unresolved.at("export not found"), 1u);
    EXPECT_EQ(graph.external_calls, 2u);  // readFile and console.log.
    ASSERT_EQ(graph.dynamic_imports.size(), 1u);
    EXPECT_EQ(graph.dynamic_imports[0].file, "main.ts");
}

TEST(CallGraph, MarksMethodCallsOnThisAsPotential) {
    EXPECT_EQ(edges_from("shapes.js"),
              (Names{"area -> shapes.js:size?", "later -> shapes.js:area?"}));
}

TEST(CallGraph, UnderstandsCommonJs) {
    EXPECT_EQ(edges_from("common/app.js"),
              (Names{"<module> -> common/impl.js:start", "<module> -> common/impl.js:stop",
                     "<module> -> common/single.js:module.exports"}));
}

TEST(CallGraph, ReportsDirectAndMutualRecursion) {
    std::vector<std::string> found;
    for (const auto& finding : report().ranked_findings()) {
        if (finding.rule != "RECURSIVE_FUNCTION") continue;
        found.push_back(finding.file + ": " + finding.description);
    }
    EXPECT_EQ(found, (Names{"even.ts: Functions 'isEven' and 'isOdd' call each other recursively.",
                            "lib/math.ts: Function 'factorial' calls itself."}));
}

TEST(CallGraph, CountsCallersAndCallees) {
    for (const auto& file : report().files) {
        if (file.path != "lib/math.ts") continue;
        for (const auto& function : file.functions) {
            if (function.name != "helper") continue;
            EXPECT_EQ(function.fan_in, 1u);
            EXPECT_EQ(function.fan_out, 1u);
            return;
        }
    }
    FAIL() << "helper not found";
}

}  // namespace
