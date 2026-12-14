#pragma once

#include <cstdint>

namespace scars::parse {

/// 1-based position. Columns count characters (code points), not bytes.
struct Location {
    std::uint32_t line = 1;
    std::uint32_t column = 1;
};

}  // namespace scars::parse
