#pragma once

#include <cstddef>

namespace scars {

/// The most physical memory this process has used so far, in bytes, or 0 if the
/// system does not say. It only ever grows, so in a process that analyzes several
/// projects it covers all of them.
std::size_t peak_memory_bytes();

}  // namespace scars
