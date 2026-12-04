# Plan: 0033 - Playable walking skeleton (M30 / Phase 13f-walking-skeleton)

Status: DRAFT (2026-12-04) — prepared by 0032:T005 from the approved M30 reservation (ADR-0024). Only product scope is approved; T000 obtains the approval of the starter scene and any technical choice before any implementation. M29 (0032) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Authority and starting boundary

[ROADMAP](../../../ROADMAP.md) owns priority, [MILESTONES](../../../MILESTONES.md) the stage order and dependencies, [PROJECT_STATUS](../../../PROJECT_STATUS.md) the checkpoint, [spec](spec.md) the requirements, [tasks](tasks.md) the atomic state and evidence, [research](research.md) the source facts and unselected options. Starting boundary: the delivered M24 and M26-M29 stages (colliders, Play/Stop, input actions, the character, the follow camera), the committed `character_course.json` and the Sandbox meshes, materials and environment (research baseline).

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this feature's spec, the selected task and its prerequisite delivery record, then verify the predecessor with `scripts/verify_delivery.ps1 -Pr <n>`. Never start an implementation task before T000's delivery; never infer approval from this draft.

## T000 decision packet and approval gate

T000 presents the six decision areas of the spec's Architecture approval boundary, each with options against the then-current source, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses and revisit criteria, as AskUserQuestion-style forms for the human. It verifies the Sandbox content (licences in `projects/Sandbox/Assets/README.md`, mesh sizes, materials) and walks the delivered stages on the existing course to list real integration gaps, records the human's exact answers (as a new ADR, expected ADR-0030, only if a technical decision or an amendment needs one), re-splits T001-T003 to the approved design preserving IDs and R1-R6, and states whether a gamepad is available for T004. Documentation only.

## Implementation boundaries (to be fixed by T000)

### T000 - Research, decision packet and approval (documentation only)
### T001 - The starter scene content (committed scene, generated or authored as approved) and its CPU tests
### T002 - Approved integration fixes found by T000 or T001 (may be empty and closed as such with the human's approval)
### T003 - Editor entry to the starter scene and the acceptance course, if approved
### T004 - Real-editor acceptance of the slice
### T005 - Convergence, the playable-character block closure and the next-stage choice (M31 or the deferred M23/M25)

Each is bounded by the spec's non-goals; none exists in code before T000's approved delivery.

## Validation protocols

### V-DOC — Documentation and readiness

```powershell
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
pwsh -NoProfile -File scripts/verify_delivery.ps1 -Pr <n> -Json
```

Expect native zero exits and consistent selected-task/dependency/approval/checkpoint state; review local Markdown targets and cross-document IDs/stage order against their owners; obtain actual current-head documentary CI (scope/state/quality-gate; engine jobs not applicable only for a truly documentation-only delta).

### V-CODE — Behavioral and applicable quality checks

One relevant local Debug preset, the affected behavioral tests and the task's changed-path editor smoke in the x64 Visual Studio developer shell (set `VCPKG_ROOT=C:\vcpkg` again after entering it, because the shell points it at Visual Studio's bundled copy):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks, recording the reason; run Tidy on changed units and Format before Ready; full current-head CI still runs the protected matrix.

### V-GUI — Real editor scenarios and logs

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS, project folder, gamepad and settings; capture full logs through clean shutdown and check that they show the scenario's activity (scene load, Play session, captures, picks); drive keys only into a window confirmed in front. Matrix (to be refined by T000): (1) open the starter scene; it draws, lights and loads without unexplained warnings; (2) Play: walk, jump and look around every part of it through the follow camera; (3) walls, props and corners stop the character and do not clip the camera; (4) Pause/Step/Stop with the scene and editor view restored exactly; (5) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, Input panel, the character course); (6) approved measurements. A scenario that cannot be driven (gamepad, two keys) stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
