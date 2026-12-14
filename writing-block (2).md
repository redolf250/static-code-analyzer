# SOFTWARE REQUIREMENTS SPECIFICATION (SRS)

## Static Code Analysis and Optimization Recommendation System

**Project Name:** SCARS (Static Code Analysis and Recommendation System)  
**Version:** 1.0  
**Document Type:** Software Requirements Specification  
**Implementation Language:** C++20  
**Initial Target Languages:** JavaScript and TypeScript  
**Project Category:** Software Engineering / Program Analysis / Compiler Technology

---

# 1. Introduction

## 1.1 Purpose

This document specifies the functional and non-functional requirements for the development of a Static Code Analysis and Optimization Recommendation System (SCARS).

SCARS is a software engineering tool designed to examine source code without executing it, construct internal representations of programs, identify potential code quality issues, analyze program structure and dependencies, and recommend possible optimization opportunities.

The system will be implemented primarily in C++ and will initially support JavaScript and TypeScript source code.

The project aims to combine established static program analysis techniques, graph-based representations and optimization recommendation mechanisms into a modular analysis framework.

The system will also provide a foundation for investigating intelligent optimization techniques, including reinforcement learning, as a possible extension.

## 1.2 Project Objectives

The primary objectives are:

1. Develop a C++-based static code analysis engine capable of processing JavaScript and TypeScript source files.
2. Construct Abstract Syntax Trees (ASTs) from analyzed source code.
3. Generate Control Flow Graphs (CFGs) representing program execution paths.
4. Construct Call Graphs to represent function invocation relationships.
5. Implement selected static analysis techniques for identifying potential code issues and optimization opportunities.
6. Provide structured reports containing detected issues, their locations, severity and explanations.
7. Evaluate the accuracy, performance and scalability of the analysis engine using real-world codebases.
8. Establish a foundation for investigating automated optimization recommendation techniques.

## 1.3 Scope

The initial system will focus on static analysis of JavaScript and TypeScript applications.

The system will analyze source code without executing the target application.

Its initial capabilities will include:

- Source code parsing.
- AST construction.
- Control flow analysis.
- Call graph construction.
- Data-flow analysis.
- Detection of selected code quality issues.
- Identification of optimization opportunities.
- Complexity analysis.
- Generation of analysis reports.

The initial version will operate as a command-line application. A graphical interface may be introduced in subsequent versions.

The system will not initially attempt to perform unrestricted automatic code rewriting. Recommendations will be presented for developer review.

## 1.4 Definitions and Acronyms

| Term | Definition |
|---|---|
| AST | Abstract Syntax Tree |
| CFG | Control Flow Graph |
| Call Graph | Representation of function invocation relationships |
| DFG | Data Flow Graph |
| Static Analysis | Examination of code without executing it |
| Data Flow Analysis | Analysis of how values and variables propagate through a program |
| Dead Code | Code that cannot contribute to observable program behaviour |
| Optimization | Transformation or improvement intended to improve program properties |
| RL | Reinforcement Learning |
| Repository | Collection of source files belonging to a software project |
| Cyclomatic Complexity | Measurement of the number of independent execution paths |

# 2. Overall Description

## 2.1 Product Perspective

SCARS will function as an independent static analysis application.

The system will accept individual source files or complete project directories, process the source code through a series of analysis stages and generate structured results.

The proposed architecture consists of the following major components:

1. Source Code Ingestion Module
2. Language Parsing Module
3. Intermediate Representation Module
4. Program Graph Construction Module
5. Static Analysis Engine
6. Optimization Recommendation Engine
7. Reporting Module

## 2.2 High-Level System Architecture

The system will follow a modular pipeline architecture.

### Processing Pipeline

**Stage 1: Source Code Ingestion**

- Accept source files and project directories.
- Identify supported file extensions.
- Discover relevant source files.
- Exclude configured directories such as node_modules, dist and build.
- Read source files and maintain their original locations.

**Stage 2: Parsing and AST Generation**

- Tokenize source code.
- Parse supported language constructs.
- Construct Abstract Syntax Trees.
- Identify functions, classes, variables, expressions and control structures.
- Report syntax errors.

**Stage 3: Intermediate Representation**

- Convert parsed structures into a normalized internal representation.
- Identify program statements and expressions.
- Extract function declarations and references.
- Record variable declarations and usages.

**Stage 4: Program Graph Construction**

- Construct Control Flow Graphs.
- Construct Call Graphs.
- Establish relevant data dependencies.
- Associate graph nodes with their original source locations.

**Stage 5: Static Analysis**

- Perform control flow analysis.
- Perform selected data-flow analyses.
- Detect unused variables and unreachable code.
- Identify selected redundant computations.
- Calculate code complexity metrics.

**Stage 6: Optimization Recommendations**

- Identify opportunities for improving code structure.
- Rank recommendations according to configurable criteria.
- Explain the reasoning behind each recommendation.
- Preserve the original source code.

**Stage 7: Reporting**

- Generate machine-readable JSON reports.
- Generate human-readable terminal reports.
- Provide source file locations and analysis summaries.

## 2.3 Intended Users

The intended users include:

- Software developers.
- Software engineering researchers.
- Programming language researchers.
- Students investigating compiler technology and program analysis.
- Software quality assurance engineers.

## 2.4 Operating Environment

The initial system will support:

| Component | Requirement |
|---|---|
| Operating System | Windows 11 (primary development environment); Linux builds through Docker (optional) |
| Programming Language | C++20 |
| Build System | CMake |
| Parser | Tree-sitter |
| Target Languages | JavaScript and TypeScript |
| Testing Framework | GoogleTest |
| Performance Benchmarking | Google Benchmark |
| Version Control | Git |
| Report Format | JSON and terminal output |

# 3. Functional Requirements

## 3.1 Source Code Ingestion

**FR-001: Source File Input**

The system shall accept individual JavaScript and TypeScript source files.

**FR-002: Repository Input**

The system shall accept a directory containing a JavaScript or TypeScript project.

**FR-003: File Discovery**

The system shall recursively identify supported source files within the specified project directory.

**FR-004: Directory Exclusion**

The system shall allow configured directories and files to be excluded from analysis.

**FR-005: Source Location Tracking**

The system shall preserve file names, line numbers and column positions for identified program constructs.

## 3.2 Parsing and Abstract Syntax Tree Construction

**FR-006: Source Parsing**

The system shall parse supported JavaScript and TypeScript source code using an appropriate language grammar.

**FR-007: AST Generation**

The system shall generate an Abstract Syntax Tree for each successfully parsed source file.

**FR-008: AST Node Identification**

The system shall identify relevant constructs, including:

- Variable declarations.
- Function declarations.
- Function expressions.
- Arrow functions.
- Class declarations.
- Conditional statements.
- Loops.
- Return statements.
- Function calls.
- Expressions and assignments.

**FR-009: Syntax Error Reporting**

The system shall identify and report syntax errors encountered during parsing.

**FR-010: Partial Analysis**

The system shall attempt to continue analyzing unaffected source files when an individual file contains parsing errors.

## 3.3 Intermediate Representation

**FR-011: Intermediate Representation**

The system shall generate an internal representation of parsed program constructs to support subsequent analysis.

**FR-012: Symbol Identification**

The system shall identify variable and function declarations and their associated references within supported scopes.

**FR-013: Scope Analysis**

The system shall identify relevant lexical scopes and relationships between declarations and references.

**FR-014: Dependency Extraction**

The system shall extract selected relationships between program statements, variables and functions.

## 3.4 Control Flow Graph Construction

**FR-015: CFG Generation**

The system shall construct Control Flow Graphs for supported functions.

**FR-016: Basic Block Identification**

The system shall identify basic blocks within function bodies.

**FR-017: Control Flow Edges**

The system shall establish directed edges representing possible transitions between basic blocks.

**FR-018: Branch Representation**

The system shall represent conditional branches, loops and return paths.

**FR-019: Unreachable Code Detection**

The system shall identify statements or basic blocks that are unreachable within the supported control-flow model.

## 3.5 Call Graph Construction

**FR-020: Function Identification**

The system shall identify function definitions and function invocation expressions.

**FR-021: Call Relationship Extraction**

The system shall establish relationships between calling functions and their potential callees.

**FR-022: Call Graph Generation**

The system shall generate a directed Call Graph representing identified function invocation relationships.

**FR-023: Recursive Call Detection**

The system shall identify direct and supported indirect recursive function relationships.

**FR-024: Cross-File Dependencies**

The system shall attempt to resolve statically identifiable function calls across project files.

Dynamic dispatch and unresolved dynamic imports shall be reported as unresolved rather than treated as successfully resolved.

## 3.6 Static Analysis Engine

The initial system shall implement the following analysis capabilities.

**FR-025: Unused Variable Detection**

The system shall identify variable declarations that have no identifiable references within their applicable scope.

**FR-026: Unreachable Code Detection**

The system shall identify code that cannot be reached according to the generated control-flow representation.

**FR-027: Redundant Computation Detection**

The system shall identify selected repeated computations where equivalence can be established under the supported analysis model.

**FR-028: Dead Assignment Detection**

The system shall identify assignments whose values are overwritten or never used before becoming irrelevant, where this can be established safely.

**FR-029: Complexity Analysis**

The system shall calculate cyclomatic complexity for supported functions.

**FR-030: Function Dependency Analysis**

The system shall identify dependencies between functions using the generated Call Graph.

**FR-031: Data-Flow Analysis**

The system shall implement selected data-flow analyses, including reaching definitions and live variable analysis.

**FR-032: Severity Classification**

The system shall classify detected findings according to configurable severity levels:

- Critical.
- High.
- Medium.
- Low.
- Informational.

Severity shall reflect the classification policy, not an assertion that every finding represents a confirmed defect.

## 3.7 Optimization Recommendation Engine

**FR-033: Recommendation Generation**

The system shall generate recommendations based on detected analysis findings and supported optimization rules.

**FR-034: Recommendation Explanation**

Each recommendation shall include:

- Source file.
- Line and column.
- Identified issue.
- Explanation.
- Suggested improvement.
- Severity.
- Confidence level, where meaningful.

**FR-035: Recommendation Ranking**

The system shall rank recommendations according to configurable criteria, including severity, confidence and estimated impact.

**FR-036: Source Preservation**

The system shall not automatically modify original source files in the initial release.

**FR-037: Recommendation Filtering**

Users shall be able to filter recommendations by file, category and severity.

## 3.8 Reporting

**FR-038: Terminal Report**

The system shall display an analysis summary through the command-line interface.

**FR-039: JSON Report**

The system shall export analysis results in JSON format.

**FR-040: Project Summary**

The system shall provide a project-level summary containing:

- Number of analyzed files.
- Number of successfully parsed files.
- Number of parsing errors.
- Number of identified functions.
- Number of generated graph nodes and edges.
- Number of detected findings.
- Analysis execution time.

**FR-041: File-Level Findings**

The system shall associate each finding with the relevant source file and location.

# 4. Non-Functional Requirements

## 4.1 Performance

**NFR-001:** The system shall process multiple source files without requiring each file to be analyzed manually.

**NFR-002:** The system shall support incremental architectural improvements to allow future analysis of only modified files.

**NFR-003:** The analysis engine shall avoid unnecessary repeated parsing and graph construction within a single analysis session.

**NFR-004:** The system shall record execution time for individual analysis stages.

## 4.2 Reliability

**NFR-005:** A parsing failure in one source file shall not terminate analysis of the entire repository.

**NFR-006:** The system shall handle malformed input without unexpected termination.

**NFR-007:** The system shall provide meaningful error messages when analysis cannot be completed.

## 4.3 Maintainability

**NFR-008:** The system shall use a modular architecture that separates parsing, graph construction, analysis and reporting.

**NFR-009:** New analysis rules shall be implementable without requiring substantial modifications to unrelated modules.

**NFR-010:** Core components shall have appropriate automated tests.

## 4.4 Portability

**NFR-011:** The system shall be developed using standard C++20 features and supported third-party libraries.

**NFR-012:** The application shall be designed to run natively on Windows and to support Linux distributions and other operating systems in future releases.

## 4.5 Usability

**NFR-013:** The application shall provide a straightforward command-line interface.

**NFR-014:** Analysis results shall be understandable to developers who are not familiar with compiler internals.

**NFR-015:** Each finding shall contain sufficient contextual information to allow manual verification.

## 4.6 Accuracy

**NFR-016:** The system shall distinguish between confirmed findings and potential issues requiring developer verification.

**NFR-017:** The analysis engine shall avoid presenting unresolved dynamic relationships as confirmed dependencies.

**NFR-018:** Analysis rules shall be evaluated against manually verified test cases.

# 5. External Interface Requirements

## 5.1 Command-Line Interface

The system shall provide a command-line interface.

Example usage:

```bash
scars analyze ./project
```

Analyze a specific file:

```bash
scars analyze ./src/index.ts
```

Generate a JSON report:

```bash
scars analyze ./project --format json --output report.json
```

Filter findings:

```bash
scars analyze ./project --severity high
```

Display complexity information:

```bash
scars analyze ./project --metrics
```

## 5.2 JSON Output Interface

The system shall generate structured analysis reports.

Illustrative output:

```json
{
  "project": "sample-project",
  "files_analyzed": 25,
  "functions_identified": 120,
  "findings": [
    {
      "rule": "UNUSED_VARIABLE",
      "file": "src/user.ts",
      "line": 15,
      "severity": "medium",
      "description": "Variable declared but never referenced."
    }
  ]
}
```

# 6. System Constraints and Assumptions

## 6.1 Constraints

1. The core analysis engine shall be implemented in C++20.
2. Initial language support shall be restricted to JavaScript and TypeScript.
3. The initial release shall prioritize statically identifiable program relationships.
4. Dynamic language features may prevent complete resolution of certain function calls and variable dependencies.
5. The system shall not claim complete program correctness or guarantee the detection of every possible defect.
6. Automatic source-code rewriting shall remain outside the initial release scope.

## 6.2 Assumptions

1. The input repository contains readable source files.
2. Supported source files use JavaScript or TypeScript syntax.
3. The system has sufficient memory and storage to process the target repository.
4. The user has permission to analyze the supplied source code.
5. Third-party parser libraries and their language grammars are available during development.

# 7. Proposed System Architecture and Technologies

| Component | Proposed technology |
|---|---|
| Core implementation | C++20 |
| Build system | CMake |
| JavaScript parser | Tree-sitter JavaScript grammar |
| TypeScript parser | Tree-sitter TypeScript grammar |
| AST processing | Tree-sitter syntax trees |
| Intermediate representation | Custom C++ data structures |
| Graph representation | Custom adjacency-list structures |
| Graph algorithms | Custom implementations / Boost Graph Library |
| Testing | GoogleTest |
| Benchmarking | Google Benchmark |
| Serialization | nlohmann/json |
| Version control | Git |

Tree-sitter will provide the initial syntax parsing infrastructure. Additional semantic analysis will be implemented separately because syntax trees alone do not resolve every symbol, type or cross-file dependency.

Where necessary, the TypeScript compiler's semantic information may be integrated through an optional metadata interface in a later iteration.

# 8. Testing and Validation Requirements

## 8.1 Unit Testing

Individual modules shall be tested independently.

Tests shall cover:

- Source file ingestion.
- AST node identification.
- Symbol extraction.
- CFG construction.
- Call Graph construction.
- Data-flow analysis.
- Static analysis rules.
- Report generation.

## 8.2 Integration Testing

The system shall be tested using complete JavaScript and TypeScript projects.

Integration tests shall verify that source ingestion, parsing, graph construction and analysis operate together correctly.

## 8.3 Validation

Findings shall be compared against manually verified expected results.

The system shall be evaluated using representative code samples containing known examples of:

- Unused variables.
- Unreachable statements.
- Redundant computations.
- Dead assignments.
- Recursive functions.
- Complex control-flow structures.

## 8.4 Performance Testing

The system shall be evaluated using repositories of different sizes.

Measurements shall include:

- Parsing time.
- AST construction time.
- Graph construction time.
- Analysis execution time.
- Total execution time.
- Memory consumption.

# 9. Project Development Plan

The initial development is divided into six phases.

| Phase | Activities | Expected outcome |
|---|---|---|
| 1 | Environment setup, CMake and parser integration | Working source parser |
| 2 | AST processing and intermediate representation | Normalized program representation |
| 3 | CFG and Call Graph construction | Program graph infrastructure |
| 4 | Static analysis implementation | Initial analysis rules |
| 5 | Optimization recommendations and reporting | Functional analyzer |
| 6 | Testing, benchmarking and evaluation | Validated project and research results |

An estimated development duration of 6–10 weeks is proposed, depending on the depth of semantic analysis and the complexity of the target repositories.

# 10. Acceptance Criteria

The initial release shall be considered acceptable when the following conditions are satisfied:

1. The system can accept and analyze JavaScript and TypeScript project directories.
2. The system can generate ASTs for supported source files.
3. The system can construct CFGs for supported function constructs.
4. The system can construct Call Graphs for statically identifiable function relationships.
5. The system can identify at least four categories of static analysis findings.
6. The system can calculate cyclomatic complexity for supported functions.
7. The system can generate structured JSON analysis reports.
8. The system can continue processing unaffected files when individual files contain parsing errors.
9. The system has automated unit and integration tests.
10. The system has been evaluated using representative real-world repositories.

# 11. Future Enhancements

The following capabilities are outside the mandatory initial release but may be considered for subsequent development.

## 11.1 Reinforcement Learning-Based Optimization

Investigate the use of reinforcement learning to select or rank candidate program transformations.

The proposed approach may involve:

- Defining program optimization as a sequential decision-making problem.
- Representing program states using extracted program features or graph representations.
- Defining valid optimization transformations as actions.
- Designing reward functions around correctness, performance and code quality.
- Comparing learned strategies against conventional optimization heuristics.

Any generated transformation must preserve program behaviour, with correctness checked through appropriate validation.

## 11.2 Advanced Program Analysis

Future versions may incorporate:

- Interprocedural data-flow analysis.
- Points-to analysis.
- Alias analysis.
- Taint analysis.
- Symbolic execution.
- More advanced dependency analysis.

## 11.3 Automated Optimization

The system may eventually support controlled source-code transformations with:

- Before-and-after comparison.
- Correctness validation.
- Performance benchmarking.
- Rollback capabilities.

## 11.4 Additional Language Support

Additional language frontends may be introduced, including C++, Java and Python.

# 12. Research and Experimental Evaluation Direction

Although SCARS is primarily a software engineering system, its implementation provides a foundation for empirical research.

Potential research questions include:

**RQ1:** How accurately can graph-based program representations identify selected code quality and optimization issues in JavaScript and TypeScript applications?

**RQ2:** What is the computational overhead associated with constructing ASTs, CFGs and Call Graphs for repositories of different sizes?

**RQ3:** How effective are conventional static analysis techniques in identifying optimization opportunities in real-world software projects?

**RQ4:** Can reinforcement learning improve the selection of valid optimization transformations compared with conventional heuristic-based approaches?

Potential evaluation metrics:

| Dimension | Metrics |
|---|---|
| Detection accuracy | Precision, recall and F1-score |
| Performance | Execution time and memory consumption |
| Scalability | Analysis time against repository size |
| Graph construction | Nodes, edges and construction time |
| Recommendation quality | Acceptance rate and correctness |
| Optimization effectiveness | Execution time and resource usage before and after transformation |

Research experiments shall use controlled datasets, clearly defined baselines and reproducible configurations.

# 13. Conclusion

SCARS is intended to provide a modular foundation for static program analysis and optimization research.

By implementing the system in C++ and initially targeting JavaScript and TypeScript applications, the project combines systems programming with compiler technology and practical software engineering.

The proposed system will move beyond simple source-code inspection by constructing internal program representations, analyzing control flow and function dependencies, and identifying potential optimization opportunities.

Its modular architecture will also provide opportunities for future investigations into intelligent program optimization, including reinforcement learning.

The initial emphasis will remain on building a reliable, testable and measurable static analysis engine before introducing more advanced automated optimization techniques.