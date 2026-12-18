#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

namespace scars::bench {

/// A module of `functions` functions. Each has a loop, branches, a call to the one
/// before it and an unused variable, so every stage and several rules have work to
/// do. `previous` imports the last function of another module, to give the call
/// graph links across files. The same generator is mirrored in scaling.py.
inline std::string synthetic_module(std::size_t functions, const std::string& previous = "") {
    std::string text;
    if (!previous.empty()) {
        text += "import { f" + std::to_string(functions - 1) + " as imported } from './" +
                previous + ".js';\n";
    }
    for (std::size_t i = 0; i < functions; ++i) {
        const std::string n = std::to_string(i);
        text += "export function f" + n + "(a, b) {\n";
        text += "  let total = 0;\n";
        text += "  const unused" + n + " = a * 2 + b * 2;\n";
        text += "  for (let k = 0; k < a; k++) {\n";
        text += "    if (k % 2 === 0) { total += k * b; } else { total -= b; }\n";
        text += "  }\n";
        text += "  while (total > 100) { total = total / 2; }\n";
        if (i > 0) {
            text += "  return f" + std::to_string(i - 1) + "(total, b) + (a + b) * (a + b);\n";
        } else if (!previous.empty()) {
            text += "  return imported(total, b);\n";
        } else {
            text += "  return total;\n";
        }
        text += "}\n";
    }
    return text;
}

/// Writes `files` modules of `functions` functions each into `directory`.
inline void write_synthetic_project(const std::filesystem::path& directory, std::size_t files,
                                    std::size_t functions) {
    std::filesystem::create_directories(directory);
    for (std::size_t m = 0; m < files; ++m) {
        const std::string previous = m == 0 ? "" : "m" + std::to_string(m - 1);
        std::ofstream(directory / ("m" + std::to_string(m) + ".js"), std::ios::binary)
            << synthetic_module(functions, previous);
    }
}

}  // namespace scars::bench
