#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#include <nlohmann/json.hpp>

#include "scars/analysis/analyzer.hpp"
#include "scars/parse/parser.hpp"
#include "scars/report/report.hpp"

using scars::ingest::Language;
using scars::parse::ConstructCounts;
using scars::parse::Parser;

namespace {

// One of everything FR-008 lists, plus a few near-misses that must not count.
constexpr const char* snippet =
    "const a = 1;\n"                     // variable declaration 1
    "var b;\n"                           // variable declaration 2
    "function f(x) {\n"                  // function declaration
    "  if (x) { return 1; }\n"           // conditional statement, return 1
    "  for (let i = 0; i < x; i++) {}\n" // loop 1, variable declaration 3
    "  while (x) { x--; }\n"             // loop 2, expression statement 1
    "  return x ? g(x) : h(x);\n"        // return 2, conditional expression, 2 calls
    "}\n"
    "const e = function () {};\n"        // variable declaration 4, function expression
    "const ar = () => 1;\n"              // variable declaration 5, arrow function
    "class C { m() {} }\n"               // class declaration, method
    "b = a + 1;\n"                       // assignment, expression statement 2
    "a += 2;\n"                          // augmented assignment, expression statement 3
    "switch (b) { case 1: break; }\n"    // conditional statement 2
    "do { } while (b);\n"                // loop 3
    "for (const k of [1]) {}\n";         // loop 4, variable declaration 6

TEST(Constructs, CountsEachKindFR008Lists) {
    Parser parser;
    const auto result = parser.parse(snippet, Language::JavaScript);
    ASSERT_TRUE(result.errors.empty());
    const ConstructCounts& c = result.constructs;
    EXPECT_EQ(c.variable_declarations, 6U);
    EXPECT_EQ(c.function_declarations, 1U);
    EXPECT_EQ(c.function_expressions, 1U);
    EXPECT_EQ(c.arrow_functions, 1U);
    EXPECT_EQ(c.methods, 1U);
    EXPECT_EQ(c.class_declarations, 1U);
    EXPECT_EQ(c.class_expressions, 0U);
    EXPECT_EQ(c.conditional_statements, 2U);
    EXPECT_EQ(c.conditional_expressions, 1U);
    EXPECT_EQ(c.loops, 4U);
    EXPECT_EQ(c.return_statements, 2U);
    EXPECT_EQ(c.function_calls, 2U);
    EXPECT_EQ(c.expression_statements, 3U);
    EXPECT_EQ(c.assignments, 2U);
}

TEST(Constructs, AgreeWithTheFunctionAndClassTotals) {
    Parser parser;
    const auto result = parser.parse(
        "function a() {}\nconst b = function () {};\nconst c = () => {};\n"
        "function* d() {}\nconst e = { m() {} };\nclass F { n() {} }\nconst G = class {};\n",
        Language::JavaScript);
    ASSERT_TRUE(result.errors.empty());
    const ConstructCounts& c = result.constructs;
    EXPECT_EQ(c.function_declarations + c.function_expressions + c.arrow_functions + c.methods,
              result.functions);
    EXPECT_EQ(c.class_declarations + c.class_expressions, result.classes);
    EXPECT_EQ(c.class_expressions, 1U);
}

TEST(Constructs, DoNotCountInitialValuesNewOrUpdates) {
    Parser parser;
    const auto result = parser.parse("let x = 1;\nx++;\nconst o = new Date();\n", Language::JavaScript);
    EXPECT_EQ(result.constructs.assignments, 0U);
    EXPECT_EQ(result.constructs.function_calls, 0U);
    EXPECT_EQ(result.constructs.expression_statements, 1U);
}

TEST(Constructs, CoverTypeScriptDeclarations) {
    Parser parser;
    const auto result = parser.parse(
        "abstract class A { abstract m(): void; }\nfunction f(): void {}\nconst x: number = 1;\n",
        Language::TypeScript);
    ASSERT_TRUE(result.errors.empty());
    EXPECT_EQ(result.constructs.class_declarations, 1U);
    EXPECT_EQ(result.constructs.function_declarations, 1U);
    EXPECT_EQ(result.constructs.variable_declarations, 1U);
}

TEST(Constructs, AreTotalledAcrossFilesInTheReport) {
    const auto report =
        scars::analysis::analyze(std::filesystem::path(SCARS_FIXTURE_DIR) / "impact");
    const ConstructCounts total = report.constructs();
    std::size_t loops = 0;
    for (const auto& file : report.files) loops += file.parsed.constructs.loops;
    EXPECT_EQ(total.loops, loops);
    EXPECT_EQ(total.loops, 3U);                  // hot.js: while, for...of; nested.js: for...of
    EXPECT_EQ(total.function_declarations, 5U);  // hot, one, two, g, outer
    EXPECT_EQ(total.variable_declarations, 7U);  // k, a, b, c; q; x, z

    const auto json = nlohmann::json::parse(scars::report::to_json(report));
    EXPECT_EQ(json["constructs"]["loops"], total.loops);
    EXPECT_EQ(json["constructs"]["function_declarations"], 5);
}

}  // namespace
