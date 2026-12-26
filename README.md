# Advanced-PLM

**Advanced-PLM** is a desktop hardware & software engineering management application built with **C++20** and **Qt 6 Widgets**.

It operates directly on a project folder on disk (**PLM-as-Code**), storing every structured item as an isolated, deterministic **YAML (`.yaml`)** file and documentation in **Markdown (`.md`)**, backed by an ephemeral local **SQLite** index (`.plm-cache/index.sqlite`, ignored in `.gitignore`). This guarantees clean **Git** diffs with minimal merge conflicts and complete auditability in any code editor.

## Key Capabilities

- **Multilingual Native Desktop UI:** Clean native OS look-and-feel (`QPalette` / native system theme, light & dark modes) with **English (`en_US`)** by default and built-in **Brazilian Portuguese (`pt_BR`)** selectable under **Settings → Language**.
- **Hierarchical Projects & Subprojects with Roll-Up:** Nested subprojects (`subprojects/<slug>/`) inherit disciplines, subsystems, sprints, workflow statuses, and FMEA rating scales from their parent project, while rolling up Tasks, Requirements, Tests, FMEA items, and Milestones to parent project views (`Include Subprojects`).
- **Dedicated Artifact Editor Tabs & Detached Windows:** Double-clicking or creating any Work Item, Requirement, Test Case, or FMEA Failure Mode opens a spacious dedicated editor tab (or detached side-by-side window) with required-field (`*`) validation, field guidance captions, traceability links, file attachments, and review comments.
- **Tasks & Work Items:** Hierarchical parent-child tree with live dependency badges (`Blocks` / `Blocked by`) + interactive **Kanban Board**, Sprint filtering, effort tracking, acceptance checklists, and an objective priority score calculator.
- **Requirements Specification (Document View & Hierarchy Tree):**
  - **Document View:** Continuously readable, hierarchically numbered engineering specification (`1.`, `1.1`, `1.1.1`) with interactive Document Outline, inline traceability & coverage status, and Markdown/HTML export.
  - **Hierarchy Tree:** Multi-column nested requirement tree with verification methods and test coverage badges.
- **3-Stage Test Management & Execution Workbench:**
  1. **Test Specification:** Nested Test Suites and Test Cases with preconditions, required equipment, and ordered steps.
  2. **Test Plans & Builds:** Define release/prototype Builds (Hardware & Firmware revisions) and assign Test Cases via a checkable suite tree.
  3. **Execute Tests:** Step-by-step Test Runner with build-colored execution tree, serial/unit tracking, measured values per step, evidence attachments, and one-click linked Defect creation.
- **Failure Mode & Effects Analysis (FMEA):** 3-level hierarchical tree (`Worksheet → Component → Failure Mode`) with guided 1–10 Severity, Occurrence, and Detection scale descriptions, automatic **RPN** and **Action Priority (`High` / `Medium` / `Low`)**, and post-mitigation re-evaluation.
- **Bidirectional Traceability & Suspect Links:** Semantic SHA-256 + version tracking automatically flags downstream links as **Suspect** whenever an upstream artifact changes, with global impact review and audit sign-off.
- **Project Lifecycle Guide, Milestones & Baselines:** Toggleable, non-blocking phase guide with live readiness checks, milestone progress tracking, and frozen **Baselines with Diff** comparison.

## Build & Run

### Prerequisites
- CMake >= 3.22, Ninja, C++20 compiler (GCC / Clang / MSVC)
- Qt 6 (`Core`, `Gui`, `Widgets`, `Sql`, `Test`, `LinguistTools`)
- `yaml-cpp`

### Compile & Run Automated Tests
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### Launch Application
```bash
./build/advanced-plm
# Or open a project folder directly:
./build/advanced-plm /path/to/MyProject
```
