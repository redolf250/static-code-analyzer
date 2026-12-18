# SCARS

Static Code Analysis and Recommendation System for JavaScript and TypeScript,
written in C++20. The requirements are in `writing-block (2).md`.

## Build (Windows)

Needs GCC, CMake 3.25+ and Ninja from MSYS2 UCRT64 on `PATH`. The first
configure downloads the dependencies.

```powershell
cmake --preset windows-gcc
cmake --build --preset windows-gcc
ctest --preset windows-gcc
```

### Visual Studio (not yet verified)

A preset for Visual Studio 2026 with MSVC is provided, with the "Desktop
development with C++" workload installed:

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc
ctest --preset windows-msvc
```

**This has not been built or tested.** It was written without access to the MSVC
toolset (only GCC was available). The code avoids GCC-only constructs and the
build files have an MSVC branch, but treat the first MSVC build as likely to need
small fixes. The result is `build\windows-msvc\apps\scars\Release\scars.exe`.

## Run

```powershell
.\build\windows-gcc\apps\scars\scars.exe analyze .\my-project
.\build\windows-gcc\apps\scars\scars.exe analyze .\my-project --format json --output report.json
```

`node_modules`, `dist`, `build` and `.git` are skipped; add more with
`--exclude <name>`. The exit code is 0 when the analysis completes (even if it
finds syntax errors), 1 if it cannot run, and 2 for bad arguments.

## Linux through Docker

The `Dockerfile` has not been built yet (the Docker daemon was not running when
it was written), so treat it as untested.

```powershell
docker build -t scars .
docker run --rm -v "${PWD}:/work" scars analyze /work
```

## Findings

| Rule | Severity | Reports |
|---|---|---|
| `UNUSED_VARIABLE` | medium | Variables that are never read |
| `UNUSED_IMPORT` | low | Imports that are never used, including in types, JSX and doc comments |
| `UNREACHABLE_CODE` | medium | The first statement of each region that can never run |
| `DEAD_ASSIGNMENT` | medium | Assigned values that nothing can read |
| `REDUNDANT_COMPUTATION` | low | Arithmetic or comparison expressions already computed on every path, with nothing they use changed |
| `UNINITIALIZED_VARIABLE` | high, or medium when the value is only `undefined` | A variable read before its declaration (a `ReferenceError`), or before anything was assigned to it |
| `HIGH_COMPLEXITY` | medium, high above 20 | Functions with cyclomatic complexity above 10 |
| `RECURSIVE_FUNCTION` | informational | Functions that call themselves or each other |

Every rule belongs to a category: `dead-code` (unused variable and import,
unreachable code, dead assignment), `complexity`, `performance` (redundant
computation), `correctness` (uninitialized variable) and `structure` (recursion).

Filters choose which findings are shown, and each can be repeated:

- `--severity <level>` keeps findings at that level or above.
- `--category <name>` keeps a category, or a single rule such as `UNUSED_IMPORT`.
- `--file <path>` keeps findings in a file or directory, relative to the analyzed path.

A finding must pass every kind of filter, and match any one of the values given
for `--category` or for `--file`. Unlike `--exclude`, which removes files before
the call graph is linked, these only change what is reported; the JSON output
records the active filters and how many findings they hid.

The `constructs` object in the JSON report (and the listing under `--metrics`)
counts what FR-008 names: variable declarations (one per `let`, `const` or `var`
statement, plus `for...in/of` heads that declare a variable), function
declarations, function expressions, arrow functions, methods, class declarations
and expressions, conditional statements (`if`, `switch`), conditional expressions
(`?:`), loops, `return` statements, function calls (`new` excluded), expression
statements and assignments (`=` and compound forms; initial values and `++` are
not assignments). The node types behind each count are in `parser.hpp`.

`--sort severity|impact|file` chooses the order. The default, `severity`, lists
higher severity first, then confirmed before potential, then source order. Each
finding also carries an *estimated* impact (`estimated_impact` in the JSON, shown
in the terminal with `--sort impact`):

    score = rule weight x (1 + loops around it) x (1 + log2(1 + callers))

The weight is 5 for an uninitialized variable, 3 for high complexity, 2 for
redundant computation, unreachable code and dead assignments, and 1 for the rest.
Loops are those inside the same function (`for`, `for...in/of`, `while`, `do`;
callbacks such as `forEach` are not counted), and callers are the distinct
callers of that function in the call graph. Below 2 is `low`, below 8 `medium`,
and the rest `high`. It is a heuristic for ordering findings, not a measurement of
run time. `--metrics`
lists the complexity, callers and callees of every function. A finding is `potential` rather than
`confirmed` when `eval`, `with` or script globals could use the name.

Known limits:

- Rules are skipped for files with syntax errors and for `.d.ts` files.
- Parameters, functions and classes are never reported as unused.
- A variable that is only updated (`n++`, `n += 1`) counts as used.
- Dead assignments are only reported for local variables that no nested function
  touches. Assignments inside `try`, by destructuring, or of `null` or
  `undefined` in a declaration are not reported.
- Redundant computations are always `potential`: operand types are unknown, so an
  object with `valueOf` could make two evaluations differ. Only expressions with
  at least two operators on local variables and parameters are tracked. Calls,
  member access, `this`, closures and variables assigned inside `try` are left
  out. Only the outermost of a nest of repeated expressions is reported.
- Uninitialized reads are only reported when every value that can arrive is "not
  assigned yet"; a read that might be assigned is left alone. Only the first
  read of each variable is reported. A `let` inside a loop is not considered
  again on later iterations, which can hide a read before its declaration.
- Reaching definitions cover local variables only, not parameters, and skip
  captured variables, variables assigned inside `try`, and functions with more
  than about 50 million block-and-definition pairs.
- Control flow does not split `&&` or `?:`, does not know that calls such as
  `process.exit()` never return, and is not modelled past 1000 nested statements.

## Call graph

The JSON report has a `call_graph` section with its nodes and edges. Calls are
followed through relative imports, re-exports and `require`.

- An edge is `potential` when something else may run, as with `this.method()`
  or a reassigned variable.
- Calls that cannot be followed are counted by reason, not guessed. This covers
  callbacks, `obj.method()`, `obj[key]()` and `super`.
- `new X()` and `new module.X()` link to the constructor of the class. A class
  without a constructor has nothing to link to, so such calls are counted as
  `implicit_constructor_calls` rather than unresolved. A subclass that inherits
  its constructor is counted the same way; the parent's constructor is not
  followed.
- `X.method()` links to a static method when `X` is a class of this file or an
  imported one. A class that is reassigned makes the edge `potential`. Inherited
  static methods are not followed, and `this.method()` inside a static method
  looks only at static methods.
- A `tsconfig.json` at the root of the analyzed folder is read for `baseUrl` and
  `paths` (comments and trailing commas allowed, at most one `*` per pattern).
  A specifier is linked only if it leads to a file that was analyzed; anything
  else stays an external package. `extends`, project references and nested
  tsconfig files are not followed, and a file that cannot be parsed produces a
  warning and is ignored.
- `--calls` lists the callers and callees of every function (FR-030), in the
  terminal and as `call_graph.dependencies` in the JSON.

## Benchmarks

The benchmarks use Google Benchmark and are off by default. Build them as
Release in their own folder:

```powershell
cmake --preset windows-gcc-benchmarks
cmake --build --preset windows-gcc-benchmarks
.\build\windows-gcc-benchmarks\benchmarks\scars_benchmarks.exe
```

They time each stage (parsing, control flow, semantic model, metrics, every
rule, call summaries, linking, and the whole analysis with and without a warm
cache) on generated code at several sizes, and fit the growth with `BigO`.
`--benchmark_filter=BM_Rule/` selects one family.

`benchmarks/scaling.py` measures the real executable on generated projects of
growing size and reports the median of several warm runs per stage, the peak
memory, and the scaling exponent (about 1 means time grows in step with size).
It records the machine, compiler, build type and git commit with the results:

```powershell
python benchmarks\scaling.py build\windows-gcc\apps\scars\scars.exe --output results.json
```

Every report also carries the peak memory of the process
(`resources.peak_memory_bytes`). It is a high-water mark, so it covers all work
done so far in that process.

## Evaluation

`evaluation/` holds the scripts, and `docs/evaluation.md` the results and their limits. `python -I evaluation/make_report.py <scars.exe>` reruns everything (it needs the pinned repositories from `evaluation/fetch_corpus.py`; ESLint is optional). The labeled files are in `evaluation/seeded/`, with the definitions used in `LABELING.md`; the judged real-code findings are in `evaluation/judgements.json`.

Read the first paragraph of the report: every label and judgement was made by an AI assistant, so a person should check a sample before the numbers are quoted.

## Incremental analysis

`--cache <folder>` keeps what is worked out about each file (syntax errors,
counts, metrics, findings and its call summary) between runs. A file is
reused when its path, content hash (FNV-1a), the tool version and the cache
format number all match; otherwise it is analyzed and its entry replaced.
Everything that depends on other files (the linked call graph, callers,
recursion and impact) is recomputed on every run, so editing one file never
leaves another file's results stale. The summary and the JSON report show how
many files were reused.

- The folder must be outside the analyzed folder, and nothing else is ever
  written into the project.
- Entries are written to a temporary name and renamed. A damaged entry is
  replaced and counted, and never changes the result.
- Entries of files that were deleted are not removed.
- The format number (`FileCache::format`) must be raised whenever a rule or the
  stored data changes; the tool version only changes with releases.
- Parsing and rules still run for every changed file, so this saves time on
  large projects with few edits, not on a first run (which is slightly slower
  because it writes the entries).

## Layout

```
apps/scars/       command-line entry point
include/scars/    public headers
src/              library (scars_core)
  core/ ingest/ parse/   files and syntax trees
  semantic/              scopes and references
  graph/ metrics/        control flow, call graph and complexity
  analysis/ report/      pipeline, rules (analysis/rules/) and output
tests/            unit tests and fixture project
cmake/            dependencies and compiler warnings
```

To add a rule, derive from `Rule` in `src/analysis/rules/rule.hpp` and register
it in `registry.cpp`.

## Status

| Area | Requirements | State |
|---|---|---|
| Source ingestion | FR-001 to FR-005 | Done |
| Parsing | FR-006 to FR-010 | Done; the constructs of FR-008 are counted (see below) |
| Intermediate representation | FR-011 | Not one data structure: the semantic model (symbols, scopes, reads and writes), the per-function control-flow graphs (with the expressions of each block) and the per-file call summaries together are what the rules work on. Nothing was refactored into a single representation |
| Scopes and symbols | FR-012, FR-013 | Done |
| Dependency extraction | FR-014 | Three relationships: which definitions reach which reads (variables and statements, inside a function), which function calls which, and which file imports which (`--calls` lists them). There is no program dependence graph between arbitrary statements |
| Control flow | FR-015 to FR-019 | Done, within the limits above |
| Call graph | FR-020 to FR-024, FR-030 | Done, within the limits above; includes `new`, static methods, `tsconfig` aliases and a dependency listing |
| Unused, unreachable, dead assignment, complexity | FR-025, FR-026, FR-028, FR-029 | Done |
| Data-flow analyses | FR-031 | Live variables, available expressions and reaching definitions |
| Redundant computation | FR-027 | Done for local arithmetic expressions, within the limits above |
| Build on Windows with GCC | NFR-012 | Built and tested; MSVC preset and Docker image written but unverified |
| Performance measurement | NFR-004, section 8.4 | Per-stage times and peak memory in every report; benchmarks and a scaling script |
| Incremental analysis | NFR-002, NFR-003 | `--cache` reuses per-file results; the call graph is relinked every run |
| Severity and recommendations | FR-032 to FR-037 | Severity, explanation, ranking by severity and confidence, filters by severity, category and file, estimated impact and `--sort` |
| Reporting | FR-038 to FR-041 | Done |
| Validation and evaluation | NFR-018, section 8.3, RQ1 to RQ3 | Scripts, labeled files, a pinned corpus, a mutation test and an ESLint comparison, with the results in [docs/evaluation.md](docs/evaluation.md). The labels and judgements were made by an AI assistant and have not been checked by a person, so the figures are not yet "manually verified" results |
| Reinforcement learning | Section 11, RQ4 | Not started; outside the first release, and RQ4 is unanswered |
