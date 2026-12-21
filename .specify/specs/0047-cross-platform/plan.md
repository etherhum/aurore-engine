# Plan: 0047 - Cross-platform foundations

Status: APPROVED (2026-12-21) — [decision batch](spec.md#decisions)

## Registration boundary

In the registration PR, record the answers and update the constitution with a version bump,
dated changelog and ADR references. Section 3 adds native arm64 macOS as a development and
CPU test target alongside primary Windows 11. Section 6 specifies ASan and analysis on each
applicable code platform, the full Windows matrix plus Mac checks at convergence, and
unchanged real GPU acceptance. Keep the existing rules until the relevant cutover.
Amend ADR-0001, ADR-0039 and ADR-0043 for these choices. Update the execution index,
feature catalog, roadmap and generated checkpoint only in the registration PR.
No live runner installation, engine change or task completion in that PR.

## Order and ownership

- **T001–T003.** Establish host selection, inventory Windows tests and probe the Mac.
  The current CI stays in effect until T004a adds the Mac job. First prove selection on fixtures and preserve
  old ledgers. Apply explicit host tags only when the selector and verifier understand them.
  Before T001, execute in file order. T001 itself remains a Windows task.
  T002 keeps `aurore_engine` for Windows applications. The editor logic and
  `aurore_cpu_tests` link `aurore_engine_cpu`. Host compiler and watcher tests
  have a separate executable so T006 can supply native tools. Generate the
  [inventory](../../../scripts/test_inventory.ps1) for each build. Compare CTest
  names and labels across the split and review changes of target separately.
- **T004a.** Add a hosted Mac job as soon as the core builds, so that Windows work cannot break it unnoticed.
  Every code PR then runs both platforms until T016.
- **T004–T007.** Separate neutral targets in [engine](../../../engine/CMakeLists.txt),
  [tests](../../../tests/CMakeLists.txt) and tooling. Build portable CPU slices without
  the Vulkan backend. Verify Mac process execution, hot reload, generated layouts and actual libraries.
- **T008–T010.** Keep [platform](../../../engine/platform/CMakeLists.txt) the only engine owner of
  native window and input integration. RHI borrows the platform surface descriptor.
  Preserve Win32 input. Prove Mac window and dialogs without waiting for Metal.
  Give the Mac sample its own private source path for the T017 diagnostic.
- **T011–T013.** Validate RHI drawing primitives, then the ImGui renderer, then switch the editor.
  Baseline the old UI before cutover. Use [the code map](../../../docs/architecture/code-map.md)
  to identify every native execution and texture consumer. No feature flag that leaves a second renderer behind.
- **T014–T017.** Exercise local automation against a fixture, reconcile case inventories and
  complete CI on both hosts. T015a extends the hosted Mac checks and T015b tests the classifier.
  Prove the aggregate gate on both platforms before T016 lets a change skip one of them.
  Test a Mac-only change in a real subsequent PR.
- **T018.** Reconcile code, spec, ADRs and tasks, verify the demo on both hosts and check all gates.

Use only `any`, `windows` and `mac`. Record GPU and interactive requirements under validation.
A task's host identifies where its hands-on work runs. A shared change still requires evidence
from both systems, collected via CI or separate checks at the same revision. Before cutover,
use the existing Windows delivery lane and record native checks separately. A task may
proceed on its own host only when prerequisites and explicit acceptance remain satisfied.
A failed probe stops dependent tasks. Do not swap compilers, ports or backend policies silently.

## Validation

- **W.** Run `./scripts/dev.ps1 configure`, `build`, affected `test -Label` and the changed path.
  Preserve MSVC Debug, both Releases, clang-asan, clang-ubsan and analysis. Include real
  Windows CLI and interactive checks when their contracts change.
- **G.** Follow [live-editor-check](../../../.agents/procedures/live-editor-check.md) in a
  temporary Sandbox. Run all registered golden cases, hidden GPU tests for Vulkan changes,
  review each log through teardown and investigate every discrepancy. Capture actual
  window UI separately. Compare timings and memory on the same host, scene, view and build.
- **M.** Proposed `./scripts/dev.sh configure|build|test` on arm64 with `macos-debug`,
  `macos-release`, `macos-asan` and an analysis database. Record OS, SDK, compiler, native
  architecture, triplet, Slang version and digest, peak memory, elapsed time and cache state.
  Run without an installed Vulkan SDK. Test setup failures, fresh and cached installs,
  non-ASCII and space-containing paths, case-sensitive paths and Git LFS checkout.
  Compare case names and labels against a generated Windows inventory on the same source.
- **P.** Use PowerShell 7 state, generation, delivery and scope fixtures and their rejection
  cases on both hosts when available. Run `verify_project_state.ps1 -CheckTracked` and
  `update_state.ps1 -Check`. Verify old ledgers and exact-head recovery. No real merges in fixtures.
- **C.** Exercise applicable jobs, negative fixtures and the protected PR gate.
  Prove on a Mac-only code PR and on a docs PR that no Windows job starts.
  Run both full matrices on the final convergence commit. Verify the SHA before delivery.
  Preserve evidence in the owning PR, including exclusions, head, tool versions and logs.

## Human demo

1. On the M2 Pro, start from a fresh LFS checkout. Run the new POSIX configure, build and test
   commands. Show the arm64 case report, one Jolt simulation, a scene round trip, compiled
   Metal library lookup and a CLI request to a same-user test endpoint.
2. Run the Mac platform sample. Resize the window, change scale, capture and release input,
   reconnect a controller, open and cancel a dialog and quit cleanly. The sample needs a
   graphical session. No Metal device or rendered editor is implied.
3. Show the Mac-only PR checks without a Windows job and the selector choosing an eligible
   task while preserving blocked work. Show a mixed-change fixture failing without Windows.
4. On Windows, run `./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json`.
   Inspect both docked views, glyph updates, gizmos and previews through resize and Play/Stop.
   Show full golden results, validation logs, UI captures and the performance comparison.
   Review the full dispatch for that head and the remaining M47–M49 GPU work.
