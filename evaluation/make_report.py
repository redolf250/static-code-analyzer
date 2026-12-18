"""Runs the whole evaluation and writes docs/evaluation.md.

Every table and every count quoted in the text comes from running the other scripts in this
folder. The explanations around them (why a difference exists, what a limit means) are written
text: after correcting a label or judgement, re-read them.

usage: python -I make_report.py <scars.exe> [--runs N]
Needs: the corpus (fetch_corpus.py), and for the ESLint section node + npm install in baseline/.
"""
import argparse
import collections
import datetime
import json
import math
import pathlib
import platform
import statistics
import subprocess
import sys
import tempfile

here = pathlib.Path(__file__).resolve().parent
root = here.parent
work = here / "work"
work.mkdir(exist_ok=True)
PY = [sys.executable, "-I"]
RULES = ["UNUSED_VARIABLE", "UNUSED_IMPORT", "UNREACHABLE_CODE", "DEAD_ASSIGNMENT",
         "REDUNDANT_COMPUTATION", "UNINITIALIZED_VARIABLE", "HIGH_COMPLEXITY", "RECURSIVE_FUNCTION"]


def run(*cmd, **kw):
    done = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, encoding="utf-8", **kw)
    if done.returncode not in (0, 1):
        sys.exit(f"failed: {cmd}\n{done.stdout}\n{done.stderr}")
    return done


def pct(v):
    return "n/a" if v is None else f"{100 * v:.0f}%"


def two(v):
    return "n/a" if v is None else f"{v:.2f}"


def wilson(k, n, z=1.96):
    if n == 0:
        return (0.0, 1.0)
    p = k / n
    d = 1 + z * z / n
    c = (p + z * z / (2 * n)) / d
    h = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / d
    return (max(0.0, c - h), min(1.0, c + h))


def interval(k, n):
    lo, hi = wilson(k, n)
    return f"{k}/{n} ({pct(k / n if n else None)}, 95% CI {pct(lo)}–{pct(hi)})"


def table(header, rows):
    out = ["| " + " | ".join(header) + " |", "|" + "|".join("---" for _ in header) + "|"]
    out += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(out)


def lines_of_code(folder):
    total = 0
    for path in folder.rglob("*"):
        if path.suffix in {".js", ".jsx", ".mjs", ".cjs", ".ts", ".tsx", ".mts", ".cts"} and not {"node_modules", ".git"} & set(path.parts):
            try:
                total += sum(1 for _ in path.open("rb"))
            except OSError:
                pass
    return total


def analyze_repo(exe, repo, runs):
    folder = here / "corpus" / repo["name"]
    out = work / f"{repo['name']}.json"
    reports = []
    for attempt in range(runs + 1):  # the first run only warms the disk cache
        run(exe, "analyze", folder, "--format", "json", "--output", out)
        reports.append(json.loads(out.read_text(encoding="utf-8")))
    timed = reports[1:]
    middle = sorted(timed, key=lambda r: r["timings_ms"]["total"])[len(timed) // 2]
    return middle, timed[-1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe")
    parser.add_argument("--runs", type=int, default=3)
    args = parser.parse_args()
    exe = pathlib.Path(args.exe).resolve()

    commit = run("git", "rev-parse", "--short", "HEAD", cwd=root).stdout.strip()
    dirty = bool(run("git", "status", "--porcelain", "--", "src", "include", "apps", "evaluation", cwd=root).stdout.strip())
    label_commit = run("git", "log", "--diff-filter=A", "--format=%h", "--", "evaluation/seeded/orders.js", cwd=root).stdout.strip().splitlines()[-1]
    manifest = json.loads((here / "corpus.json").read_text(encoding="utf-8"))
    eslint_version = json.loads((here / "baseline" / "package.json").read_text(encoding="utf-8"))["devDependencies"]["eslint"]

    # 1. Seeded files.
    seeded_json = work / "seeded.json"
    run(*PY, here / "seeded_eval.py", exe, "--output", seeded_json)
    seeded = json.loads(seeded_json.read_text(encoding="utf-8"))
    adjudication = json.loads((here / "adjudication.json").read_text(encoding="utf-8"))

    # 2. Injected defects.
    mutation_json = work / "mutation.json"
    run(*PY, here / "mutation_eval.py", exe, "--output", mutation_json)
    mutation = json.loads(mutation_json.read_text(encoding="utf-8"))

    # 3. Real repositories: findings, size and time.
    repos, stats = [], {}
    for repo in manifest["repositories"]:
        report, _ = analyze_repo(exe, repo, args.runs)
        repos.append((repo, report))
        stats[repo["name"]] = report
    version = "SCARS " + str(repos[0][1]["tool_version"])
    run(*PY, here / "sample_findings.py")  # refreshes work/sample.json (not used for judgements)
    sample_info = json.loads((work / "sample.json").read_text(encoding="utf-8"))
    judged = json.loads((here / "judgements.json").read_text(encoding="utf-8"))["judgements"]
    current = {(r["name"], f["file"], f["line"], f["rule"], f["description"]) for r, rep in repos for f in rep["findings"]}
    for j in judged:
        j["still_reported"] = (j["repo"], j["file"], j["line"], j["rule"], j["description"]) in current

    # 4. ESLint.
    baseline_json = work / "baseline.json"
    have_baseline = (here / "baseline" / "node_modules" / "eslint").exists()
    if have_baseline:
        run(*PY, here / "baseline_eval.py", exe, "--output", baseline_json)
        baseline = json.loads(baseline_json.read_text(encoding="utf-8"))

    # 5. Scaling on generated projects.
    scaling_json = work / "scaling.json"
    run(*PY, root / "benchmarks" / "scaling.py", exe, "--runs", str(args.runs), "--output", scaling_json)
    scaling = json.loads(scaling_json.read_text(encoding="utf-8"))

    md = []
    w = md.append
    w("# SCARS evaluation\n")
    w("> **Read this first.** The labels for the seeded files and every judgement of a real-repository "
      "finding in this document were made by **Claude, an AI assistant** (the same assistant that wrote "
      "much of SCARS), not by a person. No person has reviewed them. They are therefore **not** "
      "\"manually verified\" in the sense of NFR-018 and section 8.3 of the SRS. Before any number here is "
      "cited in a report or paper, a person should check a sample of the labels and judgements "
      "(`evaluation/seeded/`, `evaluation/judgements.json`, `evaluation/adjudication.json`) and correct "
      "them; the scripts then recompute the tables and counts; the explanatory sentences around them should be re-read after a correction.\n")
    w(f"Generated {datetime.datetime.now(datetime.timezone.utc):%Y-%m-%d} by `evaluation/make_report.py`. "
      f"Tool: {version}, commit `{commit}`{' (with uncommitted changes)' if dirty else ''}. "
      f"Machine: {scaling['machine']['cpu']}, {scaling['machine']['memory_gib']} GiB, {scaling['machine']['os']}; "
      f"{scaling['build']['compiler_version']}, {scaling['build']['build_type']} build.\n")

    # RQ1
    w("## 1. RQ1 — How accurately are the selected issues found?\n")
    w("Three different measurements, because each has a different weakness.\n")
    w("### 1.1 Labeled seeded files\n")
    w(f"`evaluation/seeded/` holds {seeded['files']} files (JavaScript, JSX and TypeScript) written to contain known "
      f"defects, together with correct code that resembles them. Each defect is marked by a `// @expect RULE` "
      f"comment on its line; {seeded['labels']} labels in all. The files and labels were committed in `{label_commit}`, "
      f"before SCARS was run on them. While the files were still being written, and before the first run, three things changed: "
      f"one label was removed (the `fs` import in `modules_cjs.js`), one label was changed to a different rule "
      f"(`validator.ts`, from UNINITIALIZED_VARIABLE to UNUSED_VARIABLE), and one file was edited so that its label would hold "
      f"(a `console.log` added in `inventory.js` so that the assignment is really dead). The file `evaluation/seeded/LABELING.md` gives the definition used for "
      f"each rule. A finding counts only if file, line and rule all match.\n")
    for name, title in (("original_labels", "Against the labels as first written"), ("corrected_labels", "After correcting label mistakes found during review")):
        w(f"**{title}**\n")
        rows = []
        for rule in RULES + ["ALL"]:
            r = seeded[name][rule]
            rows.append((rule, r["tp"], r["fp"], r["fn"], two(r["precision"]), two(r["recall"]), two(r["f1"])))
        w(table(["Rule", "TP", "FP", "FN", "Precision", "Recall", "F1"], rows) + "\n")
    w("Disagreements between a label and the tool, and who was wrong (labels in the files were never edited to fit the output):\n")
    for a in adjudication:
        who = "the tool" if a["verdict"] == "tool_wrong" else "the label"
        w(f"- `{a['file']}:{a['line']}` {a['rule']} — **{who} was wrong.** {a['reason']}")
    wrong_real = [j for j in judged if j["correct"] == "no"]
    w("\nThe score is very high, and that is a warning more than a result: the assistant that wrote these "
      "files also designed the rules, so they share blind spots. The real repositories below turned up "
      f"{len(wrong_real)} false positives that no seeded file contained (see section 4).\n")

    w("### 1.2 Recall on injected defects in real code\n")
    w(f"For each of five rules, a defect of that kind was inserted at the top of {mutation['operators']['UNUSED_VARIABLE']['sampled']} "
      f"randomly chosen functions from express, axios and chalk (fixed seed {mutation['seed']}, {mutation['candidate_files']} candidate "
      f"files). A defect counts as found when the mutated copy has a finding of that rule on the expected line.\n")
    rows = []
    for rule, m in mutation["operators"].items():
        rows.append((rule, interval(m["detected"], m["sampled"]), m["other_new_findings_count"], m["files_with_syntax_errors_after_mutation"]))
    w(table(["Injected defect", "Found", "Unrelated new findings", "Files with syntax errors"], rows) + "\n")
    w("The injected defects are short and obvious by construction, so this shows that the rules still work in the "
      "middle of real, large functions. It says nothing about subtle defects. HIGH_COMPLEXITY and RECURSIVE_FUNCTION "
      "were not injected.\n")

    w("### 1.3 Precision on findings in real repositories\n")
    w("SCARS was run on four public repositories pinned by commit (table in section 2.1). All findings of the "
      f"rarer rules were judged, and {sum(1 for j in judged if j['rule'] == 'UNUSED_VARIABLE')} of the {sample_info['population_unused_variable']} UNUSED_VARIABLE findings (fixed seed {sample_info['seed']}). HIGH_COMPLEXITY and "
      "RECURSIVE_FUNCTION were **not** judged: whether a function exceeds ten decision points or calls itself is "
      "a counted fact, not an opinion about intent. For each judged finding two questions were answered by reading "
      "the code: is it *correct* (a real instance of the rule's definition) and is it *actionable* (would a "
      "maintainer plausibly change the code)? The reason for each is in `evaluation/judgements.json`.\n")
    by_rule = collections.defaultdict(list)
    for j in judged:
        by_rule[j["rule"]].append(j)

    def block(items, label):
        rows = []
        total_c = total_a = total_m = 0
        for rule in RULES:
            xs = by_rule.get(rule, [])
            xs = [x for x in xs if label == "before" or x["still_reported"]]
            if not xs:
                continue
            c = sum(x["correct"] == "yes" for x in xs)
            a = sum(x["correct"] == "yes" and x["actionable"] == "yes" for x in xs)
            m = sum(x["correct"] == "yes" and x["actionable"] == "marginal" for x in xs)
            total_c += c; total_a += a; total_m += m
            rows.append((rule, len(xs), interval(c, len(xs)), f"{a} yes, {m} marginal"))
        n = sum(r[1] for r in rows)
        rows.append(("**all judged**", n, interval(total_c, n), f"{total_a} yes, {total_m} marginal"))
        return table(["Rule", "Judged", "Correct", "Actionable"], rows)
    w("**As first run** (before the fix in section 4):\n")
    w(block(judged, "before") + "\n")
    w("**After the fix** (the four false positives no longer appear; the other judgements are unchanged). "
      "This is not a fresh measurement: the sample was drawn before the fix and the fix was written from these very findings, "
      "so the improvement is expected and does not show how the tool does on code it has not been tuned on:\n")
    w(block(judged, "after") + "\n")
    clusters = collections.Counter(j["file"] for j in judged if j["rule"] == "UNUSED_VARIABLE")
    w(f"Limits of this measurement: the UNUSED_VARIABLE sample is clustered — {sum(c for c in clusters.values() if c > 2)} of its "
      f"{sum(clusters.values())} items sit in {sum(1 for c in clusters.values() if c > 2)} type-test files whose variables exist only "
      "so the compiler can check them. They are correct under the rule's definition and not actionable, so a "
      "high \"correct\" figure and a low \"actionable\" one are both true. Because the items are not independent, the "
      "confidence intervals above are too narrow. Rates for the other rules rest on one to a dozen findings each. "
      "Recall on real code was **not measured**: nothing lists the defects that exist in these repositories.\n")

    w("## 3. RQ3 — How effective are conventional techniques?\n")
    w("### 3.1 Findings per repository\n")
    rows = []
    for repo, rep in repos:
        c = collections.Counter(f["rule"] for f in rep["findings"])
        rows.append([repo["name"]] + [c.get(r, 0) for r in RULES] + [rep["findings_count"]])
    w(table(["Repository"] + [r.replace("_", " ").title().replace(" ", "<br>") for r in RULES] + ["Total"], rows) + "\n")
    w("Most findings are HIGH_COMPLEXITY and RECURSIVE_FUNCTION, which are measurements. The correctness-oriented "
      "rules produce few findings on mature, well-reviewed projects: that is what one would expect, and it also means "
      "precision on them rests on small numbers.\n")
    w("### 3.2 Comparison with ESLint's built-in rules on the labeled files\n")
    if have_baseline:
        w(f"ESLint {eslint_version} (built-in rules only, no plugins, no preset) was run on the JavaScript and JSX seeded files, "
          "scored against the same corrected labels, with two configurations: its defaults, and `no-unused-vars` set to match "
          "`LABELING.md` (`evaluation/baseline/eslint.tuned.config.mjs`, written after seeing the default output on these files, so it flatters ESLint a little). "
          "ESLint reports one unused-name finding per name, as SCARS does. ESLint has no rule for redundant computation or recursion, and it needs a "
          "plugin to read TypeScript, so those are left out for both tools.\n")
        rows = []
        for group, g in baseline["groups"].items():
            for tool, label in (("scars", "SCARS"), ("eslint", "ESLint, defaults"), ("eslint_tuned", "ESLint, tuned")):
                r = g[tool]
                rows.append((group, label, r["tp"], r["fp"], r["fn"], two(r["precision"]), two(r["recall"]), two(r["f1"])))
        w(table(["Rule group", "Tool", "TP", "FP", "FN", "Precision", "Recall", "F1"], rows) + "\n")
        extra = baseline["groups"]["unused names"]["eslint_only_lines"]
        left = baseline["groups"]["unused names"]["eslint_tuned_only_lines"]
        per_file = collections.Counter(x.split(":")[0] for x in extra)
        w(f"How to read it: with its defaults ESLint reports {len(extra)} \"unused\" names that carry no label: "
          + ", ".join(f"{n} in `{f}`" for f, n in sorted(per_file.items()))
          + ". These are mostly a difference in what counts, not plain errors. In `legacy_script.js` they are top-level functions of a script-style "
          "file, which SCARS leaves alone because a script's functions may be called from elsewhere; in `clean_patterns.js` they are a caught error and a "
          "rest-sibling that SCARS's definition excludes; in `ui_list.jsx` it is a component used only in JSX, which ESLint cannot see without its React plugin. "
          f"The tuned configuration removes all of them except {len(left)} ({', '.join(left)}, the JSX case, which needs the plugin). "
          "Against the labels they all count as false positives, which is a statement about this label set and ESLint's setup, not about ESLint in general. "
          "The recall gap on the uninitialized-variable group is real for the two cases involved (a read that is always `undefined`, "
          "which `no-use-before-define` does not look for) and does not depend on configuration. The seeded files are small, so these tables show differences in "
          "behaviour, not a ranking.\n")
    else:
        w("Not run: ESLint is not installed (`npm install --ignore-scripts` in `evaluation/baseline/`).\n")

    redundant = [j for j in judged if j["rule"] == "REDUNDANT_COMPUTATION"]
    functions_total = sum(rep["functions_identified"] for _, rep in repos)
    redundant_total = sum(1 for _, rep in repos for f in rep["findings"] if f["rule"] == "REDUNDANT_COMPUTATION")
    w("### 3.3 Optimization opportunities on real code\n")
    w(f"RQ3 asks about optimization opportunities. The only rule aimed at one is REDUNDANT_COMPUTATION, and it produced "
      f"{redundant_total} findings across {functions_total:,} functions in the four repositories. "
      f"Of the {len(redundant)} judged, {sum(j['correct'] == 'yes' for j in redundant)} were correct and "
      f"{sum(j['actionable'] == 'yes' for j in redundant)} were clearly worth changing "
      f"({sum(j['actionable'] == 'marginal' for j in redundant)} marginal). HIGH_COMPLEXITY and RECURSIVE_FUNCTION are measurements of structure, not "
      "opportunities, and no performance was measured before or after any change. So on this evidence conventional static analysis found "
      "very few optimization opportunities in these projects, and none with a demonstrated benefit; this is one rule on four projects, "
      "not a general answer to RQ3.\n")

    # RQ2
    w("## 2. RQ2 — What does analysis cost?\n")
    w("### 2.1 Real repositories\n")
    w(f"Median of {args.runs} runs after one warm-up run, on the machine above. Times are SCARS's own stage timings in milliseconds.\n")
    rows = []
    for repo, rep in repos:
        t = rep["timings_ms"]
        rows.append((repo["name"], repo["commit"][:10], rep["files_analyzed"], f"{lines_of_code(here / 'corpus' / repo['name']):,}",
                     f"{rep['functions_identified']:,}", f"{rep['cfg_nodes']:,} / {rep['cfg_edges']:,}",
                     f"{rep['call_graph_nodes']:,} / {rep['call_graph_edges']:,}",
                     f"{t['read']:.0f}", f"{t['parse']:.0f}", f"{t['graph']:.0f}", f"{t['analysis']:.0f}", f"{t['total']:.0f}",
                     f"{rep['resources']['peak_memory_bytes'] / 2**20:.0f}"))
    w(table(["Repository", "Commit", "Files", "Lines", "Functions", "CFG nodes / edges", "Call graph nodes / edges",
             "Read", "Parse", "Graph", "Analysis", "Total", "Peak MiB"], rows) + "\n")
    w("\"Lines\" counts every line of JavaScript/TypeScript files under the folder and may differ slightly from the files "
      "SCARS analyzes. \"Read\" includes reading from disk and is the stage most affected by whether the operating system has "
      "the files cached. \"AST construction\" (SRS 8.4) is part of the Parse figure; the tree is built while parsing and not timed "
      "separately. \"Graph\" covers the semantic model, control-flow graphs and call summaries together with call-graph linking.\n")
    w("### 2.2 Generated projects of growing size\n")
    w("Twenty files per project, from 500 to 8,000 functions (`benchmarks/scaling.py`). Cold means no cache; warm means the "
      "per-file cache of unchanged files is used.\n")
    rows = []
    for r in scaling["results"]:
        rows.append((f"{r['functions']:,}", r["source_kib"], f"{r['cold']['stages_ms']['total']:.0f}", f"{r['warm_cache']['stages_ms']['total']:.0f}",
                     f"{r['cold']['peak_memory_mib']:.1f}"))
    w(table(["Functions", "Source KiB", "Cold total ms", "Warm-cache total ms", "Peak MiB"], rows) + "\n")
    w(f"Fitted scaling exponent for time: **{scaling['scaling_exponent_time']}** (1.0 is linear); for memory: **{scaling['scaling_exponent_memory']}** "
      "(memory grows more slowly than the input because a fixed base is spread over the smaller sizes). Real code is less regular than "
      "generated code, so these exponents describe the generator's shape of input; the table above is the better guide to real cost. "
      "A faster-than-linear growth that scaling tests found earlier (in the reaching-definitions pass and the redundant-computation "
      "rule) was fixed before these runs.\n")

    w("## 4. Problems found in SCARS by this evaluation\n")
    uninit = [j for j in judged if j["rule"] == "UNINITIALIZED_VARIABLE"]
    w(f"1. **UNINITIALIZED_VARIABLE false positives (fixed).** {sum(j['correct'] == 'no' for j in uninit)} of the {len(uninit)} findings of this rule on real code were wrong: "
      "default values in a destructuring pattern that read an earlier name of the same pattern "
      "(`const { tag = 'x', boundary = tag + '-' } = options`; axios and Vue), and a `typeof x` inside a type, which is erased at run "
      "time (Vue). No seeded file contained these shapes. Fixed on the branch `feature/fix-uninitialized-false-positives`, with regression tests, "
      "including tests that reads of *later* names, and of a name inside its own default, are still reported. "
      "The fix removed exactly these four findings from the corpus and added none.\n")
    w("2. **Two Vue files report syntax errors (not fixed).** `packages/compiler-sfc/src/parse.ts` (an `import('...').Type` type "
      "expression after `?:`) and `packages/runtime-dom/src/jsx.ts` (lines 1028–1029, inside a long interface; the exact cause was not isolated, "
      "and `in?: string` on its own parses). Both files come from a project that compiles them, so they are valid TypeScript; the "
      "grammar version bundled with SCARS does not accept them. SCARS skips the semantic rules for such files and says so, as designed, "
      "but findings in those two files are missing.\n")

    w("## 5. Threats to validity\n")
    for t in [
        "**Labeler is not independent.** The same assistant designed the rules, wrote the seeded files and labeled them, and judged the real-repository findings. Shared blind spots are likely, and the high seeded scores should be read with that in mind. A person should review the labels and judgements.",
        "**Small and uneven samples.** Seeded files hold 50 labels in total; several rules have fewer than ten. Real-repository precision for most rules rests on a handful of findings, and the UNUSED_VARIABLE sample is clustered in a few files.",
        "**\"Correct\" is not \"useful\".** A finding can match the definition and still be intended (type-test files, garbage-collection tests). Both are reported, and the second is a judgement about what maintainers would do, not something observed.",
        "**No recall on real code.** Injected defects measure easy cases; subtle defects and defects in unusual code are not measured.",
        "**Four repositories, popular and well maintained.** They are mostly JavaScript, with one TypeScript project; results may not carry over to less polished or differently styled code, to frameworks that use other file types (Vue single-file components are not analyzed), or to very large monorepos.",
        "**The tool changed during the evaluation.** One bug was found by judging findings and fixed; both sets of numbers are shown. Rules that were not examined as closely may have similar problems.",
        "**Comparison with ESLint depends on configuration and on definitions.** Different defaults (unused parameters, caught errors, script-style globals) change its numbers. Only five rule groups and only JavaScript were compared.",
        "**Timings.** One machine, a warm disk cache after the first run, a build with a single compiler. The two operating systems and the MSVC build were not measured. Peak memory is the process's peak working set.",
        "**Not covered.** The recommendation quality and optimization effectiveness rows of the SRS metrics table, and RQ4 (reinforcement learning), were out of scope and remain unanswered.",
    ]:
        w("- " + t)
    w("\n## 6. How to reproduce\n")
    w("```powershell\n"
      "cmake --preset windows-gcc; cmake --build --preset windows-gcc\n"
      "python -I evaluation\\fetch_corpus.py          # downloads the pinned repositories (git only)\n"
      "cd evaluation\\baseline; npm ci --ignore-scripts; cd ..\\..   # optional, for ESLint (uses package-lock.json)\n"
      "python -I evaluation\\make_report.py build\\windows-gcc\\apps\\scars\\scars.exe\n"
      "```\n")
    w("`corpus.json` pins each repository by commit. Downloaded code is only read by SCARS (and by ESLint for the seeded files); it is never built or run. "
      "The corpus and ESLint's `node_modules` are git-ignored.\n")

    i3 = next(i for i, x in enumerate(md) if x.startswith("## 3. RQ3"))
    i2 = next(i for i, x in enumerate(md) if x.startswith("## 2. RQ2"))
    i4 = next(i for i, x in enumerate(md) if x.startswith("## 4. Problems"))
    md = md[:i3] + md[i2:i4] + md[i3:i2] + md[i4:]  # present RQ2 before RQ3
    out = root / "docs" / "evaluation.md"
    out.parent.mkdir(exist_ok=True)
    out.write_text("\n".join(md), encoding="utf-8", newline="\n")
    print("wrote", out)


if __name__ == "__main__":
    main()
