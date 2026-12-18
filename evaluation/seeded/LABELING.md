# How the seeded files are labeled

**Who labeled them:** Claude (an AI assistant), the same assistant that wrote the
analyzer. No person has checked these labels yet. They are *not* "manually verified"
in the sense of NFR-018 until a person has reviewed them (see `docs/evaluation.md`).

## Procedure

1. Each file was written to contain a known set of defects, plus code that looks
   suspicious but is correct, in a style imitating real projects. None of the
   snippets is taken from the unit tests.
2. The label is a comment on the line where a developer would expect the problem to
   be reported: `// @expect RULE_ID`. A line may carry several (`@expect A, B`), and
   `A|B` means either rule is an acceptable name for the same defect.
3. The labels were committed to git **before** SCARS was run on these files. The
   `labels` are read from the comments by `evaluation/seeded_eval.py`.
4. Anything SCARS reports that carries no label is a false positive. A label SCARS
   does not produce is a false negative.
5. When a label and the tool disagree, `evaluation/adjudication.json` records which
   one was wrong and why. The labels in the files are **never edited** to match the
   output; the results are reported against the original labels, and separately with
   the label mistakes corrected.

## What counts as a defect (the definition, not the tool's)

| Rule | A defect is | Reported at |
|---|---|---|
| `UNUSED_VARIABLE` | a local or module variable that is declared and never read | its declaration |
| `UNUSED_IMPORT` | an imported name that is never used | the import |
| `UNREACHABLE_CODE` | a statement that no execution can reach | the first such statement of the region |
| `DEAD_ASSIGNMENT` | a value stored in a variable that is overwritten or discarded before any read | the assignment |
| `REDUNDANT_COMPUTATION` | an arithmetic expression recomputed although its operands cannot have changed since it was computed on every path | the repeated computation |
| `UNINITIALIZED_VARIABLE` | a read that can only see "not assigned yet" (a `ReferenceError` or `undefined`) | the read |
| `HIGH_COMPLEXITY` | a function with cyclomatic complexity above 10 (1 + decisions: `if`, `?:`, loops, `case`, `catch`, `&&`, `\|\|`, `??`) | the function |
| `RECURSIVE_FUNCTION` | a function that calls itself, directly or through others | the first function of each recursive group |

A read that is only *sometimes* before an assignment is not a defect here; parameters
are not "variables" for the unused rule; loop-invariant computations are a different
rule that SCARS does not have.

## Known gaps, labeled on purpose

A few seeded defects are ones the author already knew SCARS is built not to find
(for example a redundant computation on object properties). They are labeled anyway,
because recall should be measured against the defects that exist, not those the tool
was designed for.
