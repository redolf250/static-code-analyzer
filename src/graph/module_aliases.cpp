#include "graph/module_aliases.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <sstream>

#include <nlohmann/json.hpp>

#include "scars/core/path_utils.hpp"

namespace fs = std::filesystem;

namespace scars::graph {
namespace {

/// Forward slashes, no "./" prefix, no trailing slash; empty for the root. Returns
/// nothing for a path that leaves the root.
std::optional<std::string> normalized(const std::string& text) {
    const fs::path path = fs::path(std::u8string(text.begin(), text.end())).lexically_normal();
    std::string result = to_utf8(path);
    if (result == ".") result.clear();
    while (result.ends_with('/')) result.pop_back();
    if (result == ".." || result.starts_with("../") || result.starts_with('/')) return std::nullopt;
    return result;
}

std::string join(const std::string& base, const std::string& tail) {
    return base.empty() ? tail : base + "/" + tail;
}

std::size_t stars(std::string_view text) {
    return static_cast<std::size_t>(std::count(text.begin(), text.end(), '*'));
}

}  // namespace

std::string strip_jsonc(std::string_view text) {
    // First pass: comments.
    std::string without_comments;
    without_comments.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"') {
            without_comments += c;
            for (++i; i < text.size(); ++i) {
                without_comments += text[i];
                if (text[i] == '\\' && i + 1 < text.size()) {
                    without_comments += text[++i];
                } else if (text[i] == '"') {
                    break;
                }
            }
        } else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            while (i < text.size() && text[i] != '\n') ++i;
            if (i < text.size()) without_comments += '\n';
        } else if (c == '/' && i + 1 < text.size() && text[i + 1] == '*') {
            const std::size_t end = text.find("*/", i + 2);
            i = end == std::string_view::npos ? text.size() : end + 1;
            without_comments += ' ';
        } else {
            without_comments += c;
        }
    }

    // Second pass: a comma directly before a closing bracket.
    std::string result;
    result.reserve(without_comments.size());
    for (std::size_t i = 0; i < without_comments.size(); ++i) {
        const char c = without_comments[i];
        if (c == '"') {
            result += c;
            for (++i; i < without_comments.size(); ++i) {
                result += without_comments[i];
                if (without_comments[i] == '\\' && i + 1 < without_comments.size()) {
                    result += without_comments[++i];
                } else if (without_comments[i] == '"') {
                    break;
                }
            }
        } else if (c == ',') {
            std::size_t next = i + 1;
            while (next < without_comments.size() &&
                   std::isspace(static_cast<unsigned char>(without_comments[next]))) {
                ++next;
            }
            const bool trailing = next < without_comments.size() &&
                                  (without_comments[next] == '}' || without_comments[next] == ']');
            if (!trailing) result += c;
        } else {
            result += c;
        }
    }
    return result;
}

std::optional<ModuleAliases> read_module_aliases(const fs::path& root,
                                                 std::vector<std::string>& warnings) {
    const fs::path file = root / "tsconfig.json";
    std::error_code error;
    if (!fs::is_regular_file(file, error)) return std::nullopt;

    const auto warn = [&](const std::string& message) {
        warnings.push_back("tsconfig.json: " + message);
    };

    std::ifstream stream(file, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (!stream && !stream.eof()) {
        warn("cannot be read; path aliases are not used");
        return std::nullopt;
    }
    if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3);

    nlohmann::json document;
    try {
        document = nlohmann::json::parse(strip_jsonc(text));
    } catch (const nlohmann::json::exception& problem) {
        warn(std::string("is not valid JSON, so path aliases are not used (") + problem.what() +
             ")");
        return std::nullopt;
    }
    if (!document.is_object()) return std::nullopt;

    const auto options = document.find("compilerOptions");
    ModuleAliases aliases;
    if (options != document.end() && options->is_object()) {
        const auto base = options->find("baseUrl");
        if (base != options->end() && base->is_string()) {
            if (const auto relative = normalized(base->get<std::string>())) {
                aliases.base_url = *relative;
            } else {
                warn("baseUrl lies outside the analyzed folder and is ignored");
            }
        }
        const auto paths = options->find("paths");
        if (paths != options->end() && paths->is_object()) {
            for (const auto& [pattern, targets] : paths->items()) {
                if (stars(pattern) > 1 || !targets.is_array()) {
                    warn("path pattern '" + pattern + "' is not supported and is ignored");
                    continue;
                }
                ModuleAliases::Mapping mapping{pattern, {}};
                for (const auto& target : targets) {
                    if (target.is_string() && stars(target.get<std::string>()) <= 1) {
                        mapping.targets.push_back(target.get<std::string>());
                    }
                }
                if (!mapping.targets.empty()) aliases.paths.push_back(std::move(mapping));
            }
        }
    }
    if (!aliases.base_url && aliases.paths.empty()) {
        if (document.contains("extends")) {
            warn("extends another file, which is not followed; its path aliases are not used");
        }
        return std::nullopt;
    }
    return aliases;
}

std::vector<std::string> alias_candidates(const ModuleAliases& aliases,
                                          std::string_view specifier) {
    // Targets are relative to baseUrl, or else to tsconfig.json itself.
    const std::string anchor = aliases.base_url.value_or("");

    const ModuleAliases::Mapping* best = nullptr;
    std::string captured;
    std::size_t best_prefix = 0;
    for (const ModuleAliases::Mapping& mapping : aliases.paths) {
        const std::size_t star = mapping.pattern.find('*');
        if (star == std::string::npos) {
            if (mapping.pattern == specifier) {  // An exact match beats any wildcard.
                best = &mapping;
                captured.clear();
                best_prefix = static_cast<std::size_t>(-1);
                break;
            }
            continue;
        }
        const std::string_view prefix = std::string_view(mapping.pattern).substr(0, star);
        const std::string_view suffix = std::string_view(mapping.pattern).substr(star + 1);
        if (specifier.size() < prefix.size() + suffix.size() || !specifier.starts_with(prefix) ||
            !specifier.ends_with(suffix)) {
            continue;
        }
        if (best == nullptr || prefix.size() > best_prefix) {
            best = &mapping;
            best_prefix = prefix.size();
            captured = std::string(
                specifier.substr(prefix.size(), specifier.size() - prefix.size() - suffix.size()));
        }
    }

    std::vector<std::string> candidates;
    if (best != nullptr) {
        for (std::string target : best->targets) {
            const std::size_t star = target.find('*');
            if (star != std::string::npos) target.replace(star, 1, captured);
            if (const auto path = normalized(join(anchor, target))) candidates.push_back(*path);
        }
    }
    if (aliases.base_url) {
        if (const auto path = normalized(join(anchor, std::string(specifier)))) {
            candidates.push_back(*path);
        }
    }
    return candidates;
}

}  // namespace scars::graph
