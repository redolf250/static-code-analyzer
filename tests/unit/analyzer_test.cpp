#include <gtest/gtest.h>

#include <filesystem>
#include <nlohmann/json.hpp>

#include "scars/analysis/analyzer.hpp"
#include "scars/report/report.hpp"

namespace fs = std::filesystem;

namespace {

const fs::path fixtures = fs::path(SCARS_FIXTURE_DIR) / "sample-project";

TEST(Analyzer, ContinuesPastAFileWithSyntaxErrors) {
    const auto report = scars::analysis::analyze(fixtures);
    EXPECT_EQ(report.files.size(), 4u);
    EXPECT_EQ(report.files_parsed_cleanly(), 3u);
    EXPECT_EQ(report.files_with_syntax_errors(), 1u);
    EXPECT_EQ(report.files_failed(), 0u);
}

TEST(Analyzer, NamesTheProjectEvenWithATrailingSeparator) {
    EXPECT_EQ(scars::analysis::analyze(fixtures / "").project, "sample-project");
}

TEST(JsonReport, IsValidAndUsesForwardSlashes) {
    const auto report = scars::analysis::analyze(fixtures);
    const auto json = nlohmann::json::parse(scars::report::to_json(report));
    EXPECT_EQ(json.at("files_analyzed"), 4);
    ASSERT_FALSE(json.at("syntax_errors").empty());
    EXPECT_EQ(json.at("syntax_errors")[0].at("file"), "src/broken.js");
}

}  // namespace
