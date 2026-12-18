#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "scars/analysis/analyzer.hpp"
#include "scars/report/report.hpp"

using scars::analysis::Finding;
using scars::analysis::FindingFilter;
using scars::analysis::Severity;

namespace {

Finding finding(std::string rule, std::string file, Severity severity) {
    Finding f;
    f.rule = std::move(rule);
    f.file = std::move(file);
    f.severity = severity;
    return f;
}

const scars::analysis::ProjectReport& fixture() {
    static const auto report =
        scars::analysis::analyze(std::filesystem::path(SCARS_FIXTURE_DIR) / "filters");
    return report;
}

/// "rule" of each finding that passes the filter, sorted.
std::vector<std::string> rules(const FindingFilter& filter) {
    std::vector<std::string> names;
    for (const Finding& f : fixture().ranked_findings(filter)) names.push_back(f.rule);
    std::sort(names.begin(), names.end());
    return names;
}

using Names = std::vector<std::string>;

TEST(Categories, EveryRuleHasOne) {
    EXPECT_EQ(scars::analysis::category_of("UNUSED_IMPORT"), "dead-code");
    EXPECT_EQ(scars::analysis::category_of("HIGH_COMPLEXITY"), "complexity");
    EXPECT_EQ(scars::analysis::category_of("REDUNDANT_COMPUTATION"), "performance");
    EXPECT_EQ(scars::analysis::category_of("UNINITIALIZED_VARIABLE"), "correctness");
    EXPECT_EQ(scars::analysis::category_of("RECURSIVE_FUNCTION"), "structure");
    EXPECT_EQ(scars::analysis::category_of("NO_SUCH_RULE"), "");
    EXPECT_TRUE(scars::analysis::is_known_category_or_rule("dead-code"));
    EXPECT_TRUE(scars::analysis::is_known_category_or_rule("UNREACHABLE_CODE"));
    EXPECT_FALSE(scars::analysis::is_known_category_or_rule("dead_code"));
}

TEST(Filter, AnEmptyFilterKeepsEverything) {
    const FindingFilter filter;
    EXPECT_FALSE(filter.active());
    EXPECT_TRUE(filter.matches(finding("UNUSED_IMPORT", "a.js", Severity::Low)));
}

TEST(Filter, ValuesOfOneOptionAreAlternatives) {
    FindingFilter filter;
    filter.categories = {"complexity", "UNUSED_IMPORT"};
    EXPECT_TRUE(filter.matches(finding("HIGH_COMPLEXITY", "a.js", Severity::High)));
    EXPECT_TRUE(filter.matches(finding("UNUSED_IMPORT", "a.js", Severity::Low)));
    EXPECT_FALSE(filter.matches(finding("UNUSED_VARIABLE", "a.js", Severity::Medium)));
}

TEST(Filter, DifferentOptionsMustAllHold) {
    FindingFilter filter;
    filter.categories = {"dead-code"};
    filter.minimum_severity = Severity::Medium;
    EXPECT_FALSE(filter.matches(finding("UNUSED_IMPORT", "a.js", Severity::Low)));
    EXPECT_TRUE(filter.matches(finding("UNUSED_VARIABLE", "a.js", Severity::Medium)));
    EXPECT_FALSE(filter.matches(finding("HIGH_COMPLEXITY", "a.js", Severity::High)));
}

TEST(Filter, FilesMatchWholePathComponents) {
    FindingFilter filter;
    filter.files = {"src/lib"};
    EXPECT_TRUE(filter.matches(finding("X", "src/lib/b.js", Severity::Low)));
    EXPECT_FALSE(filter.matches(finding("X", "src/library.js", Severity::Low)));
    EXPECT_FALSE(filter.matches(finding("X", "src/a.js", Severity::Low)));

    filter.files = {".\\src\\a.js", "other/"};  // Windows spelling, trailing slash
    EXPECT_TRUE(filter.matches(finding("X", "src/a.js", Severity::Low)));
    EXPECT_TRUE(filter.matches(finding("X", "other/c.js", Severity::Low)));
    EXPECT_FALSE(filter.matches(finding("X", "src/lib/b.js", Severity::Low)));
}

TEST(Filter, SelectsFromARealReport) {
    EXPECT_EQ(rules({}).size(), 4U);

    FindingFilter dead;
    dead.categories = {"dead-code"};
    EXPECT_EQ(rules(dead).size(), 4U);

    FindingFilter one;
    one.categories = {"UNUSED_IMPORT"};
    EXPECT_EQ(rules(one), (Names{"UNUSED_IMPORT"}));

    FindingFilter folder;
    folder.files = {"src"};
    EXPECT_EQ(rules(folder), (Names{"UNREACHABLE_CODE", "UNUSED_IMPORT", "UNUSED_VARIABLE"}));

    FindingFilter both;
    both.files = {"src"};
    both.minimum_severity = Severity::Medium;
    EXPECT_EQ(rules(both), (Names{"UNREACHABLE_CODE", "UNUSED_VARIABLE"}));

    FindingFilter nothing;
    nothing.categories = {"performance"};
    EXPECT_TRUE(rules(nothing).empty());
}

TEST(Filter, DoesNotChangeTheOrderOfWhatRemains) {
    const auto all = fixture().ranked_findings();
    FindingFilter filter;
    filter.files = {"src"};
    const auto some = fixture().ranked_findings(filter);
    std::vector<std::string> expected;
    for (const Finding& f : all) {
        if (f.file.starts_with("src/")) expected.push_back(f.rule);
    }
    std::vector<std::string> actual;
    for (const Finding& f : some) actual.push_back(f.rule);
    EXPECT_EQ(actual, expected);
}

TEST(JsonReport, RecordsCategoriesAndActiveFilters) {
    scars::report::ReportOptions options;
    auto plain = nlohmann::json::parse(scars::report::to_json(fixture(), options));
    EXPECT_EQ(plain["findings"][0]["category"], "dead-code");
    EXPECT_FALSE(plain.contains("filters"));

    options.filter.categories = {"UNUSED_IMPORT"};
    options.filter.files = {"src"};
    const auto filtered = nlohmann::json::parse(scars::report::to_json(fixture(), options));
    EXPECT_EQ(filtered["findings_count"], 1);
    EXPECT_EQ(filtered["filters"]["categories"][0], "UNUSED_IMPORT");
    EXPECT_EQ(filtered["filters"]["files"][0], "src");
    EXPECT_EQ(filtered["filters"]["severity"], "informational");
    EXPECT_EQ(filtered["filters"]["findings_before_filtering"], 4);
}

}  // namespace
