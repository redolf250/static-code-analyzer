#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "analysis/file_cache.hpp"
#include "scars/analysis/analyzer.hpp"
#include "scars/report/report.hpp"

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

/// A folder under the system temp folder that is removed when the test ends.
class TempDirectory {
public:
    explicit TempDirectory(const std::string& name)
        : path_(fs::temp_directory_path() / ("scars-cache-test-" + name)) {
        fs::remove_all(path_);
        fs::create_directories(path_);
    }
    ~TempDirectory() {
        std::error_code error;
        fs::remove_all(path_, error);
    }
    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

scars::analysis::ProjectReport analyze(const fs::path& project,
                                       const std::optional<fs::path>& cache = std::nullopt) {
    scars::analysis::Options options;
    options.cache_directory = cache;
    return scars::analysis::analyze(project, options);
}

/// The report as JSON, without what legitimately differs between runs.
json comparable(const scars::analysis::ProjectReport& report) {
    scars::report::ReportOptions options;
    options.metrics = true;
    options.calls = true;
    json document = json::parse(scars::report::to_json(report, options));
    document.erase("timings_ms");
    document.erase("resources");
    document.erase("cache");
    return document;
}

const fs::path sample = fs::path(SCARS_FIXTURE_DIR) / "sample-project";
const fs::path classes = fs::path(SCARS_FIXTURE_DIR) / "call-graph-classes";

TEST(ContentHash, IsFnv1a64) {
    EXPECT_EQ(scars::analysis::content_hash(""), 14695981039346656037ULL);
    EXPECT_EQ(scars::analysis::content_hash("a"), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(scars::analysis::content_hash("foobar"), 0x85944171f73967e8ULL);
}

TEST(Cache, WarmRunGivesTheSameReportAsColdAndAsNone) {
    for (const fs::path& project : {sample, classes, fs::path(SCARS_FIXTURE_DIR) / "call-graph",
                                    fs::path(SCARS_FIXTURE_DIR) / "impact"}) {
        TempDirectory cache("identical");
        const auto none = analyze(project);
        const auto cold = analyze(project, cache.path());
        const auto warm = analyze(project, cache.path());

        EXPECT_EQ(cold.cache.hits, 0U) << project;
        EXPECT_EQ(cold.cache.misses, cold.files.size()) << project;
        EXPECT_EQ(warm.cache.hits, warm.files.size()) << project;
        EXPECT_EQ(warm.cache.misses, 0U) << project;
        EXPECT_EQ(comparable(cold), comparable(none)) << project;
        EXPECT_EQ(comparable(warm), comparable(none)) << project;
    }
}

TEST(Cache, CachesFilesWithSyntaxErrorsToo) {
    TempDirectory cache("syntax");
    const auto cold = analyze(sample, cache.path());
    const auto warm = analyze(sample, cache.path());
    ASSERT_EQ(cold.syntax_errors(), 1U);
    EXPECT_EQ(warm.syntax_errors(), 1U);
    EXPECT_EQ(warm.cache.hits, warm.files.size());
    EXPECT_EQ(warm.files_without_rules(), cold.files_without_rules());
}

TEST(Cache, ChangingOneFileCausesExactlyOneMiss) {
    TempDirectory project("one-change-project");
    TempDirectory cache("one-change-cache");
    write(project.path() / "a.js", "export function a() { const unused = 1; }\n");
    write(project.path() / "b.js", "export function b() { return 1; }\n");
    write(project.path() / "c.js", "export function c() { return 2; }\n");

    const auto cold = analyze(project.path(), cache.path());
    ASSERT_EQ(cold.ranked_findings().size(), 1U);

    write(project.path() / "a.js", "export function a() { return 3; }\n");
    const auto changed = analyze(project.path(), cache.path());
    EXPECT_EQ(changed.cache.hits, 2U);
    EXPECT_EQ(changed.cache.misses, 1U);
    EXPECT_TRUE(changed.ranked_findings().empty());  // The edit took effect.

    const auto again = analyze(project.path(), cache.path());
    EXPECT_EQ(again.cache.hits, 3U);
}

TEST(Cache, CrossFileResultsFollowAChangeInAnotherFile) {
    TempDirectory project("cross-project");
    TempDirectory cache("cross-cache");
    write(project.path() / "caller.js", "import { target } from './target.js';\nexport function run() { return target(); }\n");
    write(project.path() / "target.js", "export function target() { return 1; }\n");

    const auto cold = analyze(project.path(), cache.path());
    ASSERT_EQ(cold.call_graph.edges.size(), 1U);

    // The caller is unchanged and comes from the cache, yet its edge must disappear.
    write(project.path() / "target.js", "export function renamed() { return 1; }\n");
    const auto changed = analyze(project.path(), cache.path());
    EXPECT_EQ(changed.cache.hits, 1U);
    EXPECT_EQ(changed.cache.misses, 1U);
    EXPECT_TRUE(changed.call_graph.edges.empty());
    EXPECT_EQ(changed.call_graph.unresolved.at("export not found"), 1U);
}

TEST(Cache, ADamagedEntryIsReplacedAndTheReportStaysCorrect) {
    TempDirectory cache("damaged");
    const auto none = analyze(classes);
    analyze(classes, cache.path());

    // Damage every kind of way an entry can go wrong.
    std::vector<fs::path> entries;
    for (const auto& entry : fs::directory_iterator(cache.path())) entries.push_back(entry.path());
    ASSERT_EQ(entries.size(), 2U);
    write(entries[0], "{ this is not json");
    {
        json other = json::parse(std::ifstream(entries[1]));
        other["result"].erase("findings");
        write(entries[1], other.dump());
    }

    const auto repaired = analyze(classes, cache.path());
    EXPECT_EQ(repaired.cache.damaged, 2U);
    EXPECT_EQ(repaired.cache.misses, 2U);
    EXPECT_EQ(comparable(repaired), comparable(none));

    const auto warm = analyze(classes, cache.path());
    EXPECT_EQ(warm.cache.hits, 2U);
    EXPECT_EQ(warm.cache.damaged, 0U);
}

TEST(Cache, EntriesFromAnotherVersionAreMisses) {
    TempDirectory cache("version");
    analyze(classes, cache.path());
    for (const auto& entry : fs::directory_iterator(cache.path())) {
        json document = json::parse(std::ifstream(entry.path()));
        document["tool"] = "0.0.0-other";
        write(entry.path(), document.dump());
    }
    const auto report = analyze(classes, cache.path());
    EXPECT_EQ(report.cache.hits, 0U);
    EXPECT_EQ(report.cache.misses, report.files.size());
    EXPECT_EQ(report.cache.damaged, 0U);  // Intact, only not ours.
}

TEST(Cache, LeavesNoTemporaryFilesBehind) {
    TempDirectory cache("tidy");
    analyze(classes, cache.path());
    for (const auto& entry : fs::directory_iterator(cache.path())) {
        EXPECT_EQ(entry.path().extension(), ".json") << entry.path();
    }
}

TEST(Cache, MustNotLiveInsideTheAnalyzedFolder) {
    TempDirectory project("inside");
    write(project.path() / "a.js", "export function a() {}\n");
    EXPECT_THROW(analyze(project.path(), project.path() / ".cache"), std::runtime_error);
    EXPECT_THROW(analyze(project.path(), project.path()), std::runtime_error);
    EXPECT_FALSE(fs::exists(project.path() / ".cache"));
}

TEST(Cache, IsReportedOnlyWhenUsed) {
    const auto without = json::parse(scars::report::to_json(analyze(classes)));
    EXPECT_FALSE(without.contains("cache"));

    TempDirectory cache("reported");
    const auto with = json::parse(scars::report::to_json(analyze(classes, cache.path())));
    EXPECT_EQ(with["cache"]["misses"], 2);
    EXPECT_EQ(with["cache"]["stored"], 2);
}

}  // namespace
