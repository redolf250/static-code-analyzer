#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "graph/call_summary.hpp"
#include "scars/analysis/analyzer.hpp"

namespace scars::analysis {

/// FNV-1a over bytes. Unlike std::hash it gives the same value on every platform and
/// run, which a file on disk needs.
std::uint64_t content_hash(std::string_view bytes);

/// An on-disk store of what is worked out about one file from its own contents: syntax
/// errors, counts, metrics, findings and the call summary. Whatever depends on other
/// files (the linked call graph, callers, recursion and impact) is recomputed, so the
/// cache can never go stale because a different file changed.
///
/// An entry is used only if the path, the content hash, the tool version and
/// `format` all match. Bump `format` whenever a rule or the stored data changes.
class FileCache {
public:
    static constexpr int format = 1;

    /// Creates the folder if needed. Throws std::runtime_error if it cannot be used.
    explicit FileCache(std::filesystem::path directory);

    /// Fills `result` and `summary` from the entry for this path and content, if it is
    /// there and intact. A damaged entry counts as a miss.
    bool load(const std::string& path, std::uint64_t hash, FileResult& result,
              std::optional<graph::FileSummary>& summary);

    /// Replaces the entry for this path. Failure to write is remembered, not thrown.
    void store(const std::string& path, std::uint64_t hash, const FileResult& result,
               const std::optional<graph::FileSummary>& summary);

    const CacheStatistics& statistics() const { return statistics_; }

private:
    std::filesystem::path entry_path(const std::string& path) const;

    std::filesystem::path directory_;
    CacheStatistics statistics_;
};

}  // namespace scars::analysis
