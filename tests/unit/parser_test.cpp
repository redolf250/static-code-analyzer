#include <gtest/gtest.h>

#include <string>

#include "scars/parse/parser.hpp"

using scars::ingest::Language;
using scars::parse::Parser;

namespace {

TEST(Parser, CountsFunctionsAndClasses) {
    Parser parser;
    const auto result = parser.parse(
        "function a() {}\n"
        "const b = function () {};\n"
        "const c = () => 1;\n"
        "class D { e() {} *f() {} }\n"
        "function* g() {}\n",
        Language::JavaScript);
    EXPECT_TRUE(result.errors.empty());
    EXPECT_EQ(result.functions, 6u);
    EXPECT_EQ(result.classes, 1u);
}

TEST(Parser, AcceptsTypeScriptAndTsx) {
    Parser parser;
    EXPECT_TRUE(parser.parse("const n: number = <number>x;", Language::TypeScript).errors.empty());
    EXPECT_TRUE(parser.parse("const v = <div id=\"a\">hi</div>;", Language::Tsx).errors.empty());
}

TEST(Parser, ReportsOneBasedCharacterPositions) {
    Parser parser;
    // The two-byte characters must count as one column each.
    const auto result = parser.parse("const ok = 1;\nconst s = \"\xC3\xA9\xC3\xA9\"; )\n",
                                     Language::JavaScript);
    ASSERT_FALSE(result.errors.empty());
    EXPECT_EQ(result.errors[0].location.line, 2u);
    EXPECT_EQ(result.errors[0].location.column, 17u);
}

TEST(Parser, IgnoresAByteOrderMark) {
    Parser parser;
    const auto result = parser.parse("\xEF\xBB\xBF)", Language::JavaScript);
    ASSERT_FALSE(result.errors.empty());
    EXPECT_EQ(result.errors[0].location.column, 1u);
}

TEST(Parser, ReportsMissingTokens) {
    Parser parser;
    EXPECT_FALSE(parser.parse("function f( {", Language::JavaScript).errors.empty());
}

TEST(Parser, ReportsTheInnermostError) {
    Parser parser;
    // tree-sitter wraps this whole function in an ERROR node starting at 1:1.
    const auto result =
        parser.parse("function broken( {\n    return 1 +;\n}\n", Language::JavaScript);
    ASSERT_EQ(result.errors.size(), 1u);
    EXPECT_EQ(result.errors[0].location.line, 2u);
}

TEST(Parser, SurvivesDeeplyNestedAndBinaryInput) {
    Parser parser;
    const std::string nested = "x = " + std::string(50000, '[') + std::string(50000, ']') + ";";
    EXPECT_TRUE(parser.parse(nested, Language::JavaScript).errors.empty());
    const std::string binary("\0\xFF\xFE{{{\0", 8);
    EXPECT_NO_THROW(parser.parse(binary, Language::TypeScript));
}

}  // namespace
