#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "scars/analysis/analyzer.hpp"

namespace fs = std::filesystem;
using scars::analysis::Confidence;
using scars::analysis::FileResult;
using scars::analysis::Severity;

namespace {

/// Analyzes `source` as a file with the given name.
FileResult analyze_source(const std::string& source, const std::string& name = "input.ts") {
    const auto* test = testing::UnitTest::GetInstance()->current_test_info();
    const fs::path directory = fs::temp_directory_path() /
                               (std::string("scars-") + test->test_suite_name() + "-" +
                                test->name());
    fs::create_directories(directory);
    std::ofstream(directory / name, std::ios::binary) << source;
    auto report = scars::analysis::analyze(directory / name);
    fs::remove_all(directory);
    return report.files.at(0);
}

/// Names quoted in the unused-declaration findings, sorted.
std::vector<std::string> unused(const std::string& source, const std::string& name = "input.ts") {
    const FileResult result = analyze_source(source, name);
    EXPECT_TRUE(result.rules_applied) << source;
    std::vector<std::string> names;
    for (const auto& finding : result.findings) {
        if (!finding.rule.starts_with("UNUSED_")) continue;
        const auto first = finding.description.find('\'');
        const auto last = finding.description.rfind('\'');
        names.push_back(finding.description.substr(first + 1, last - first - 1));
    }
    std::sort(names.begin(), names.end());
    return names;
}

using Names = std::vector<std::string>;
const Names none;

TEST(UnusedDeclarations, ReportsPositionSeverityAndSuggestion) {
    const auto result = analyze_source("export const a = 1;\nfunction f() {\n  const b = 2;\n}\n");
    ASSERT_EQ(result.findings.size(), 1u);
    const auto& finding = result.findings[0];
    EXPECT_EQ(finding.rule, "UNUSED_VARIABLE");
    EXPECT_EQ(finding.location.line, 3u);
    EXPECT_EQ(finding.location.column, 9u);
    EXPECT_EQ(finding.severity, Severity::Medium);
    EXPECT_EQ(finding.confidence, Confidence::Confirmed);
    EXPECT_FALSE(finding.suggestion.empty());
}

TEST(UnusedDeclarations, ReportsVariablesAndImports) {
    EXPECT_EQ(unused("import d, * as ns from 'm'; import {a, b as c} from 'm'; export {};"),
              (Names{"a", "c", "d", "ns"}));
    EXPECT_EQ(unused("export {}; let x; x = 1; const {p, q: r} = o; const [s] = o;"),
              (Names{"p", "r", "s", "x"}));
    EXPECT_EQ(unused("export {}; for (const item of list) {}"), (Names{"item"}));
}

TEST(UnusedDeclarations, ScopesAreLexical) {
    EXPECT_EQ(unused("export const x = 1; function f() { const x = 2; } f();"), (Names{"x"}));
    EXPECT_EQ(unused("export {}; const y = 1; export function g(y: number) { return y; }"),
              (Names{"y"}));
}

TEST(UnusedDeclarations, CountsUsesThatAreEasyToMiss) {
    EXPECT_EQ(unused("export const a = 1; const b = 2; export { b }; const c = 3; export default c;"),
              none);
    EXPECT_EQ(unused("const a = 1; module.exports = { a };", "input.js"), none);
    EXPECT_EQ(unused("import {T} from 'm'; export const v: T = 1;"), none);
    EXPECT_EQ(unused("import * as ns from 'm'; export let v: ns.T;"), none);
    EXPECT_EQ(unused("export function f() { g(); function g() {} }"), none);
    EXPECT_EQ(unused("export function f() { return () => later; } const later = 1;"), none);
    EXPECT_EQ(unused("export {}; let n = 0; n++; let m = 0; m += 1;"), none);
    EXPECT_EQ(unused("export {}; const k = 'a'; const o = {}; export const v = {[k]: o.k};"), none);
    EXPECT_EQ(unused("export {}; const d = 1; export function f({a = d} = {}) { return a; }"), none);
    EXPECT_EQ(unused("export {}; const i = 0; const arr = []; arr[i] = 1;"), none);
    EXPECT_EQ(unused("export {}; var v = 1; { var w = v; } export const z = w;"), none);
}

TEST(UnusedDeclarations, CountsJsxUses) {
    EXPECT_EQ(unused("import React from 'react'; import Foo from './foo';"
                     "export const v = <Foo/>;",
                     "input.tsx"),
              none);
    EXPECT_EQ(unused("import * as UI from 'ui'; const p = {}; export const v = <UI.A {...p}/>;",
                     "input.jsx"),
              none);
}

TEST(UnusedDeclarations, CountsImportsNamedInDocComments) {
    EXPECT_EQ(unused("import {A, B} from 'm';\n/** See {@link A#x}. @type {B[]} */\n"
                     "export const v = 1;"),
              none);
    // Ordinary comments and prose are not uses.
    EXPECT_EQ(unused("import {A} from 'm';\n// {A}\n/** A is mentioned. */\nexport const v = 1;"),
              (Names{"A"}));
}

TEST(UnusedDeclarations, IgnoresDeliberateOrNonRuntimeNames) {
    EXPECT_EQ(unused("export {}; const _skip = 1;"), none);
    EXPECT_EQ(unused("export {}; const {drop, ...rest} = o; use(rest);"), none);
    EXPECT_EQ(unused("export {}; declare const injected: number;"), none);
    EXPECT_EQ(unused("export type F = (h: number) => void;\n"
                     "export interface I { m(t: string): void; }\n"
                     "export abstract class C { abstract z(q: number): void; }\n"
                     "export function o(x: string): void;\n"
                     "export function o(x: any) { return x; }\n"
                     "export class K { constructor(private p: number) {} }\n"),
              none);
    EXPECT_EQ(unused("export namespace N { export const inner = 1; }"), none);
    EXPECT_FALSE(analyze_source("declare const only: number;", "input.d.ts").rules_applied);
}

TEST(UnusedDeclarations, MarksUncertainFindingsAsPotential) {
    const auto script = analyze_source("const globalName = 1;", "input.js");
    ASSERT_EQ(script.findings.size(), 1u);
    EXPECT_EQ(script.findings[0].confidence, Confidence::Potential);

    const auto evaluated =
        analyze_source("export function f(s) { const hidden = 1; return eval(s); }", "input.js");
    ASSERT_EQ(evaluated.findings.size(), 1u);
    EXPECT_EQ(evaluated.findings[0].confidence, Confidence::Potential);
}

TEST(Rules, AreSkippedForFilesWithSyntaxErrors) {
    const auto result = analyze_source("const a = 1; )", "input.js");
    EXPECT_FALSE(result.rules_applied);
    EXPECT_TRUE(result.findings.empty());
}

TEST(Rules, SurviveDeeplyNestedInput) {
    const std::string nested = "export const x = " + std::string(50000, '[') +
                               std::string(50000, ']') + ";";
    const auto result = analyze_source(nested, "input.js");
    EXPECT_TRUE(result.failure.empty());
    EXPECT_TRUE(result.rules_applied);
}

/// Lines of the unreachable-code findings.
std::vector<std::uint32_t> dead_lines(const std::string& body) {
    const auto result = analyze_source("export function f(a) {\n" + body + "\n}\n", "input.js");
    EXPECT_TRUE(result.rules_applied) << body;
    std::vector<std::uint32_t> lines;
    for (const auto& finding : result.findings) {
        if (finding.rule == "UNREACHABLE_CODE") lines.push_back(finding.location.line);
    }
    return lines;
}

using Lines = std::vector<std::uint32_t>;

TEST(UnreachableCode, FindsCodeAfterJumps) {
    // The function body starts on line 2.
    EXPECT_EQ(dead_lines("return;\na();\nb();"), (Lines{3}));
    EXPECT_EQ(dead_lines("throw a;\nif (a) { b(); }\nc();"), (Lines{3}));
    EXPECT_EQ(dead_lines("for (;;) {\nbreak;\na();\n}"), (Lines{4}));
    EXPECT_EQ(dead_lines("for (;;) {\ncontinue;\na();\n}"), (Lines{4}));
    EXPECT_EQ(dead_lines("switch (a) {\ncase 1:\nreturn 1;\nbreak;\n}"), (Lines{5}));
}

TEST(UnreachableCode, FollowsBranchesLoopsAndTry) {
    EXPECT_EQ(dead_lines("if (a) { return 1; } else { return 2; }\nb();"), (Lines{3}));
    EXPECT_EQ(dead_lines("while (true) {}\nb();"), (Lines{3}));
    EXPECT_EQ(dead_lines("do { return; } while (a);\nb();"), (Lines{3}));
    EXPECT_EQ(dead_lines("try { return a(); } finally { b(); }\nc();"), (Lines{3}));
    EXPECT_EQ(dead_lines("try { a(); } finally { return; }\nc();"), (Lines{3}));
    EXPECT_EQ(dead_lines("try { return a(); } catch (e) { throw e; }\nc();"), (Lines{3}));
}

TEST(UnreachableCode, DoesNotFlagReachableCode) {
    EXPECT_EQ(dead_lines("if (a) return;\nb();"), Lines{});
    EXPECT_EQ(dead_lines("while (true) { if (a) break; }\nb();"), Lines{});
    EXPECT_EQ(dead_lines("for (;;) { if (a) { break; } }\nb();"), Lines{});
    EXPECT_EQ(dead_lines("outer: while (true) { for (;;) { break outer; } }\nb();"), Lines{});
    EXPECT_EQ(dead_lines("block: { if (a) break block; return; }\nb();"), Lines{});
    EXPECT_EQ(dead_lines("do { if (a) continue; return; } while (a);\nb();"), Lines{});
    EXPECT_EQ(dead_lines("switch (a) { case 1: return 1; default: break; }\nb();"), Lines{});
    EXPECT_EQ(dead_lines("switch (a) { case 1: return 1; }\nb();"), Lines{});
    EXPECT_EQ(dead_lines("try { return a(); } catch { b(); }\nc();"), Lines{});
    EXPECT_EQ(dead_lines("try { throw a; } catch (e) { b(); }\nc();"), Lines{});
    EXPECT_EQ(dead_lines("for (;;) { try { break; } finally { b(); } }\nc();"), Lines{});
    EXPECT_EQ(dead_lines("return g();\nfunction g() {}\nvar v;"), Lines{});
}

/// Lines of the dead-assignment findings.
Lines dead_stores(const std::string& body) {
    const auto result = analyze_source("export function f(a) {\n" + body + "\n}\n", "input.js");
    EXPECT_TRUE(result.rules_applied) << body;
    Lines lines;
    for (const auto& finding : result.findings) {
        if (finding.rule == "DEAD_ASSIGNMENT") lines.push_back(finding.location.line);
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

TEST(DeadAssignment, FindsValuesNothingReads) {
    // The function body starts on line 2.
    EXPECT_EQ(dead_stores("let x = 1;\nx = 2;\nreturn x;"), (Lines{2}));
    EXPECT_EQ(dead_stores("let x = a;\nuse(x);\nx = 2;"), (Lines{4}));
    EXPECT_EQ(dead_stores("let x = 0;\nif (a) { x = 1; } else { x = 2; }\nreturn x;"), (Lines{2}));
    EXPECT_EQ(dead_stores("let x;\nx = 1;\nx = 2;\nreturn x;"), (Lines{3}));
}

TEST(DeadAssignment, KnowsThatDoWhileRunsItsBodyFirst) {
    EXPECT_EQ(dead_stores("let x = 1;\ndo { x = next(); } while (x);"), (Lines{2}));
}

TEST(DeadAssignment, TreatsClassFieldsAsRunningLater) {
    EXPECT_EQ(dead_stores("let l = 'a';\nclass I { name = l; }\nl = 'b';\nreturn new I();"),
              Lines{});
    // Functions written in a field are still analyzed themselves.
    EXPECT_EQ(dead_stores("return class { m = () => {\nlet y = 1;\ny = 2;\nreturn y; }; };"),
              (Lines{3}));
}

TEST(Positions, CountCharactersAlongOneLine) {
    const auto result = analyze_source(
        "export {}; const s = '\xC3\xA9'; use(s); const t = 1; const u = '\xC3\xA9'; const w = 2;",
        "input.js");
    std::vector<std::uint32_t> columns;
    for (const auto& finding : result.findings) columns.push_back(finding.location.column);
    EXPECT_EQ(columns, (std::vector<std::uint32_t>{41, 54, 69}));
}

TEST(DeadAssignment, KeepsValuesThatMayBeRead) {
    const Lines clean;
    EXPECT_EQ(dead_stores("let x = 1;\nif (a) { x = 2; }\nuse(x);"), clean);
    EXPECT_EQ(dead_stores("let i = 0;\nwhile (i < a) { i = next(); }"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\ndo { use(x); x = next(); } while (x);"), clean);
    EXPECT_EQ(dead_stores("for (let i = 0; i < a; i = i + 1) {}"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\nx = x + 1;\nreturn x;"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\nx += 1;\nreturn x;"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\na && (x = 2);\nreturn x;"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\nx ||= 2;\nreturn x;"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\nswitch (a) { case 1: x = 2; }\nreturn x;"), clean);
    EXPECT_EQ(dead_stores("let x = 1;\ntry { x = 2; run(); x = 3; }\ncatch { use(x); }\nuse(x);"),
              clean);
    EXPECT_EQ(dead_stores("let x = 1;\nconst g = () => x;\nx = 2;\ng();\nx = 3;"), clean);
    EXPECT_EQ(dead_stores("let x = null;\nx = 1;\nreturn x;"), clean);
    EXPECT_EQ(dead_stores("let last;\nfor (const k in a) { use(last); last = k; }"), clean);
    EXPECT_EQ(dead_stores("var x = 1;\nif (a) return x;\nx = 2;\nreturn x;"), clean);
}

TEST(UnreachableCode, TreatsImportsAndExportedFunctionsAsHoisted) {
    const auto result = analyze_source(
        "throw new Error();\nimport a from 'a';\nexport function g() { return a; }\n", "input.js");
    for (const auto& finding : result.findings) EXPECT_NE(finding.rule, "UNREACHABLE_CODE");
}

/// Lines of the redundant-computation findings. a, b and n are parameters.
Lines repeated(const std::string& body) {
    const auto result = analyze_source("export function f(a, b, n) {\n" + body + "\n}\n",
                                       "input.js");
    EXPECT_TRUE(result.rules_applied) << body;
    Lines lines;
    for (const auto& finding : result.findings) {
        if (finding.rule == "REDUNDANT_COMPUTATION") lines.push_back(finding.location.line);
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

TEST(RedundantComputation, FindsRepeatedExpressions) {
    // The function body starts on line 2.
    EXPECT_EQ(repeated("const x = a * b + n;\nconst y = a * b + n;\nreturn x + y;"), (Lines{3}));
    EXPECT_EQ(repeated("if (a * b * n > 10) return a * b * n;\nreturn 0;"), (Lines{2}));
    EXPECT_EQ(repeated("let t;\nif (n) { t = a * b + 1; } else { t = a * b + 1; }\n"
                       "return t + (a * b + 1);"),
              (Lines{4}));
    EXPECT_EQ(repeated("for (let i = 0; i < n; i++) {\nuse(a * b * n);\nuse(a * b * n);\n}"),
              (Lines{4}));
    EXPECT_EQ(repeated("const k = a * b * n;\nfor (;;) {\nuse(a * b * n);\nif (k) break;\n}"),
              (Lines{4}));
}

TEST(RedundantComputation, ReportsOnlyTheOutermostExpression) {
    const auto result = analyze_source(
        "export function f(a, b, n) {\nconst x = a * b * n + 1;\nconst y = a * b * n + 1;\n"
        "return x + y;\n}\n",
        "input.js");
    std::vector<std::string> found;
    for (const auto& finding : result.findings) {
        if (finding.rule == "REDUNDANT_COMPUTATION") found.push_back(finding.description);
    }
    EXPECT_EQ(found, (std::vector<std::string>{
                         "'a * b * n + 1' was already computed and nothing it uses has changed "
                         "(first on line 2)."}));
}

TEST(RedundantComputation, StopsWhenAnOperandChanges) {
    const Lines clean;
    EXPECT_EQ(repeated("const x = a * b * n;\na = 2;\nconst y = a * b * n;\nreturn x + y;"), clean);
    EXPECT_EQ(repeated("const x = a * b * n;\nn++;\nreturn x + a * b * n;"), clean);
    EXPECT_EQ(repeated("let x = n;\nx = x * 2 * a;\nconst y = x * 2 * a;\nreturn y;"), clean);
    EXPECT_EQ(repeated("const x = a * b * n;\ntry { a = 2; run(); } catch { use(a * b * n); }"),
              clean);
}

TEST(RedundantComputation, NeedsTheSameValueOnEveryPath) {
    const Lines clean;
    EXPECT_EQ(repeated("let x = 0;\nif (n) { x = a * b * n; }\nreturn x + a * b * n;"), clean);
    EXPECT_EQ(repeated("n && use(a * b * n);\nreturn a * b * n;"), clean);
    EXPECT_EQ(repeated("return 1;\nconst x = a * b * n;\nconst y = a * b * n;"), clean);
}

TEST(RedundantComputation, LeavesOutWhatItCannotProve) {
    const Lines clean;
    EXPECT_EQ(repeated("const x = a * b;\nconst y = a * b;\nreturn x + y;"), clean);  // Small.
    EXPECT_EQ(repeated("const x = a.b * n * 2;\nconst y = a.b * n * 2;\nreturn x + y;"), clean);
    EXPECT_EQ(repeated("const x = f(a) * n * 2;\nconst y = f(a) * n * 2;\nreturn x + y;"), clean);
    EXPECT_EQ(repeated("const g = () => a * b * n;\nreturn a * b * n + g();"), clean);
    EXPECT_EQ(repeated("class K { v = a * b * n; }\nreturn a * b * n;"), clean);
    EXPECT_EQ(repeated("const x = a * b * n;\n{ const a = 5; use(a * b * n); }\nreturn x;"), clean);
}

TEST(RedundantComputation, HandlesVeryLongExpressions) {
    std::string chain = "n";
    for (int i = 0; i < 50000; ++i) chain += " + n";
    // Only the first stretch of each sum is small enough to track.
    EXPECT_EQ(repeated("const x = " + chain + ";\nconst y = " + chain + ";"), (Lines{3}));
}

/// "line severity" of each uninitialized-variable finding. a and n are parameters.
Names uninitialized(const std::string& body, const std::string& name = "input.js") {
    const auto result = analyze_source("export function f(a, n) {\n" + body + "\n}\n", name);
    EXPECT_TRUE(result.rules_applied) << body;
    Names found;
    for (const auto& finding : result.findings) {
        if (finding.rule != "UNINITIALIZED_VARIABLE") continue;
        found.push_back(std::to_string(finding.location.line) + " " +
                        std::string(scars::analysis::to_string(finding.severity)));
    }
    std::sort(found.begin(), found.end());
    return found;
}

TEST(UninitializedVariable, FindsReadsBeforeDeclaration) {
    // The function body starts on line 2.
    EXPECT_EQ(uninitialized("use(x);\nlet x = 1;\nreturn x;"), (Names{"2 high"}));
    EXPECT_EQ(uninitialized("let x = x + 1;\nreturn x;"), (Names{"2 high"}));
    EXPECT_EQ(uninitialized("{ use(x); }\nlet x = 1;\nreturn x;"), (Names{"2 high"}));
    EXPECT_EQ(uninitialized("switch (a) {\ncase 1: let x = 1; break;\ncase 2: use(x);\n}"),
              (Names{"4 high"}));
}

TEST(UninitializedVariable, FindsValuesThatAreAlwaysUndefined) {
    EXPECT_EQ(uninitialized("let x;\nreturn x;"), (Names{"3 medium"}));
    EXPECT_EQ(uninitialized("use(y);\nvar y = 1;\nreturn y;"), (Names{"2 medium"}));
    EXPECT_EQ(uninitialized("let c;\nc += 1;\nreturn c;"), (Names{"3 medium"}));
}

TEST(UninitializedVariable, AllowsDefaultsThatReadEarlierNamesOfTheSamePattern) {
    // Found on real code: `const { tag = 'x', boundary = tag + '-' } = options` is valid.
    const Names clean;
    EXPECT_EQ(uninitialized("const { x = 1, y = x + 1 } = o;\nreturn y;"), clean);
    EXPECT_EQ(uninitialized("const { x, y = `${x}-t`, z = y } = o;\nreturn z;"), clean);
    EXPECT_EQ(uninitialized("const [x = 1, y = x] = o;\nreturn y;"), clean);
    EXPECT_EQ(uninitialized("const { p: { x = 1 }, y = x } = o;\nreturn y;"), clean);
}

TEST(UninitializedVariable, StillFindsRealErrorsInPatterns) {
    // A default that reads a name declared later in the pattern, or a pattern that reads
    // itself, really does throw.
    EXPECT_EQ(uninitialized("const { x = y, y = 1 } = o;\nreturn x;"), (Names{"2 high"}));
    EXPECT_EQ(uninitialized("const { x } = x;\nreturn x;"), (Names{"2 high"}));
    EXPECT_EQ(uninitialized("const { x = x } = o;\nreturn x;"), (Names{"2 high"}));
}

TEST(UninitializedVariable, IgnoresNamesUsedOnlyInTypes) {
    const Names clean;
    EXPECT_EQ(uninitialized("const p = make({ ref: {} as { c: typeof q } });\n"
                            "const q = make({});\nreturn [p, q];",
                            "input.ts"),
              clean);
}

TEST(UninitializedVariable, KeepsTypeOnlyUsesAsUsesForOtherRules) {
    // `typeof q` needs the declaration of q, so q is used and its value is not dead.
    const auto result = analyze_source(
        "export function f() {\n  const q = make({});\n  type T = typeof q;\n  return null as T;\n}\n",
        "input.ts");
    for (const auto& finding : result.findings) {
        EXPECT_NE(finding.rule, "DEAD_ASSIGNMENT");
        EXPECT_NE(finding.rule, "UNUSED_VARIABLE");
        EXPECT_NE(finding.rule, "UNINITIALIZED_VARIABLE");
    }
}

TEST(UninitializedVariable, WorksInEveryFunctionOfAFile) {
    const auto result = analyze_source(
        "export function a() { let x; return x; }\n"
        "export function b() { let y; return y; }\n"
        "export function c() { let z = 1; return z; }\n",
        "input.js");
    std::vector<std::uint32_t> lines;
    for (const auto& finding : result.findings) {
        if (finding.rule == "UNINITIALIZED_VARIABLE") lines.push_back(finding.location.line);
    }
    std::sort(lines.begin(), lines.end());
    EXPECT_EQ(lines, (std::vector<std::uint32_t>{1, 2}));
}

TEST(UninitializedVariable, ReportsEachVariableOnce) {
    EXPECT_EQ(uninitialized("let x;\nuse(x);\nuse(x);"), (Names{"3 medium"}));
}

TEST(UninitializedVariable, IgnoresReadsThatMayBeAssigned) {
    const Names clean;
    EXPECT_EQ(uninitialized("let x;\nif (a) { x = 1; }\nreturn x;"), clean);
    EXPECT_EQ(uninitialized("let x;\na && (x = 1);\nreturn x;"), clean);
    EXPECT_EQ(uninitialized("let x;\nif (a) x = 1; else x = 2;\nreturn x;"), clean);
    EXPECT_EQ(uninitialized("let x;\nswitch (a) { case 1: x = 1; break; default: x = 2; }\n"
                            "return x;"),
              clean);
    EXPECT_EQ(uninitialized("let x;\nwhile (true) { x = n; if (x) break; }\nreturn x;"), clean);
    EXPECT_EQ(uninitialized("let x;\nfor (let i = 0; i < n; i++) {\nif (i) use(x);\nx = i;\n}"),
              clean);
    EXPECT_EQ(uninitialized("var v = a;\nreturn v;"), clean);
    EXPECT_EQ(uninitialized("for (const k in a) use(k);"), clean);
}

TEST(UninitializedVariable, IgnoresWhatItCannotFollow) {
    const Names clean;
    EXPECT_EQ(uninitialized("const g = () => x;\nlet x = 1;\nreturn g();"), clean);  // Closure.
    EXPECT_EQ(uninitialized("return h();\nfunction h() { return 1; }"), clean);      // Hoisted.
    EXPECT_EQ(uninitialized("let x;\ntry { x = f(); } catch { }\nreturn x;"), clean);
    EXPECT_EQ(uninitialized("return 1;\nlet x;\nreturn x;"), clean);                 // Unreachable.
    // Top-level `var` in a script is a global that other scripts can set.
    const auto script = analyze_source("var g;\nuse(g);\n", "input.js");
    for (const auto& finding : script.findings) EXPECT_NE(finding.rule, "UNINITIALIZED_VARIABLE");
}

TEST(Complexity, CountsDecisionsPerFunction) {
    const auto result = analyze_source(
        "export function f(a, b) {\n"
        "  if (a && b) {}\n"                                  // 2
        "  for (;;) {} for (const k in a) {} while (a) {}\n"  // 3
        "  do {} while (a);\n"                                // 1
        "  switch (a) { case 1: case 2: break; default: }\n"  // 2
        "  try {} catch {}\n"                                 // 1
        "  a ||= b ?? (a ? 1 : 2);\n"                         // 3
        "  return () => { if (a) {} };\n"
        "}\n",
        "input.js");
    ASSERT_EQ(result.functions.size(), 2u);
    EXPECT_EQ(result.functions[0].name, "f");
    EXPECT_EQ(result.functions[0].complexity, 13u);
    EXPECT_EQ(result.functions[1].name, "(anonymous)");
    EXPECT_EQ(result.functions[1].complexity, 2u);
}

TEST(Complexity, ReportsFunctionsOverTheLimit) {
    std::string body;
    for (int i = 0; i < 10; ++i) body += "if (a) {}\n";
    const auto result = analyze_source("export const busy = (a) => {\n" + body + "};\n",
                                       "input.js");
    ASSERT_EQ(result.findings.size(), 1u);
    EXPECT_EQ(result.findings[0].rule, "HIGH_COMPLEXITY");
    EXPECT_NE(result.findings[0].description.find("'busy'"), std::string::npos);
}

}  // namespace
