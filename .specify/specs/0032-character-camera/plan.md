# Plan: 0032 - Character camera (M29 / Phase 13e-camera)

Status: COMPLETE (2026-12-04; T000-T005 delivered through PR#189-PR#195, T005 verified by 0033:T000; opened by 0032:T000 after M28's verified delivery; was DRAFT) — prepared by 0031:T005 from the approved M29 reservation (ADR-0024); T000 obtained the human's architecture approval, [ADR-0029](../../../docs/decisions/ADR-0029-character-camera.md), and re-split the implementation into T001, T001a, T002 and T003 (IDs and R1-R8 preserved). T001+ implement only what ADR-0029 approves.

## Authority and starting boundary

[ROADMAP](../../../ROADMAP.md) owns priority, [MILESTONES](../../../MILESTONES.md) the stage order and dependencies, [PROJECT_STATUS](../../../PROJECT_STATUS.md) the checkpoint, [spec](spec.md) the requirements, [tasks](tasks.md) the atomic state and evidence, [research](research.md) the source facts and unselected options. Starting boundary: the M28 character, its fixed reference yaw, the unchanged editor view in Play, and no camera component or general physics query (research baseline).

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this feature's spec, the selected task and its prerequisite delivery record, then verify the predecessor with `scripts/verify_delivery.ps1 -Pr <n>`. Never start an implementation task before T000's delivery; never infer approval from this draft.

## T000 decision packet and architecture gate

T000 presents the six decision areas of the spec's Architecture approval boundary, each with options against the then-current source, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses and revisit criteria, as AskUserQuestion-style forms for the human. It cites official references (Cinemachine and Unreal spring-arm documentation, the Jolt query documentation at the installed 5.6.0 version) with URL and access date, records the human's exact answers as a new ADR (expected ADR-0029) with the amendments they need (ADR-0013 queries, ADR-0028 yaw/reference direction, ADR-0009/0025 if a camera is saved), re-splits T001-T003 to the approved design preserving IDs and R1-R8, and states whether a gamepad is available for T004. Documentation only.

## Implementation boundaries (fixed by T000, ADR-0029)

### T000 - Research, decision packet and architecture approval (documentation only)
### T001 - The Jolt-free `cast_sphere` query on `PhysicsBackend` (ADR-0029 section 3), real-backend tests
### T001a - `ecs::Camera`, its tolerant scene entry and the editor authoring surface (Add Component, Inspector section, undo) (ADR-0029 section 1)
### T002 - `simulation::CameraSystem`: look, follow damping, pull-in and return, the camera yaw as the character's reference (CPU tested against the real physics backend) (sections 2, 3, 5)
### T003 - Play integration: tick order, the follow camera rendering/picking in Play, the editor view untouched at Stop, the extended course (sections 4, 5, 6)
### T004 - Real-editor acceptance (keyboard and mouse; gamepad `look` waived by the human on 2026-12-04)
### T005 - Convergence and next reservation (M30 / 0033 playable walking skeleton)

Each is bounded by the spec's non-goals and ADR-0029; none exists in code before T000's approved delivery.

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

Add compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (a new public header, a new physics query and a scene-format change are such risks), recording the reason; run Tidy on changed units and Format before Ready; full current-head CI still runs the protected matrix.

### V-GUI — Real editor scenarios and logs

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS, project folder, gamepad and settings; capture full logs through clean shutdown; drive keys only into a window confirmed in front. Matrix (to be refined by T000): (1) Play the course and watch the follow while walking, jumping and stopping; (2) `look` orbits within limits and the walking direction follows the approved rule; (3) walls, a corner and a low ceiling do not clip the camera and it recovers; (4) Pause freezes the camera with the character, Step advances both, Stop restores the editor view and the scene exactly; (5) regression of the editor in each tab (picking, gizmos, framing, orbit, undo/redo, import, authoring, resize, minimize/restore, Input panel, M28 character scenarios); (6) approved measurements. A scenario that cannot be driven (gamepad, two keys) stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
