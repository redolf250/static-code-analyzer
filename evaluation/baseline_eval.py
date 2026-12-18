"""Compares SCARS with ESLint's built-in rules on the labeled JavaScript files.

ESLint cannot read TypeScript without a plugin, so only the .js and .jsx files of
evaluation/seeded/ are used, for both tools. ESLint has no rule for redundant computation
or recursion, so those rules are left out. ESLint rules are paired with the closest SCARS
rule:

    no-unused-vars        <-> UNUSED_VARIABLE + UNUSED_IMPORT (ESLint does not tell them apart)
    no-unreachable        <-> UNREACHABLE_CODE
    no-useless-assignment <-> DEAD_ASSIGNMENT
    no-use-before-define  <-> UNINITIALIZED_VARIABLE (it also reports reads that are fine)
    complexity (max 10)   <-> HIGH_COMPLEXITY

Labels are the corrected set: the original labels plus the label mistakes recorded in
adjudication.json. Needs node and `npm install` in evaluation/baseline/.

usage: python -I baseline_eval.py <scars.exe> [--output file]
"""
import argparse
import importlib.util
import json
import pathlib
import shutil
import subprocess
import sys

here = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("seeded_eval", here / "seeded_eval.py")
seeded_eval = importlib.util.module_from_spec(spec)
spec.loader.exec_module(seeded_eval)

PAIRS = {  # group name: (SCARS rules, ESLint rule)
    "unused names": ({"UNUSED_VARIABLE", "UNUSED_IMPORT"}, "no-unused-vars"),
    "unreachable code": ({"UNREACHABLE_CODE"}, "no-unreachable"),
    "dead assignment": ({"DEAD_ASSIGNMENT"}, "no-useless-assignment"),
    "uninitialized variable": ({"UNINITIALIZED_VARIABLE"}, "no-use-before-define"),
    "high complexity": ({"HIGH_COMPLEXITY"}, "complexity"),
}


def corrected_labels():
    labels = [l for l in seeded_eval.read_labels() if l["file"].endswith((".js", ".jsx"))]
    for item in json.loads((here / "adjudication.json").read_text(encoding="utf-8")):
        if item["verdict"] != "label_wrong" or not item["file"].endswith((".js", ".jsx")):
            continue
        if item["kind"] == "fp":
            labels.append({"file": item["file"], "line": item["line"], "accept": [item["rule"]]})
        else:
            labels = [l for l in labels if not (l["file"] == item["file"] and l["line"] == item["line"] and item["rule"] in l["accept"])]
    return labels


def run_eslint(config_name):
    baseline = here / "baseline"
    node = shutil.which("node")
    if not node or not (baseline / "node_modules" / "eslint").exists():
        sys.exit("ESLint is not installed: run `npm install --ignore-scripts` in evaluation/baseline/")
    done = subprocess.run([node, str(baseline / "node_modules" / "eslint" / "bin" / "eslint.js"), "--no-warn-ignored",
                           "--config", str(baseline / config_name), "--format", "json",
                           "seeded"], capture_output=True, text=True, cwd=here)
    messages = []
    for entry in json.loads(done.stdout):
        name = pathlib.Path(entry["filePath"]).name
        for m in entry["messages"]:
            messages.append({"file": name, "line": m["line"], "rule": m.get("ruleId"), "text": m["message"]})
    return messages


def score_group(labels, reported):
    """labels and reported are sets of (file, line)."""
    tp, fp, fn = len(labels & reported), len(reported - labels), len(labels - reported)
    p, r, f = seeded_eval.score(tp, fp, fn)
    return {"tp": tp, "fp": fp, "fn": fn, "precision": p, "recall": r, "f1": f}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe")
    parser.add_argument("--output")
    args = parser.parse_args()

    labels = corrected_labels()
    scars = [f for f in seeded_eval.run_tool(args.exe)["findings"] if f["file"].endswith((".js", ".jsx"))]
    eslint = run_eslint("eslint.config.mjs")
    tuned = run_eslint("eslint.tuned.config.mjs")
    parse_errors = [m for m in eslint + tuned if m["rule"] is None]

    result = {"files": sorted({l["file"] for l in labels}), "groups": {}, "eslint_parse_errors": parse_errors}
    print(f"{'rule group':24s} {'tool':12s} {'tp':>3s} {'fp':>3s} {'fn':>3s}   P     R     F1")
    for group, (scars_rules, eslint_rule) in PAIRS.items():
        wanted = {(l["file"], l["line"]) for l in labels if set(l["accept"]) & scars_rules}
        by_scars = {(pathlib.PurePath(f["file"]).name, f["line"]) for f in scars if f["rule"] in scars_rules}
        by_eslint = {(m["file"], m["line"]) for m in eslint if m["rule"] == eslint_rule}
        by_tuned = {(m["file"], m["line"]) for m in tuned if m["rule"] == eslint_rule}
        result["groups"][group] = {"labels": len(wanted), "scars": score_group(wanted, by_scars),
                                   "eslint": score_group(wanted, by_eslint),
                                   "eslint_tuned": score_group(wanted, by_tuned),
                                   "eslint_only_lines": sorted(f"{a}:{b}" for a, b in by_eslint - wanted),
                                   "eslint_tuned_only_lines": sorted(f"{a}:{b}" for a, b in by_tuned - wanted)}
        for tool in ("scars", "eslint", "eslint_tuned"):
            row = result["groups"][group][tool]
            fmt = lambda v: " -  " if v is None else f"{v:.2f}"
            print(f"{group:24s} {tool:12s} {row['tp']:3d} {row['fp']:3d} {row['fn']:3d}   {fmt(row['precision'])}  {fmt(row['recall'])}  {fmt(row['f1'])}")
    if args.output:
        pathlib.Path(args.output).write_text(json.dumps(result, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
