#include <gtest/gtest.h>

#include <algorithm>
#include <stdexcept>

#include "scars/core/path_utils.hpp"
#include "scars/ingest/file_discovery.hpp"

namespace fs = std::filesystem;
using namespace scars::ingest;

namespace {

const fs::path fixtures = fs::path(SCARS_FIXTURE_DIR) / "sample-project";

std::vector<std::string> names(const DiscoveryResult& result) {
    std::vector<std::string> out;
    for (const SourceFile& file : result.files) out.push_back(scars::to_utf8(file.relative));
    return out;
}

TEST(FileDiscovery, FindsSupportedFilesAndSkipsExcludedDirectories) {
    const auto result = discover(fixtures, default_exclusions());
    const std::vector<std::string> expected = {"src/broken.js", "src/component.tsx",
                                               "src/math.js", "src/user.ts"};
    EXPECT_EQ(names(result), expected);
}

TEST(FileDiscovery, AppliesCustomExclusionsByNameAndRelativePath) {
    auto exclusions = default_exclusions();
    exclusions.push_back("broken.js");
    exclusions.push_back("src/user.ts");
    const std::vector<std::string> expected = {"src/component.tsx", "src/math.js"};
    EXPECT_EQ(names(discover(fixtures, exclusions)), expected);
}

TEST(FileDiscovery, AcceptsASingleFile) {
    const auto result = discover(fixtures / "src" / "user.ts", default_exclusions());
    ASSERT_EQ(result.files.size(), 1u);
    EXPECT_EQ(result.files[0].language, Language::TypeScript);
}

TEST(FileDiscovery, RejectsMissingPathsAndUnsupportedFiles) {
    EXPECT_THROW(discover(fixtures / "nope", {}), std::runtime_error);
    EXPECT_THROW(discover(fixtures / "README.txt", {}), std::runtime_error);
}

TEST(FileDiscovery, ChoosesGrammarByExtension) {
    EXPECT_EQ(detect_language("a.JSX"), Language::JavaScript);
    EXPECT_EQ(detect_language("a.cjs"), Language::JavaScript);
    EXPECT_EQ(detect_language("a.mts"), Language::TypeScript);
    EXPECT_EQ(detect_language("a.tsx"), Language::Tsx);
    EXPECT_FALSE(detect_language("a.json").has_value());
}

}  // namespace
