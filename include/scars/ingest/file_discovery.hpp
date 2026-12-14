#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace scars::ingest {

enum class Language { JavaScript, TypeScript, Tsx };

struct SourceFile {
    std::filesystem::path path;      ///< Path used to open the file.
    std::filesystem::path relative;  ///< Path relative to the analysis root.
    Language language;
};

struct DiscoveryResult {
    std::vector<SourceFile> files;       ///< Sorted by relative path.
    std::vector<std::string> warnings;   ///< Directories that could not be read.
};

/// Names skipped unless the caller replaces the list.
std::vector<std::string> default_exclusions();

/// Chooses a grammar from the file extension, ignoring case.
std::optional<Language> detect_language(const std::filesystem::path& path);

/// Finds supported files under `root`, which may be a directory or one file.
///
/// An exclusion matches a file or directory name ("dist") or a path relative
/// to the root ("src/generated"). Exclusions do not apply to a file that is
/// passed directly as `root`.
///
/// Throws std::runtime_error if `root` does not exist or is an unsupported file.
DiscoveryResult discover(const std::filesystem::path& root,
                         const std::vector<std::string>& exclusions);

}  // namespace scars::ingest
