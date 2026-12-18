#include <gtest/gtest.h>

#include <filesystem>
#include <vector>

#include <nlohmann/json.hpp>

#include "scars/analysis/analyzer.hpp"
#include "scars/core/process_memory.hpp"
#include "scars/report/report.hpp"

TEST(PeakMemory, IsReportedAndOnlyGrows) {
    const std::size_t before = scars::peak_memory_bytes();
    EXPECT_GT(before, 1024U * 1024U);  // A running test program uses over a megabyte.

    std::vector<char> block(64U * 1024U * 1024U, 1);  // Touch 64 MiB.
    EXPECT_GE(scars::peak_memory_bytes(), before + 32U * 1024U * 1024U);
    EXPECT_EQ(block.back(), 1);
}

TEST(PeakMemory, AppearsInTheReport) {
    const auto report = scars::analysis::analyze(std::filesystem::path(SCARS_FIXTURE_DIR) / "impact");
    EXPECT_GT(report.timings.peak_memory_bytes, 0U);
    const auto json = nlohmann::json::parse(scars::report::to_json(report));
    EXPECT_EQ(json["resources"]["peak_memory_bytes"], report.timings.peak_memory_bytes);
}
