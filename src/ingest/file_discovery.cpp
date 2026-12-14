#include "scars/ingest/file_discovery.hpp"

#include <algorithm>
#include <stdexcept>
#include <system_error>

#include "scars/core/path_utils.hpp"

namespace fs = std::filesystem;

namespace scars::ingest {
namespace {

bool is_excluded(const fs::path& relative, const std::vector<std::string>& exclusions) {
    const std::string name = to_utf8(relative.filename());
    const std::string full = to_utf8(relative);
    return std::any_of(exclusions.begin(), exclusions.end(), [&](const std::string& entry) {
        return entry == name || entry == full;
    });
}

}  // namespace

std::vector<std::string> default_exclusions() {
    return {"node_modules", "dist", "build", ".git"};
}

std::optional<Language> detect_language(const fs::path& path) {
    std::string extension = to_utf8(path.extension());
    for (char& c : extension) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    if (extension == ".js" || extension == ".jsx" || extension == ".mjs" || extension == ".cjs") {
        return Language::JavaScript;
    }
    if (extension == ".ts" || extension == ".mts" || extension == ".cts") {
        return Language::TypeScript;
    }
    if (extension == ".tsx") return Language::Tsx;
    return std::nullopt;
}

DiscoveryResult discover(const fs::path& root, const std::vector<std::string>& exclusions) {
    std::error_code error;
    const fs::file_status status = fs::status(root, error);
    if (error || !fs::exists(status)) {
        throw std::runtime_error("path does not exist: " + to_utf8(root));
    }

    DiscoveryResult result;
    if (!fs::is_directory(status)) {
        const auto language = detect_language(root);
        if (!language) {
            throw std::runtime_error("unsupported file type: " + to_utf8(root));
        }
        result.files.push_back({root, root.filename(), *language});
        return result;
    }

    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied,
                                        error);
    if (error) {
        throw std::runtime_error("cannot read directory: " + to_utf8(root) + ": " +
                                 error.message());
    }
    const fs::recursive_directory_iterator end;
    while (it != end) {
        const fs::path relative = it->path().lexically_relative(root);
        std::error_code entry_error;
        const bool directory = it->is_directory(entry_error);

        if (is_excluded(relative, exclusions)) {
            if (directory) it.disable_recursion_pending();
        } else if (!directory && it->is_regular_file(entry_error)) {
            if (const auto language = detect_language(relative)) {
                result.files.push_back({it->path(), relative, *language});
            }
        }

        it.increment(error);
        if (error) {
            result.warnings.push_back("directory scan stopped early after " + to_utf8(relative) +
                                      ": " + error.message());
            break;
        }
    }

    std::sort(result.files.begin(), result.files.end(),
              [](const SourceFile& a, const SourceFile& b) {
                  return to_utf8(a.relative) < to_utf8(b.relative);
              });
    return result;
}

}  // namespace scars::ingest
