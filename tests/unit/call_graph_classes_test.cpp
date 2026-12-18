#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "graph/module_aliases.hpp"
#include "scars/analysis/analyzer.hpp"
#include "scars/report/report.hpp"

namespace fs = std::filesystem;
using scars::analysis::Confidence;
using scars::analysis::ProjectReport;
using Names = std::vector<std::string>;

namespace {

/// "caller -> file:callee", marked with "?" when only potential, for the edges whose
/// caller is in `file`.
Names edges_from(const ProjectReport& report, const std::string& file) {
    const auto& graph = report.call_graph;
    Names result;
    for (const auto& edge : graph.edges) {
        const auto& caller = graph.nodes[edge.caller];
        const auto& callee = graph.nodes[edge.callee];
        if (caller.file != file) continue;
        result.push_back(caller.name + " -> " + callee.file + ":" + callee.name +
                         (edge.calls > 1 ? " x" + std::to_string(edge.calls) : "") +
                         (edge.confidence == Confidence::Potential ? "?" : ""));
    }
    std::sort(result.begin(), result.end());
    return result;
}

const ProjectReport& classes() {
    static const ProjectReport result =
        scars::analysis::analyze(fs::path(SCARS_FIXTURE_DIR) / "call-graph-classes");
    return result;
}

const ProjectReport& aliases() {
    static const ProjectReport result =
        scars::analysis::analyze(fs::path(SCARS_FIXTURE_DIR) / "path-aliases");
    return result;
}

TEST(Constructors, NewLinksToTheConstructor) {
    // `new Widget` and `new models.Widget` are two call sites of one edge.
    const Names found = edges_from(classes(), "app.js");
    EXPECT_NE(std::find(found.begin(), found.end(), "build -> models.js:constructor x2"),
              found.end());
    EXPECT_EQ(found.size(), 4U);  // Widget and Gadget constructors, create, run.
    EXPECT_NE(std::find(found.begin(), found.end(), "build -> models.js:create"), found.end());
}

TEST(Constructors, WorkInsideTheClassFile) {
    const Names found = edges_from(classes(), "models.js");
    EXPECT_NE(std::find(found.begin(), found.end(), "create -> models.js:constructor"),
              found.end());  // `new Widget` in a static method.
    EXPECT_NE(std::find(found.begin(), found.end(), "make -> models.js:create"),
              found.end());  // `Widget.create()` from another static method.
    EXPECT_NE(std::find(found.begin(), found.end(), "constructor -> models.js:init?"),
              found.end());  // `this.init()`, which a subclass could override.
}

TEST(Constructors, ACallToAClassWithoutOneIsNotUnresolved) {
    const auto& graph = classes().call_graph;
    EXPECT_EQ(graph.implicit_constructor_calls, 1U);  // new Plain()
    EXPECT_EQ(graph.unresolved_calls(), 2U);          // Widget.missing() and new Klass()
    EXPECT_EQ(graph.unresolved.at("method of an unknown object"), 1U);
    EXPECT_EQ(graph.unresolved.at("parameter or variable"), 1U);
    EXPECT_EQ(graph.external_calls, 2U);  // new Date() and new Unknown()
}

TEST(StaticMethods, AreFollowedAcrossFiles) {
    const Names found = edges_from(classes(), "app.js");
    EXPECT_NE(std::find(found.begin(), found.end(), "build -> models.js:create"), found.end());
}

TEST(StaticMethods, OfAReassignedClassAreOnlyPotential) {
    const Names found = edges_from(classes(), "app.js");
    EXPECT_NE(std::find(found.begin(), found.end(), "build -> models.js:run?"), found.end());
}

TEST(StaticMethods, ThisInsideOneMeansTheClass) {
    const fs::path dir = fs::temp_directory_path() / "scars-static-this";
    fs::create_directories(dir);
    {
        std::ofstream file(dir / "a.js");
        file << "class A {\n  static one() { return this.two(); }\n  static two() {}\n"
                "  two() {}\n}\nexport { A };\n";
    }
    const auto report = scars::analysis::analyze(dir);
    fs::remove_all(dir);
    // The static `two`, not the instance method of the same name.
    const auto& graph = report.call_graph;
    ASSERT_EQ(graph.edges.size(), 1U);
    EXPECT_EQ(graph.nodes[graph.edges[0].caller].name, "one");
    EXPECT_EQ(graph.nodes[graph.edges[0].callee].location.line, 3U);
}

TEST(PathAliases, LinkImportsThroughTsconfig) {
    EXPECT_EQ(edges_from(aliases(), "src/app.ts"),
              (Names{"run -> shared/format.ts:format",  // "@shared/*" -> "../shared/*"
                     "run -> shared/format.ts:pad",     // "@format", no wildcard
                     "run -> src/lib/math.ts:add",      // "@lib/*"
                     "run -> src/utils/index.ts:helper",  // "@/*", then the index file
                     "run -> src/utils/once.ts:once"}));  // Relative to baseUrl
}

TEST(PathAliases, TreatAnythingElseAsAPackage) {
    const auto& graph = aliases().call_graph;
    EXPECT_EQ(graph.unresolved_calls(), 0U);
    EXPECT_EQ(graph.external_calls, 3U);  // React.createElement, gone() and String()
}

TEST(PathAliases, AreReportedInTheJson) {
    const auto json = nlohmann::json::parse(scars::report::to_json(aliases()));
    EXPECT_TRUE(json["module_aliases"]["tsconfig"].get<bool>());
    EXPECT_EQ(json["module_aliases"]["path_patterns"], 4);
    EXPECT_EQ(json["module_aliases"]["base_url"], "src");
    EXPECT_TRUE(json["warnings"].empty());

    const auto plain = nlohmann::json::parse(scars::report::to_json(classes()));
    EXPECT_FALSE(plain["module_aliases"]["tsconfig"].get<bool>());
    EXPECT_TRUE(plain["module_aliases"]["base_url"].is_null());
}

TEST(PathAliases, AreIgnoredWithoutTsconfigAtTheRoot) {
    // The same sources, analyzed from a folder with no tsconfig.json.
    const auto report = scars::analysis::analyze(fs::path(SCARS_FIXTURE_DIR) / "path-aliases" / "src");
    EXPECT_TRUE(report.call_graph.edges.empty());
    EXPECT_FALSE(report.module_aliases.found);
}

TEST(PathAliases, AMalformedTsconfigWarnsAndChangesNothing) {
    const fs::path dir = fs::temp_directory_path() / "scars-bad-tsconfig";
    fs::create_directories(dir);
    {
        std::ofstream(dir / "tsconfig.json") << "{ \"compilerOptions\": { oops";
        std::ofstream(dir / "a.js") << "export function a() {}\n";
    }
    const auto report = scars::analysis::analyze(dir);
    fs::remove_all(dir);
    EXPECT_EQ(report.files_failed(), 0U);
    ASSERT_EQ(report.warnings.size(), 1U);
    EXPECT_NE(report.warnings[0].find("tsconfig.json"), std::string::npos);
    EXPECT_FALSE(report.module_aliases.found);
}

TEST(Jsonc, RemovesCommentsAndTrailingCommas) {
    const auto json = nlohmann::json::parse(scars::graph::strip_jsonc(
        "{ // line\n \"a\": [1, 2,], /* block */ \"b\": { \"c\": 3, }, }"));
    EXPECT_EQ(json["a"].size(), 2U);
    EXPECT_EQ(json["b"]["c"], 3);
}

TEST(Jsonc, LeavesStringsAlone) {
    const auto json = nlohmann::json::parse(scars::graph::strip_jsonc(
        R"({ "p": "@/*", "q": "a // b", "r": "x /* y */", "s": "quote \" // still", })"));
    EXPECT_EQ(json["p"], "@/*");
    EXPECT_EQ(json["q"], "a // b");
    EXPECT_EQ(json["r"], "x /* y */");
    EXPECT_EQ(json["s"], "quote \" // still");
}

TEST(AliasCandidates, PreferTheLongestMatchingPrefix) {
    scars::graph::ModuleAliases aliases;
    aliases.paths = {{"@/*", {"src/*"}}, {"@/ui/*", {"components/*"}}, {"exact", {"lib/exact"}}};
    using Candidates = std::vector<std::string>;
    EXPECT_EQ(scars::graph::alias_candidates(aliases, "@/ui/button"), (Candidates{"components/button"}));
    EXPECT_EQ(scars::graph::alias_candidates(aliases, "@/util"), (Candidates{"src/util"}));
    EXPECT_EQ(scars::graph::alias_candidates(aliases, "exact"), (Candidates{"lib/exact"}));
    EXPECT_TRUE(scars::graph::alias_candidates(aliases, "react").empty());
}

TEST(AliasCandidates, TryEveryTargetThenBaseUrl) {
    scars::graph::ModuleAliases aliases;
    aliases.base_url = "src";
    aliases.paths = {{"*", {"generated/*", "types/*"}}};
    using Candidates = std::vector<std::string>;
    EXPECT_EQ(scars::graph::alias_candidates(aliases, "x"),
              (Candidates{"src/generated/x", "src/types/x", "src/x"}));
}

TEST(AliasCandidates, DropPathsThatLeaveTheRoot) {
    scars::graph::ModuleAliases aliases;
    aliases.paths = {{"@out/*", {"../outside/*"}}};
    EXPECT_TRUE(scars::graph::alias_candidates(aliases, "@out/x").empty());
}

TEST(Dependencies, ListCallersAndCalleesInTheJson) {
    scars::report::ReportOptions options;
    EXPECT_FALSE(nlohmann::json::parse(scars::report::to_json(aliases(), options))["call_graph"]
                     .contains("dependencies"));

    options.calls = true;
    const auto json = nlohmann::json::parse(scars::report::to_json(aliases(), options));
    const auto& dependencies = json["call_graph"]["dependencies"];
    ASSERT_EQ(dependencies.size(), 6U);  // Every function with a caller or a callee.
    for (const auto& entry : dependencies) {
        if (entry["function"] != "run") continue;
        EXPECT_EQ(entry["callers"].size(), 0U);
        EXPECT_EQ(entry["callees"].size(), 5U);
        EXPECT_EQ(entry["callees"][0]["confidence"], "confirmed");
    }
}

}  // namespace
