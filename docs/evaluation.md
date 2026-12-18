# SCARS evaluation

> **Read this first.** The labels for the seeded files and every judgement of a real-repository finding in this document were made by **Claude, an AI assistant** (the same assistant that wrote much of SCARS), not by a person. No person has reviewed them. They are therefore **not** "manually verified" in the sense of NFR-018 and section 8.3 of the SRS. Before any number here is cited in a report or paper, a person should check a sample of the labels and judgements (`evaluation/seeded/`, `evaluation/judgements.json`, `evaluation/adjudication.json`) and correct them; the scripts then recompute the tables and counts; the explanatory sentences around them should be re-read after a correction.

Generated 2026-12-18 by `evaluation/make_report.py`. Tool: SCARS 0.1.0, commit `82eca0c` (with uncommitted changes). Machine: Intel(R) Core(TM) Ultra 7 155H, 31.5 GiB, Windows-11-10.0.26300-SP0; g++.exe (Rev7, Built by MSYS2 project) 16.2.0, Release build.

## 1. RQ1 — How accurately are the selected issues found?

Three different measurements, because each has a different weakness.

### 1.1 Labeled seeded files

`evaluation/seeded/` holds 14 files (JavaScript, JSX and TypeScript) written to contain known defects, together with correct code that resembles them. Each defect is marked by a `// @expect RULE` comment on its line; 50 labels in all. The files and labels were committed in `6b8009a`, before SCARS was run on them. While the files were still being written, and before the first run, three things changed: one label was removed (the `fs` import in `modules_cjs.js`), one label was changed to a different rule (`validator.ts`, from UNINITIALIZED_VARIABLE to UNUSED_VARIABLE), and one file was edited so that its label would hold (a `console.log` added in `inventory.js` so that the assignment is really dead). The file `evaluation/seeded/LABELING.md` gives the definition used for each rule. A finding counts only if file, line and rule all match.

**Against the labels as first written**

| Rule | TP | FP | FN | Precision | Recall | F1 |
|---|---|---|---|---|---|---|
| UNUSED_VARIABLE | 13 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| UNUSED_IMPORT | 6 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| UNREACHABLE_CODE | 6 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| DEAD_ASSIGNMENT | 7 | 1 | 0 | 0.88 | 1.00 | 0.93 |
| REDUNDANT_COMPUTATION | 3 | 0 | 1 | 1.00 | 0.75 | 0.86 |
| UNINITIALIZED_VARIABLE | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| HIGH_COMPLEXITY | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| RECURSIVE_FUNCTION | 6 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| ALL | 49 | 1 | 1 | 0.98 | 0.98 | 0.98 |

**After correcting label mistakes found during review**

| Rule | TP | FP | FN | Precision | Recall | F1 |
|---|---|---|---|---|---|---|
| UNUSED_VARIABLE | 13 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| UNUSED_IMPORT | 6 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| UNREACHABLE_CODE | 6 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| DEAD_ASSIGNMENT | 8 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| REDUNDANT_COMPUTATION | 3 | 0 | 1 | 1.00 | 0.75 | 0.86 |
| UNINITIALIZED_VARIABLE | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| HIGH_COMPLEXITY | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| RECURSIVE_FUNCTION | 6 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| ALL | 50 | 0 | 1 | 1.00 | 0.98 | 0.99 |

Disagreements between a label and the tool, and who was wrong (labels in the files were never edited to fit the output):

- `legacy_script.js:9` DEAD_ASSIGNMENT — **the label was wrong.** The only read of 'second' is on line 8, before the assignment, so the value 2 can never be read. By the definition in LABELING.md this is a dead assignment; the labeler overlooked that the TDZ defect also makes the later assignment dead. Judgement call: it is a consequence of the labeled defect, so a reader could also call it noise.
- `analytics.js:32` REDUNDANT_COMPUTATION — **the tool was wrong.** 'cfg.width * cfg.height * 2' is computed twice with no write in between, so the label is right. SCARS only reasons about plain variables, since a property read can be changed by any call or alias. This was a deliberately labeled known gap (see LABELING.md).

The score is very high, and that is a warning more than a result: the assistant that wrote these files also designed the rules, so they share blind spots. The real repositories below turned up 4 false positives that no seeded file contained (see section 4).

### 1.2 Recall on injected defects in real code

For each of five rules, a defect of that kind was inserted at the top of 40 randomly chosen functions from express, axios and chalk (fixed seed 20240607, 72 candidate files). A defect counts as found when the mutated copy has a finding of that rule on the expected line.

| Injected defect | Found | Unrelated new findings | Files with syntax errors |
|---|---|---|---|
| UNUSED_VARIABLE | 40/40 (100%, 95% CI 91%–100%) | 0 | 0 |
| UNREACHABLE_CODE | 40/40 (100%, 95% CI 91%–100%) | 0 | 0 |
| DEAD_ASSIGNMENT | 40/40 (100%, 95% CI 91%–100%) | 0 | 0 |
| REDUNDANT_COMPUTATION | 40/40 (100%, 95% CI 91%–100%) | 0 | 0 |
| UNINITIALIZED_VARIABLE | 40/40 (100%, 95% CI 91%–100%) | 0 | 0 |

The injected defects are short and obvious by construction, so this shows that the rules still work in the middle of real, large functions. It says nothing about subtle defects. HIGH_COMPLEXITY and RECURSIVE_FUNCTION were not injected.

### 1.3 Precision on findings in real repositories

SCARS was run on four public repositories pinned by commit (table in section 2.1). All findings of the rarer rules were judged, and 25 of the 57 UNUSED_VARIABLE findings (fixed seed 20240607). HIGH_COMPLEXITY and RECURSIVE_FUNCTION were **not** judged: whether a function exceeds ten decision points or calls itself is a counted fact, not an opinion about intent. For each judged finding two questions were answered by reading the code: is it *correct* (a real instance of the rule's definition) and is it *actionable* (would a maintainer plausibly change the code)? The reason for each is in `evaluation/judgements.json`.

**As first run** (before the fix in section 4):

| Rule | Judged | Correct | Actionable |
|---|---|---|---|
| UNUSED_VARIABLE | 25 | 25/25 (100%, 95% CI 87%–100%) | 2 yes, 0 marginal |
| UNUSED_IMPORT | 1 | 1/1 (100%, 95% CI 21%–100%) | 1 yes, 0 marginal |
| UNREACHABLE_CODE | 1 | 1/1 (100%, 95% CI 21%–100%) | 0 yes, 1 marginal |
| DEAD_ASSIGNMENT | 5 | 5/5 (100%, 95% CI 57%–100%) | 0 yes, 3 marginal |
| REDUNDANT_COMPUTATION | 2 | 2/2 (100%, 95% CI 34%–100%) | 0 yes, 1 marginal |
| UNINITIALIZED_VARIABLE | 5 | 1/5 (20%, 95% CI 4%–62%) | 1 yes, 0 marginal |
| **all judged** | 39 | 35/39 (90%, 95% CI 76%–96%) | 4 yes, 5 marginal |

**After the fix** (the four false positives no longer appear; the other judgements are unchanged). This is not a fresh measurement: the sample was drawn before the fix and the fix was written from these very findings, so the improvement is expected and does not show how the tool does on code it has not been tuned on:

| Rule | Judged | Correct | Actionable |
|---|---|---|---|
| UNUSED_VARIABLE | 25 | 25/25 (100%, 95% CI 87%–100%) | 2 yes, 0 marginal |
| UNUSED_IMPORT | 1 | 1/1 (100%, 95% CI 21%–100%) | 1 yes, 0 marginal |
| UNREACHABLE_CODE | 1 | 1/1 (100%, 95% CI 21%–100%) | 0 yes, 1 marginal |
| DEAD_ASSIGNMENT | 5 | 5/5 (100%, 95% CI 57%–100%) | 0 yes, 3 marginal |
| REDUNDANT_COMPUTATION | 2 | 2/2 (100%, 95% CI 34%–100%) | 0 yes, 1 marginal |
| UNINITIALIZED_VARIABLE | 1 | 1/1 (100%, 95% CI 21%–100%) | 1 yes, 0 marginal |
| **all judged** | 35 | 35/35 (100%, 95% CI 90%–100%) | 4 yes, 5 marginal |

Limits of this measurement: the UNUSED_VARIABLE sample is clustered — 21 of its 25 items sit in 3 type-test files whose variables exist only so the compiler can check them. They are correct under the rule's definition and not actionable, so a high "correct" figure and a low "actionable" one are both true. Because the items are not independent, the confidence intervals above are too narrow. Rates for the other rules rest on one to a dozen findings each. Recall on real code was **not measured**: nothing lists the defects that exist in these repositories.

## 2. RQ2 — What does analysis cost?

### 2.1 Real repositories

Median of 3 runs after one warm-up run, on the machine above. Times are SCARS's own stage timings in milliseconds.

| Repository | Commit | Files | Lines | Functions | CFG nodes / edges | Call graph nodes / edges | Read | Parse | Graph | Analysis | Total | Peak MiB |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| chalk | 96a79b9fd8 | 20 | 2,240 | 135 | 473 / 398 | 140 / 61 | 2 | 10 | 5 | 11 | 31 | 9 |
| express | 43fca52d28 | 142 | 22,046 | 3,205 | 7,513 / 4,547 | 3,212 / 352 | 12 | 82 | 45 | 138 | 292 | 13 |
| axios | d0b4227ce7 | 290 | 55,512 | 5,666 | 16,681 / 12,633 | 5,682 / 2,679 | 26 | 261 | 121 | 350 | 804 | 23 |
| vue-core | c4718f17f1 | 529 | 175,580 | 14,760 | 43,430 / 33,810 | 14,810 / 14,229 | 49 | 706 | 544 | 914 | 2302 | 34 |

"Lines" counts every line of JavaScript/TypeScript files under the folder and may differ slightly from the files SCARS analyzes. "Read" includes reading from disk and is the stage most affected by whether the operating system has the files cached. "AST construction" (SRS 8.4) is part of the Parse figure; the tree is built while parsing and not timed separately. "Graph" covers the semantic model, control-flow graphs and call summaries together with call-graph linking.

### 2.2 Generated projects of growing size

Twenty files per project, from 500 to 8,000 functions (`benchmarks/scaling.py`). Cold means no cache; warm means the per-file cache of unchanged files is used.

| Functions | Source KiB | Cold total ms | Warm-cache total ms | Peak MiB |
|---|---|---|---|---|
| 500 | 135 | 112 | 9 | 9.5 |
| 1,000 | 270 | 201 | 14 | 10.7 |
| 2,000 | 541 | 418 | 26 | 13.1 |
| 4,000 | 1088 | 828 | 43 | 17.6 |
| 8,000 | 2182 | 1726 | 89 | 26.3 |

Fitted scaling exponent for time: **0.99** (1.0 is linear); for memory: **0.37** (memory grows more slowly than the input because a fixed base is spread over the smaller sizes). Real code is less regular than generated code, so these exponents describe the generator's shape of input; the table above is the better guide to real cost. A faster-than-linear growth that scaling tests found earlier (in the reaching-definitions pass and the redundant-computation rule) was fixed before these runs.

## 3. RQ3 — How effective are conventional techniques?

### 3.1 Findings per repository

| Repository | Unused<br>Variable | Unused<br>Import | Unreachable<br>Code | Dead<br>Assignment | Redundant<br>Computation | Uninitialized<br>Variable | High<br>Complexity | Recursive<br>Function | Total |
|---|---|---|---|---|---|---|---|---|---|
| chalk | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 1 |
| express | 0 | 0 | 0 | 0 | 0 | 0 | 3 | 0 | 3 |
| axios | 52 | 1 | 0 | 0 | 2 | 0 | 43 | 5 | 103 |
| vue-core | 5 | 0 | 1 | 5 | 0 | 1 | 242 | 88 | 342 |

Most findings are HIGH_COMPLEXITY and RECURSIVE_FUNCTION, which are measurements. The correctness-oriented rules produce few findings on mature, well-reviewed projects: that is what one would expect, and it also means precision on them rests on small numbers.

### 3.2 Comparison with ESLint's built-in rules on the labeled files

ESLint 9.39.5 (built-in rules only, no plugins, no preset) was run on the JavaScript and JSX seeded files, scored against the same corrected labels, with two configurations: its defaults, and `no-unused-vars` set to match `LABELING.md` (`evaluation/baseline/eslint.tuned.config.mjs`, written after seeing the default output on these files, so it flatters ESLint a little). ESLint reports one unused-name finding per name, as SCARS does. ESLint has no rule for redundant computation or recursion, and it needs a plugin to read TypeScript, so those are left out for both tools.

| Rule group | Tool | TP | FP | FN | Precision | Recall | F1 |
|---|---|---|---|---|---|---|---|
| unused names | SCARS | 13 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| unused names | ESLint, defaults | 13 | 12 | 0 | 0.52 | 1.00 | 0.68 |
| unused names | ESLint, tuned | 13 | 1 | 0 | 0.93 | 1.00 | 0.96 |
| unreachable code | SCARS | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| unreachable code | ESLint, defaults | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| unreachable code | ESLint, tuned | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| dead assignment | SCARS | 7 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| dead assignment | ESLint, defaults | 7 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| dead assignment | ESLint, tuned | 7 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| uninitialized variable | SCARS | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| uninitialized variable | ESLint, defaults | 2 | 0 | 2 | 1.00 | 0.50 | 0.67 |
| uninitialized variable | ESLint, tuned | 2 | 0 | 2 | 1.00 | 0.50 | 0.67 |
| high complexity | SCARS | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| high complexity | ESLint, defaults | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |
| high complexity | ESLint, tuned | 4 | 0 | 0 | 1.00 | 1.00 | 1.00 |

How to read it: with its defaults ESLint reports 12 "unused" names that carry no label: 2 in `clean_patterns.js`, 9 in `legacy_script.js`, 1 in `ui_list.jsx`. These are mostly a difference in what counts, not plain errors. In `legacy_script.js` they are top-level functions of a script-style file, which SCARS leaves alone because a script's functions may be called from elsewhere; in `clean_patterns.js` they are a caught error and a rest-sibling that SCARS's definition excludes; in `ui_list.jsx` it is a component used only in JSX, which ESLint cannot see without its React plugin. The tuned configuration removes all of them except 1 (ui_list.jsx:2, the JSX case, which needs the plugin). Against the labels they all count as false positives, which is a statement about this label set and ESLint's setup, not about ESLint in general. The recall gap on the uninitialized-variable group is real for the two cases involved (a read that is always `undefined`, which `no-use-before-define` does not look for) and does not depend on configuration. The seeded files are small, so these tables show differences in behaviour, not a ranking.

### 3.3 Optimization opportunities on real code

RQ3 asks about optimization opportunities. The only rule aimed at one is REDUNDANT_COMPUTATION, and it produced 2 findings across 23,766 functions in the four repositories. Of the 2 judged, 2 were correct and 0 were clearly worth changing (1 marginal). HIGH_COMPLEXITY and RECURSIVE_FUNCTION are measurements of structure, not opportunities, and no performance was measured before or after any change. So on this evidence conventional static analysis found very few optimization opportunities in these projects, and none with a demonstrated benefit; this is one rule on four projects, not a general answer to RQ3.

## 4. Problems found in SCARS by this evaluation

1. **UNINITIALIZED_VARIABLE false positives (fixed).** 4 of the 5 findings of this rule on real code were wrong: default values in a destructuring pattern that read an earlier name of the same pattern (`const { tag = 'x', boundary = tag + '-' } = options`; axios and Vue), and a `typeof x` inside a type, which is erased at run time (Vue). No seeded file contained these shapes. Fixed on the branch `feature/fix-uninitialized-false-positives`, with regression tests, including tests that reads of *later* names, and of a name inside its own default, are still reported. The fix removed exactly these four findings from the corpus and added none.

2. **Two Vue files report syntax errors (not fixed).** `packages/compiler-sfc/src/parse.ts` (an `import('...').Type` type expression after `?:`) and `packages/runtime-dom/src/jsx.ts` (lines 1028–1029, inside a long interface; the exact cause was not isolated, and `in?: string` on its own parses). Both files come from a project that compiles them, so they are valid TypeScript; the grammar version bundled with SCARS does not accept them. SCARS skips the semantic rules for such files and says so, as designed, but findings in those two files are missing.

## 5. Threats to validity

- **Labeler is not independent.** The same assistant designed the rules, wrote the seeded files and labeled them, and judged the real-repository findings. Shared blind spots are likely, and the high seeded scores should be read with that in mind. A person should review the labels and judgements.
- **Small and uneven samples.** Seeded files hold 50 labels in total; several rules have fewer than ten. Real-repository precision for most rules rests on a handful of findings, and the UNUSED_VARIABLE sample is clustered in a few files.
- **"Correct" is not "useful".** A finding can match the definition and still be intended (type-test files, garbage-collection tests). Both are reported, and the second is a judgement about what maintainers would do, not something observed.
- **No recall on real code.** Injected defects measure easy cases; subtle defects and defects in unusual code are not measured.
- **Four repositories, popular and well maintained.** They are mostly JavaScript, with one TypeScript project; results may not carry over to less polished or differently styled code, to frameworks that use other file types (Vue single-file components are not analyzed), or to very large monorepos.
- **The tool changed during the evaluation.** One bug was found by judging findings and fixed; both sets of numbers are shown. Rules that were not examined as closely may have similar problems.
- **Comparison with ESLint depends on configuration and on definitions.** Different defaults (unused parameters, caught errors, script-style globals) change its numbers. Only five rule groups and only JavaScript were compared.
- **Timings.** One machine, a warm disk cache after the first run, a build with a single compiler. The two operating systems and the MSVC build were not measured. Peak memory is the process's peak working set.
- **Not covered.** The recommendation quality and optimization effectiveness rows of the SRS metrics table, and RQ4 (reinforcement learning), were out of scope and remain unanswered.

## 6. How to reproduce

```powershell
cmake --preset windows-gcc; cmake --build --preset windows-gcc
python -I evaluation\fetch_corpus.py          # downloads the pinned repositories (git only)
cd evaluation\baseline; npm ci --ignore-scripts; cd ..\..   # optional, for ESLint (uses package-lock.json)
python -I evaluation\make_report.py build\windows-gcc\apps\scars\scars.exe
```

`corpus.json` pins each repository by commit. Downloaded code is only read by SCARS (and by ESLint for the seeded files); it is never built or run. The corpus and ESLint's `node_modules` are git-ignored.
