#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "scars/analysis/analyzer.hpp"
#include "scars/report/report.hpp"

using scars::analysis::Finding;
using scars::analysis::FindingFilter;
using scars::analysis::FindingOrder;

namespace {

const scars::analysis::ProjectReport& fixture() {
    static const auto report =
        scars::analysis::analyze(std::filesystem::path(SCARS_FIXTURE_DIR) / "impact");
    return report;
}

/// The finding at a line of a file of the fixture.
const Finding& at(const std::string& file, std::uint32_t line) {
    static std::vector<Finding> all;
    all = fixture().ranked_findings(FindingFilter{});
    for (const Finding& finding : all) {
        if (finding.file == file && finding.location.line == line) return finding;
    }
    ADD_FAILURE() << file << ':' << line << " has no finding";
    return all.front();
}

std::vector<std::string> positions(FindingOrder order) {
    std::vector<std::string> result;
    for (const Finding& f : fixture().ranked_findings(FindingFilter{}, order)) {
        result.push_back(f.file + ":" + std::to_string(f.location.line));
    }
    return result;
}

using Texts = std::vector<std::string>;

TEST(Impact, GrowsWithEachSurroundingLoop) {
    // The function has two callers, so the factor is 1 + log2(3).
    EXPECT_EQ(at("hot.js", 9).impact.loop_depth, 0U);
    EXPECT_EQ(at("hot.js", 6).impact.loop_depth, 1U);
    EXPECT_EQ(at("hot.js", 4).impact.loop_depth, 2U);
    EXPECT_NEAR(at("hot.js", 9).impact.score, 2.6, 0.01);
    EXPECT_NEAR(at("hot.js", 6).impact.score, 5.2, 0.01);
    EXPECT_NEAR(at("hot.js", 4).impact.score, 7.8, 0.01);
}

TEST(Impact, GrowsWithTheCallersOfTheFunction) {
    EXPECT_EQ(at("hot.js", 4).impact.callers, 2U);
    EXPECT_EQ(at("late.js", 3).impact.callers, 0U);
    // A riskier kind of problem outweighs a few callers.
    EXPECT_NEAR(at("late.js", 3).impact.score, 5.0, 0.01);
}

TEST(Impact, IgnoresLoopsAroundTheFunction) {
    // The function that holds `z` is created inside a loop, but only runs when called.
    EXPECT_EQ(at("nested.js", 4).impact.loop_depth, 0U);
    EXPECT_NEAR(at("nested.js", 4).impact.score, 1.0, 0.01);
}

TEST(Impact, MapsScoresToLevels) {
    EXPECT_EQ(scars::analysis::impact_level(1.0), "low");
    EXPECT_EQ(scars::analysis::impact_level(2.0), "medium");
    EXPECT_EQ(scars::analysis::impact_level(7.9), "medium");
    EXPECT_EQ(scars::analysis::impact_level(8.0), "high");
}

TEST(Ordering, SeverityIsTheDefault) {
    // Confirmed findings come before potential ones of the same severity, as late.js:3 is.
    const Texts expected = {"hot.js:4", "hot.js:6", "hot.js:9", "nested.js:4", "late.js:3"};
    EXPECT_EQ(positions(FindingOrder::Severity), expected);
    EXPECT_EQ(fixture().ranked_findings().size(), expected.size());
    EXPECT_EQ(fixture().ranked_findings().front().file, "hot.js");
}

TEST(Ordering, ImpactPutsTheLikeliestToMatterFirst) {
    const Texts expected = {"hot.js:4", "hot.js:6", "late.js:3", "hot.js:9", "nested.js:4"};
    EXPECT_EQ(positions(FindingOrder::Impact), expected);
}

TEST(Ordering, FileIsSourceOrder) {
    const Texts expected = {"hot.js:4", "hot.js:6", "hot.js:9", "late.js:3", "nested.js:4"};
    EXPECT_EQ(positions(FindingOrder::File), expected);
}

TEST(Impact, IsReportedInTheJson) {
    scars::report::ReportOptions options;
    const auto plain = nlohmann::json::parse(scars::report::to_json(fixture(), options));
    EXPECT_EQ(plain["sorted_by"], "severity");
    const auto& first = plain["findings"][0]["estimated_impact"];
    EXPECT_EQ(first["level"], "medium");
    EXPECT_EQ(first["loop_depth"], 2);
    EXPECT_EQ(first["callers"], 2);
    EXPECT_NEAR(first["score"].get<double>(), 7.8, 0.01);

    options.order = FindingOrder::Impact;
    const auto sorted = nlohmann::json::parse(scars::report::to_json(fixture(), options));
    EXPECT_EQ(sorted["sorted_by"], "impact");
    EXPECT_EQ(sorted["findings"][2]["file"], "late.js");
}

}  // namespace
