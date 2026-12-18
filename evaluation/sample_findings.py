"""Draws the real-repository findings that are judged for precision.

Reports come from `scars analyze <repo> --format json` (run first by run_corpus.py). All
findings of the rarer rules are taken. UNUSED_VARIABLE, which is frequent, is sampled with a
fixed seed. HIGH_COMPLEXITY and RECURSIVE_FUNCTION are not sampled: whether a function
has complexity above ten or calls itself is a counted fact, not a judgement about intent.
They are listed as counts only.

usage: python -I sample_findings.py [--seed N] [--unused N] [--show]
"""
import argparse
import json
import pathlib
import random
import sys

here = pathlib.Path(__file__).resolve().parent
work = here / "work"
ALL_OF = ["UNUSED_IMPORT", "UNREACHABLE_CODE", "DEAD_ASSIGNMENT", "REDUNDANT_COMPUTATION", "UNINITIALIZED_VARIABLE"]


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser()
    parser.add_argument("--seed", type=int, default=20240607)
    parser.add_argument("--unused", type=int, default=25)
    parser.add_argument("--show", action="store_true", help="print code around each finding")
    args = parser.parse_args()

    manifest = json.loads((here / "corpus.json").read_text(encoding="utf-8"))
    findings = []
    for repo in manifest["repositories"]:
        report = json.loads((work / f"{repo['name']}.json").read_text(encoding="utf-8"))
        for f in report["findings"]:
            findings.append({"repo": repo["name"], **{k: f[k] for k in ("rule", "file", "line", "column", "confidence", "description")}})
    findings.sort(key=lambda f: (f["repo"], f["file"], f["line"], f["rule"]))

    chosen = [f for f in findings if f["rule"] in ALL_OF]
    unused = [f for f in findings if f["rule"] == "UNUSED_VARIABLE"]
    chosen += random.Random(args.seed).sample(unused, min(args.unused, len(unused)))
    chosen.sort(key=lambda f: (f["rule"], f["repo"], f["file"], f["line"]))
    for number, f in enumerate(chosen, start=1):
        f["id"] = number
    (work / "sample.json").write_text(json.dumps({"seed": args.seed, "population_unused_variable": len(unused), "sample": chosen}, indent=2), encoding="utf-8")
    print(f"{len(chosen)} findings sampled ({len(unused)} UNUSED_VARIABLE in the population)")

    if args.show:
        for f in chosen:
            path = here / "corpus" / f["repo"] / f["file"]
            lines = path.read_text(encoding="utf-8", errors="replace").split("\n")
            lo, hi = max(0, f["line"] - 4), min(len(lines), f["line"] + 3)
            print(f"\n=== #{f['id']} {f['rule']} {f['repo']}/{f['file']}:{f['line']}  [{f['confidence']}]\n    {f['description']}")
            for i in range(lo, hi):
                mark = ">>" if i + 1 == f["line"] else "  "
                print(f"{mark}{i + 1:5d} {lines[i][:150]}")


if __name__ == "__main__":
    main()
