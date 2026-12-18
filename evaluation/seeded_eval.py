"""Scores SCARS against the labels written in evaluation/seeded/.

Labels are `// @expect RULE[, RULE]` comments (`A|B` accepts either). A finding matches a
label when the file, line and rule agree exactly. Unlabeled findings are false
positives, unmatched labels are false negatives.

adjudication.json lists disagreements that were examined afterwards, each with a verdict
"tool_wrong" or "label_wrong" and a reason. The labels in the files are never changed; the
numbers are reported against the original labels, and again with label mistakes corrected.

usage: python -I seeded_eval.py <scars.exe> [--output results.json]
"""
import argparse
import collections
import json
import pathlib
import re
import subprocess
import sys
import tempfile

here = pathlib.Path(__file__).resolve().parent
seeded = here / "seeded"
LABEL = re.compile(r"@expect\s+([A-Z_|,\s]+?)\s*$")
RULES = ["UNUSED_VARIABLE", "UNUSED_IMPORT", "UNREACHABLE_CODE", "DEAD_ASSIGNMENT",
         "REDUNDANT_COMPUTATION", "UNINITIALIZED_VARIABLE", "HIGH_COMPLEXITY", "RECURSIVE_FUNCTION"]


def read_labels():
    labels = []
    for path in sorted(seeded.iterdir()):
        if path.suffix not in {".js", ".jsx", ".ts"}:
            continue
        for number, text in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
            found = LABEL.search(text)
            if not found:
                continue
            for item in found.group(1).split(","):
                item = item.strip()
                if item:
                    labels.append({"file": path.name, "line": number, "accept": item.split("|")})
    return labels


def run_tool(exe):
    with tempfile.TemporaryDirectory() as folder:
        out = pathlib.Path(folder) / "report.json"
        subprocess.run([str(exe), "analyze", str(seeded), "--format", "json", "--output", str(out)],
                       capture_output=True, text=True, check=False)
        return json.loads(out.read_text(encoding="utf-8"))


def score(true_positive, false_positive, false_negative):
    precision = true_positive / (true_positive + false_positive) if true_positive + false_positive else None
    recall = true_positive / (true_positive + false_negative) if true_positive + false_negative else None
    f1 = (2 * precision * recall / (precision + recall)) if precision and recall else (0.0 if precision is not None and recall is not None else None)
    return precision, recall, f1


def tally(matches, extra, missed, corrections):
    """corrections: set of ('fp'|'fn', file, line, rule) whose blame is the label, not the tool."""
    table = {rule: collections.Counter() for rule in RULES}
    for label, finding in matches:
        table[finding["rule"]]["tp"] += 1
    for finding in extra:
        key = ("fp", finding["file"], finding["line"], finding["rule"])
        if key in corrections:
            table[finding["rule"]]["tp"] += 1  # the label was missing: the finding was right
        else:
            table[finding["rule"]]["fp"] += 1
    for label in missed:
        key = ("fn", label["file"], label["line"], label["accept"][0])
        if key in corrections:
            continue  # the label was wrong: nothing was missed
        table[label["accept"][0]]["fn"] += 1
    result = {}
    total = collections.Counter()
    for rule in RULES:
        c = table[rule]
        total.update(c)
        p, r, f = score(c["tp"], c["fp"], c["fn"])
        result[rule] = {"tp": c["tp"], "fp": c["fp"], "fn": c["fn"], "precision": p, "recall": r, "f1": f}
    p, r, f = score(total["tp"], total["fp"], total["fn"])
    result["ALL"] = {"tp": total["tp"], "fp": total["fp"], "fn": total["fn"], "precision": p, "recall": r, "f1": f}
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe")
    parser.add_argument("--output")
    args = parser.parse_args()

    labels = read_labels()
    report = run_tool(args.exe)
    findings = [f for f in report["findings"]]
    unused = list(findings)
    matches, missed = [], []
    for label in labels:
        hit = next((f for f in unused if f["file"].replace("\\", "/").split("/")[-1] == label["file"]
                    and f["line"] == label["line"] and f["rule"] in label["accept"]), None)
        if hit:
            unused.remove(hit)
            matches.append((label, hit))
        else:
            missed.append(label)
    extra = unused

    adjudication_file = here / "adjudication.json"
    adjudication = json.loads(adjudication_file.read_text(encoding="utf-8")) if adjudication_file.exists() else []
    corrections = {(a["kind"], a["file"], a["line"], a["rule"]) for a in adjudication if a["verdict"] == "label_wrong"}

    result = {
        "labels": len(labels),
        "findings": len(findings),
        "files": len(list(seeded.glob("*.*"))) - 1,
        "original_labels": tally(matches, extra, missed, set()),
        "corrected_labels": tally(matches, extra, missed, corrections),
        "false_positives": [{"file": f["file"], "line": f["line"], "rule": f["rule"], "description": f["description"]} for f in extra],
        "false_negatives": [{"file": m["file"], "line": m["line"], "rule": "|".join(m["accept"])} for m in missed],
    }
    if args.output:
        pathlib.Path(args.output).write_text(json.dumps(result, indent=2), encoding="utf-8")

    print(f"{len(labels)} labels, {len(findings)} findings")
    for name in ("original_labels", "corrected_labels"):
        print(f"\n{name}")
        for rule, row in result[name].items():
            fmt = lambda v: "  - " if v is None else f"{v:.2f}"
            print(f"  {rule:24s} tp {row['tp']:3d} fp {row['fp']:3d} fn {row['fn']:3d}  P {fmt(row['precision'])} R {fmt(row['recall'])} F1 {fmt(row['f1'])}")
        if not corrections:
            break
    print("\nfalse positives (finding without a label):")
    for f in result["false_positives"]:
        print(f"  {f['file']}:{f['line']} {f['rule']}  {f['description']}")
    print("\nfalse negatives (label without a finding):")
    for f in result["false_negatives"]:
        print(f"  {f['file']}:{f['line']} {f['rule']}")


if __name__ == "__main__":
    sys.exit(main())
