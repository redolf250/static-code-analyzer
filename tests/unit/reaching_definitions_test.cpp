#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "analysis/reaching_definitions.hpp"
#include "graph/control_flow_graph.hpp"
#include "scars/parse/parser.hpp"
#include "parse/syntax_tree.hpp"
#include "semantic/semantic_model.hpp"

using scars::analysis::Definition;
using scars::analysis::ReachingRead;
using Kind = Definition::Kind;

namespace {

/// Reads of local variables in `function f(a, n) { <body> }`, in source order.
std::vector<ReachingRead> reads(const std::string& body) {
    scars::parse::Parser parser;
    const auto parsed = parser.parse("function f(a, n) {\n" + body + "\n}\n",
                                     scars::ingest::Language::JavaScript);
    EXPECT_TRUE(parsed.errors.empty()) << body;
    const auto model = scars::semantic::build(*parsed.tree);
    const auto graphs = scars::graph::build_control_flow(*parsed.tree);
    const auto result = scars::analysis::reaching_definitions(model, graphs.at(1));  // f
    EXPECT_TRUE(result.has_value());
    auto found = result.value_or(std::vector<ReachingRead>{});
    std::sort(found.begin(), found.end(), [](const ReachingRead& a, const ReachingRead& b) {
        return std::tie(a.location.line, a.location.column) <
               std::tie(b.location.line, b.location.column);
    });
    return found;
}

/// The kinds of definition reaching each read, such as "AA" or "U".
std::vector<std::string> kinds(const std::string& body) {
    std::vector<std::string> result;
    for (const ReachingRead& read : reads(body)) {
        std::string text;
        for (const Definition& d : read.definitions) {
            text += d.kind == Kind::Assignment ? 'A' : d.kind == Kind::Undefined ? 'U' : 'T';
        }
        std::sort(text.begin(), text.end());
        result.push_back(text);
    }
    return result;
}

using Texts = std::vector<std::string>;

TEST(ReachingDefinitions, JoinsDefinitionsFromBothBranches) {
    EXPECT_EQ(kinds("let x = 1;\nif (a) x = 2;\nuse(x);"), (Texts{"AA"}));
    EXPECT_EQ(kinds("let x = 1;\nif (a) x = 2; else x = 3;\nuse(x);"), (Texts{"AA"}));
    EXPECT_EQ(kinds("let x = 1;\nx = 2;\nuse(x);"), (Texts{"A"}));
}

TEST(ReachingDefinitions, CarriesDefinitionsAroundLoops) {
    EXPECT_EQ(kinds("let x = 0;\nwhile (n) { use(x); x = n; }"), (Texts{"AA"}));
}

TEST(ReachingDefinitions, ConditionalAssignmentsDoNotReplace) {
    EXPECT_EQ(kinds("let x = 1;\na && (x = 2);\nuse(x);"), (Texts{"AA"}));
}

TEST(ReachingDefinitions, StartsVariablesInTheirInitialState) {
    EXPECT_EQ(kinds("use(x);\nvar x = 1;"), (Texts{"U"}));           // Hoisted `var`.
    EXPECT_EQ(kinds("use(x);\nlet x = 1;"), (Texts{"T"}));           // Dead zone.
    EXPECT_EQ(kinds("let x;\nuse(x);"), (Texts{"U"}));               // Stores undefined.
    EXPECT_EQ(kinds("let x;\nif (a) x = 1;\nuse(x);"), (Texts{"AU"}));
    EXPECT_EQ(kinds("let x = x + 1;"), (Texts{"T"}));
}

TEST(ReachingDefinitions, LeavesOutWhatItCannotFollow) {
    EXPECT_EQ(kinds("let x = 1;\nconst g = () => x;\nuse(x);"), Texts{});          // Captured.
    EXPECT_EQ(kinds("let x;\ntry { x = f(); } catch { x = 0; }\nuse(x);"), Texts{});  // In try.
    EXPECT_EQ(kinds("use(a);"), Texts{});                                           // Parameter.
    EXPECT_EQ(kinds("return 1;\nlet x;\nuse(x);"), Texts{});                        // Unreachable.
}

}  // namespace
