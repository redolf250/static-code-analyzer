#pragma once

#include <filesystem>
#include <string>

namespace scars {

/// UTF-8 form of a path with forward slashes, identical on every platform.
std::string to_utf8(const std::filesystem::path& path);

}  // namespace scars
