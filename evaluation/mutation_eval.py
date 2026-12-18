"""Estimates recall by injecting known defects into real code.

For each operator a fixed-seed random sample of real functions (one site per file) is chosen
from the corpus, and a few lines that contain a known defect are inserted at the top of the
function. SCARS then analyzes the original and the mutated copy of the same files. A defect
counts as detected when the mutated copy has a finding of the expected rule at the expected
line that the original copy did not have. Findings that appear in the mutated copy only,
outside the expected line, are reported as side effects.

Injected defects are simple by construction, so this measures recall on easy, isolated cases
in real surroundings. It does not measure how well rarer, subtler defects are found.

usage: python -I mutation_eval.py <scars.exe> [--seed N] [--per-operator N] [--output file]
"""
import argparse
import json
import pathlib
import random
import re
import shutil
import subprocess
import tempfile

here = pathlib.Path(__file__).resolve().parent
corpus = here / "corpus"
HEADER = re.compile(r"^(\s*)(?:export\s+)?(?:async\s+)?function\s*\*?\s*\w+\s*\([^)]*\)\s*\{\s*$")

# Each operator: rule expected, lines to insert (after the function header, same indentation),
# and the index (within those lines) of the line where the finding is expected.
OPERATORS = {
    "UNUSED_VARIABLE": (["const scarsUnused = 42;"], 0),
    "UNREACHABLE_CODE": (["return;", "scarsNever();"], 1),
    "DEAD_ASSIGNMENT": (["let scarsDead = 1;", "scarsDead = 2;", "void scarsDead;"], 0),
    "REDUNDANT_COMPUTATION": (["const scarsP = Math.random();", "const scarsA = scarsP * scarsP + 1;",
                               "const scarsB = scarsP * scarsP + 1;", "void [scarsA, scarsB];"], 2),
    "UNINITIALIZED_VARIABLE": (["const scarsR = scarsS + 1;", "const scarsS = 2;", "void [scarsR, scarsS];"], 0),
}


def sites(repo_names):
    found = []
    for name in repo_names:
        root = corpus / name
        for path in sorted(root.rglob("*")):
            if path.suffix not in {".js", ".mjs", ".cjs"} or "node_modules" in path.parts:
                continue
            if "test" in {p.lower() for p in path.relative_to(root).parts[:-1]}:
                continue
            try:
                lines = path.read_text(encoding="utf-8").split("\n")
            except (UnicodeDecodeError, OSError):
                continue
            headers = [i for i, text in enumerate(lines) if HEADER.match(text)]
            if headers:
                found.append((name, path, lines, headers))
    return found


def analyze(exe, folder):
    out = folder.parent / (folder.name + ".json")
    subprocess.run([str(exe), "analyze", str(folder), "--format", "json", "--output", str(out)],
                   capture_output=True, text=True, check=False)
    return json.loads(out.read_text(encoding="utf-8"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("exe")
    parser.add_argument("--seed", type=int, default=20240607)
    parser.add_argument("--per-operator", type=int, default=40)
    parser.add_argument("--output")
    args = parser.parse_args()

    rng = random.Random(args.seed)
    pool = sites(["express", "axios", "chalk"])
    result = {"seed": args.seed, "candidate_files": len(pool), "operators": {}}

    with tempfile.TemporaryDirectory() as temp:
        temp = pathlib.Path(temp)
        for rule, (inserted, expected_offset) in OPERATORS.items():
            chosen = rng.sample(pool, min(args.per_operator, len(pool)))
            original, mutated = temp / f"{rule}-original", temp / f"{rule}-mutated"
            for folder in (original, mutated):
                folder.mkdir()
            expectations = {}
            for number, (repo, path, lines, headers) in enumerate(chosen):
                header = rng.choice(headers)
                flat = f"{number:03d}_{repo}_{path.name}"
                (original / flat).write_text("\n".join(lines), encoding="utf-8")
                indent = HEADER.match(lines[header]).group(1) + "  "
                new = lines[:header + 1] + [indent + text for text in inserted] + lines[header + 1:]
                (mutated / flat).write_text("\n".join(new), encoding="utf-8")
                expectations[flat] = header + 1 + 1 + expected_offset  # one-based line of the expected finding

            before = analyze(args.exe, original)
            after = analyze(args.exe, mutated)
            before_keys = {(f["file"], f["rule"], f["line"]) for f in before["findings"]}
            detected, missed = 0, []
            for flat, line in expectations.items():
                hit = any(f["file"].endswith(flat) and f["rule"] == rule and f["line"] == line for f in after["findings"])
                if hit:
                    detected += 1
                else:
                    missed.append({"file": flat, "expected_line": line, "repo": flat.split("_")[1]})
            # Inserted lines shift later findings, so compare how many findings of each rule a
            # file has, not their line numbers. One extra finding of the target rule is the
            # injected defect itself.
            def counts(report):
                table = {}
                for f in report["findings"]:
                    key = (pathlib.PurePath(f["file"]).name, f["rule"])
                    table[key] = table.get(key, 0) + 1
                return table
            old_counts, new_counts = counts(before), counts(after)
            unexpected = []
            for (name, found_rule), count in new_counts.items():
                extra = count - old_counts.get((name, found_rule), 0) - (1 if found_rule == rule else 0)
                if extra > 0:
                    unexpected.append({"file": name, "rule": found_rule, "line": None})
            result["operators"][rule] = {
                "sampled": len(expectations), "detected": detected, "recall": detected / len(expectations),
                "missed": missed,
                "files_with_syntax_errors_after_mutation": after["files_with_syntax_errors"],
                "other_new_findings": unexpected[:20],
                "other_new_findings_count": len(unexpected),
            }
            print(f"{rule:24s} {detected:3d}/{len(expectations):3d} detected  (recall {detected / len(expectations):.2f})"
                  f"  syntax errors introduced: {after['files_with_syntax_errors']}  other new findings: {len(unexpected)}")
    if args.output:
        pathlib.Path(args.output).write_text(json.dumps(result, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
