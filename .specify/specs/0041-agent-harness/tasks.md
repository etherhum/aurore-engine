# Tasks: 0041 - Agent harness

Milestone: M40
Feature-ID: F4101
Status: APPROVED (2026-12-12: ADR-0040 decision batch; prepared by 0040:T005)

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T004a, T004b, T008. T005-T007 moved to [0042](../0042-editor-automation/tasks.md) as T005a-T005c (2026-12-13, [ADR-0041](../../../docs/decisions/ADR-0041-agent-agnostic-workflow.md)).
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0040; `docs/architecture/code-map.md` for the editor slice.
- **Gates:** none beyond ADR-0040's batch (spec.md "Execution rule").

## Atomic tasks

- [x] T001 — Build the editor's ImGui-free logic once, as a library.
  Weight: heavy
  Depends on: 0040:T005
  Requirements: spec.md R1; ADR-0040 Decision 6.
  Scope: `editor/CMakeLists.txt` (an `aurore_editor_core` static library for the ImGui-free sources, linked by `aurore_editor`); `tests/CMakeLists.txt` (link the library instead of compiling `../editor/*.cpp`); no source behavior change.
  Read: common read set; `editor/CMakeLists.txt`; `tests/CMakeLists.txt` lines with `../editor/`; the code map's editor rows.
  Acceptance: each editor logic file compiles once; `aurore_tests` links `aurore_editor_core`; all tests pass; the editor starts and renders as before.
  Validation: V-CPU (full `ctest`), V-LIVE smoke, V-CI.
  Evidence: 2026-12-12, Windows 11, msvc-debug, branch `feature/0041-editor-core` from main `8ed548b`.
  - `editor/CMakeLists.txt` defines `aurore_editor_core` (the 39 sources the tests compiled, all ImGui-free; ImGui appears only in comments), linked by `aurore_editor` (13 own sources) and `aurore_tests`; root CMake adds `editor/` when the editor or the tests are built.
  - `compile_commands.json`: 52 editor sources, each compiled once (before: 39 twice). Build clean; `ctest --preset msvc-debug` 1244/1244.
  - `-DAURORE_BUILD_EDITOR=OFF`: configure and `aurore_editor_core` build pass with no editor executable.
  - Live: the editor on a temp Sandbox copy ran 20 s and rendered the scene; its log has no validation, error or warning line (only `validation=true`).
  PR: [#264](https://github.com/etherhum/aurore-engine-archive/pull/264) (sole owned PR).

- [x] T002 — Move the editor state and frame steps out of `main()` into `EditorApp`.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2.
  Scope: `editor/main.cpp`, a new `editor/editor_app.{hpp,cpp}`; the lambdas become methods; no behavior change.
  Read: common read set; `editor/main.cpp` in ranges; the panels' entry points it calls.
  Acceptance: `main()` only parses arguments, builds `EditorApp` and runs it; the editor behaves as before (scene edits, undo, Play, import, save/load), with a clean validation log.
  Validation: V-CPU, V-LIVE (the editor scenarios above), V-CI.
  Evidence: 2026-12-12, Windows 11, RX 7900 XTX, msvc-debug, branch `feature/0041-editor-app` from main `6f52161`, head `7e1a93d`.
  - `editor/editor_app.{hpp,cpp}` hold the state as members in `main()`'s declaration order (same construction and destruction order), the lambdas as methods with the same names, `frame()` and `shutdown()`; `main.cpp` (1712 to 77 lines) parses the arguments, opens the project and runs `EditorApp`; start-up failures still exit 1, a bad argument 2.
  - Build clean with no new warning; `ctest --preset msvc-debug` 1244/1244; clang-tidy (clang-analysis) on the changed units passes; format check passes.
  - Live run 1 (`%TEMP%\aurore-live-20261212-132420`): Create Entity then Undo, viewport pick of the cube (gizmo, Inspector), Play (input panel, PLAYING) then Escape and Stop (scene restored), Save, Load, the Lit view, window close; log ends `Editor exiting cleanly`, device and instance destroyed.
  - Live run 2 (`%TEMP%\aurore-live-20261212-132612`): File > Import Mesh through the OS dialog (145 entities, 123 primitives), Undo, File > Quit. Both logs have no VUID, validation, error or warning line; stderr empty.
  PR: [#265](https://github.com/etherhum/aurore-engine-archive/pull/265) (sole owned PR).

- [x] T003 — Route menu commands and shortcuts through a command registry with one result type.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3.
  Scope: `editor/command_registry.{hpp,cpp}` in `aurore_editor_core`; `MenuCommand` dispatch, shortcuts and the panels' actions; the existing result types and status channels converge on `CommandResult`.
  Read: common read set; `editor/menu_bar.{hpp,cpp}`; the result types the audit lists (`main.cpp` status channels).
  Acceptance: every menu item and shortcut runs a registered command; `list` returns each name and argument schema; disabled commands report why; tests cover dispatch, arguments and results.
  Validation: V-CPU (new registry tests), V-LIVE (menus and shortcuts), V-CI.
  Evidence: 2026-12-12, Windows 11, RX 7900 XTX, msvc-debug, branch `feature/0041-command-registry` from main `c4477ee`, head `da4e45b`.
  - `editor/command_registry.{hpp,cpp}` (core): `CommandRegistry` (name, JSON Schema arguments, `enabled` with a reason, `execute`), `CommandResult` (status, message, data), `commands.list`. `menu_bar` registers the 21 menu commands under stable names; the file commands take an optional `path`. Menu, Ctrl+Z/Y/D/P, F, Escape, the Hierarchy header buttons and the Scene panel's Save/Load run through `EditorApp::run_command`; operations return `CommandResult` and `EditorApp::report` is the one status line.
  - Build clean; `ctest --preset msvc-debug` 1261/1261 (17 new: registry dispatch, argument validation, disabled reasons, results, schemas, listing, menu names, path arguments, refusals); clang-analysis build and clang-tidy on the changed units pass; format passes.
  - Live (`%TEMP%\aurore-live-20261212-135216`): Hierarchy Create Entity, Create Point Light and Undo; Ctrl+Z, Ctrl+Y, Ctrl+D, F; Ctrl+P, then Save during Play (refused "Stop Play first"), Escape stops; Save, Load; Create > Terrain twice (the second refused); Escape closes cleanly. The status line showed each result; the log has no VUID, validation or error line; stderr empty.
  PR: [#266](https://github.com/etherhum/aurore-engine-archive/pull/266) (sole owned PR).

- [x] T004 — Open a scene by flag, add New Scene, and log to a file and a ring buffer.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4.
  Scope: `editor/editor_args.*` (`--scene`, `--log-file`); a `scene.new` command and File > New Scene; `engine/core` logging (a file sink and an in-memory ring buffer with sequence numbers).
  Read: common read set; `editor/editor_args.cpp`; `engine/core/src/logging.cpp`; `editor/demo_scene.cpp`.
  Acceptance: `--scene` opens that scene instead of the demo scene; New Scene empties the scene through the history rules; `--log-file` holds every line; the ring buffer returns lines after a sequence number; tests cover parsing, the sink and the buffer.
  Validation: V-CPU, V-LIVE (flags and New Scene), V-CI.
  Evidence: 2026-12-12, Windows 11, RX 7900 XTX, msvc-debug, branch `feature/0041-session-entry` from main `49f48ff`, head `626cbb7`.
  - `editor_args`: `--scene` and `--log-file` (next argument or `=`; repeated, empty or missing values refused). `EditorApp::run()` loads `--scene` (a failure tears down and exits 1). `core` logging: one shared sink to the console, a `LogRing` of the last 4096 numbered lines (`Log::lines_after`) and the optional file (path-based, flushed per line). File > New Scene is the registry command `file.new_scene` (named like the other File commands, not `scene.new`): an empty scene committed like a load (selection dropped, history cleared), refused in Play, Save target `Assets/Scenes/untitled.json`.
  - Build clean; `ctest --preset msvc-debug` 1269/1269 (8 new: flag parsing, ring order, drop and cap, category lines, file sink, empty-scene commit); clang-tidy passes (102 units); format passes.
  - Live (`%TEMP%\aurore-live-20261212-162115`): `--bogus` exit 2; a missing `--scene` exit 1 after a clean teardown (the first version left 13 Vulkan objects alive and was fixed); `--scene Sandbox/Assets/Scenes/sky_scene.json --log-file session.log` opened that scene, and the file equals the console (190 lines, no difference); File > New Scene, Create Entity, Save wrote `untitled.json`; Escape closed cleanly. No VUID, validation or error line; stderr empty.
  PR: [#267](https://github.com/etherhum/aurore-engine-archive/pull/267) (sole owned PR).

- [x] T004a — Make the workflow agent-agnostic.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R8; ADR-0041 Decisions 1, 2 and 4.
  Scope: move the protocols, roles and procedures from `.claude/` to `.agents/` (`protocols/`, `roles/`, `procedures/`) and leave adapters of a few lines for Claude Code, opencode, Codex (`AGENTS.md`), Cursor and Copilot; `scripts/dev.ps1 configure|build|test|tidy|format|editor`, which enters the Visual Studio and vcpkg environment itself; `AGENTS.md`, `CLAUDE.md`, the constitution's adapter row and the docs that name the old paths.
  Read: common read set; ADR-0041; `.claude/commands/*.md`, `.claude/agents/*.md`, `.claude/skills/*/SKILL.md`; `.opencode/`; `AGENTS.md` sections 0, 1, 10, 14 and 15; `docs/setup/toolchain.md`.
  Acceptance: every rule text exists once, under `.agents/`; each tool's adapter points there; `scripts/dev.ps1 build` and `test` work from a plain PowerShell; the state, link and contract checks pass; a fresh agent following `AGENTS.md` reaches `.agents/protocols/next.md` and the build command without other knowledge.
  Validation: V-DOC (state, links, contracts), `scripts/dev.ps1 build` and `test` from a plain shell, V-CI.
  Evidence: 2026-12-13, Windows 11, RX 7900 XTX, branch `feature/0041-agent-agnostic` from main `ec325a4`, head `5d1ff1d`; the human's decision batch recorded as ADR-0041 (`07aba18`).
  - `.agents/` holds the protocols (next, objective), 8 roles and 2 procedures once; `.claude/commands`, `agents` and `skills` are pointer adapters; `AGENTS.md` (sections 1, 10, 14, 15), `CLAUDE.md`, the README, the constitution's adapter row and the state checker name `.agents/`. 0041:T005-T007 moved to 0042:T005a-T005c (R5-R7 to R9-R11).
  - `scripts/dev.ps1` from a plain shell without Visual Studio paths: `shell` found `cl`, `clang-cl` and `C:\vcpkg`; `configure`, `build`, `test` (1269/1269) and `format` passed; `editor -Scene Assets/Scenes/terrain_scene.json` (waiting, then `-Detach`, which now starts through WMI so the caller's pipe is not held) opened the scene and closed cleanly with no validation line.
  - State checker consistent; project-state fixtures 52/52; CI-scope fixtures 59/59; code map up to date.
  PR: [#268](https://github.com/etherhum/aurore-engine-archive/pull/268) (sole owned PR).

- [x] T004b — Isolate hot-reload test intermediates across concurrent runners.
  Weight: light
  Depends on: T004a
  Requirements: ADR-0039 Decision 5, daily CI failure 49101084776 on main.
  Scope: isolate slangc outputs for the three watcher tests without changing production behavior.
  Read: common read set; tests/test_hot_reload_watcher.cpp, tests/test_scratch.hpp, shader_system compiler and watcher paths.
  Acceptance: concurrent copies pass with shared temp storage and leave no new compiler artifacts behind.
  Validation: msvc-debug build, shader_system tests, overlapping watcher runs, V-CI.
  Evidence: 2026-12-13 Windows, 722d12d, scripts/dev.ps1 configure, build and test -Label shader_system passed (52/52) on msvc-debug. Changed-file clang-format passed. Four simultaneous build/msvc-debug/tests/aurore_tests.exe "[hot_reload]" processes with TMP and TEMP set to one empty directory failed 4/4 on 4138d0e (slangc log collisions, nine compiler artifacts left), then passed 4/4 (12 cases, 40 assertions, no compiler artifacts) with WatchFiles in tests/test_hot_reload_watcher.cpp.
  PR: [#269](https://github.com/etherhum/aurore-engine-archive/pull/269) (sole owned PR).

- [x] T008 — Converge M40 and give the human demo.
  Weight: heavy
  Depends on: T004b
  Requirements: spec.md exit criteria; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; the full-matrix run on the converging head; the code map regenerated; docs (overview, known issues, debt) checked.
  Read: common read set; T001-T004a evidence.
  Acceptance: R1-R4 and R8 hold with evidence (R5-R7 moved to 0042, ADR-0041); the full matrix passes on this head; the demo steps are written for the human.
  Validation: V-DOC, full matrix (`gh workflow run CI --ref <branch>`), V-CI.
  Evidence: 2026-12-13 Windows, RX 7900 XTX, bf2c642. MSVC Debug configure/build and test -Label editor passed 522/522 outside the sandbox (two material creation tests failed in the sandbox). Changed-file clang-format passed.
  - Convergence against spec, plan and T001-T004b: R1 shared aurore_editor_core, R2 EditorApp lifecycle, R3 registry (22 menu commands plus commands.list), R4 flags, New Scene and numbered logging, R8 shared protocols and dev.ps1. Widget-local edits remain direct as recorded in T003's plan. ADR-0041 moves R5-R7 to M41. Reviewed overview, code map, issues and debt. No renderer or performance change.
  - Live [demo](plan.md#human-demo), %TEMP%/aurore-live-20261213-133014/editor.log: sky_scene.json reloaded, File > New Scene, Create Entity, Save, Escape. untitled.json held one entity, sky_scene.json hash unchanged. "Editor exiting cleanly", validation enabled, no warnings, errors or VUIDs.
  - Regression in plan.md: %TEMP%/m40-16947505/editor.log, 523-byte target. "New scene failed: path longer than 511 bytes" was the expected editor error. Three cubes, Sun and editor_scene.json remained, clean shutdown, no validation messages. Separate project-open limitation recorded in KI-0023.
  PR: [#270](https://github.com/etherhum/aurore-engine-archive/pull/270) (sole owned PR).
