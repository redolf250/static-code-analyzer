#pragma once

#include <cstdint>

namespace scars::parse {

/// 1-based position. Columns count characters (code points), not bytes.
struct Location {
    std::uint32_t line = 1;
    std::uint32_t column = 1;
};

/// From the start of a construct to just past its last character.
struct Range {
    Location begin;
    Location end;
};

inline bool operator<(const Location& a, const Location& b) {
    return a.line != b.line ? a.line < b.line : a.column < b.column;
}

}  // namespace scars::parse
