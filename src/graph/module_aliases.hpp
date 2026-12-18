#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace scars::graph {

/// `compilerOptions.baseUrl` and `compilerOptions.paths` of the tsconfig.json at the
/// analysis root. `extends` is not followed.
struct ModuleAliases {
    struct Mapping {
        std::string pattern;  ///< At most one `*`.
        std::vector<std::string> targets;
    };
    /// Relative to the root, with forward slashes; empty means the root itself.
    std::optional<std::string> base_url;
    std::vector<Mapping> paths;
};

/// Removes comments and trailing commas, which tsconfig.json allows and JSON does not.
/// Text inside strings is left alone.
std::string strip_jsonc(std::string_view text);

/// Reads `<root>/tsconfig.json`. Returns nothing when there is none, or when it
/// declares neither `baseUrl` nor `paths`. Problems are added to `warnings`; this
/// never throws.
std::optional<ModuleAliases> read_module_aliases(const std::filesystem::path& root,
                                                 std::vector<std::string>& warnings);

/// Where a non-relative import specifier may lead, as paths relative to the root
/// (without an extension search), in the order TypeScript tries them: the best
/// matching `paths` entry, then `baseUrl`.
std::vector<std::string> alias_candidates(const ModuleAliases& aliases,
                                          std::string_view specifier);

}  // namespace scars::graph
