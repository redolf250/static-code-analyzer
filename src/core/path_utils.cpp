#include "scars/core/path_utils.hpp"

namespace scars {

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
}

}  // namespace scars
