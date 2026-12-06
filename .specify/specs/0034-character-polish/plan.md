# Plan: 0034 - Character polish (M31 / Phase 13g-character-polish)

Status: COMPLETE (2026-12-05, PR#203-PR#208; opened by 0034:T000 after M30's verified delivery; was DRAFT; T000 obtained the human's decisions, recorded as [ADR-0031](../../../docs/decisions/ADR-0031-character-body-facing.md) (ACCEPTED): a blocky body of three built-in cubes as children of the player with a Steel visor at the front, the simulation turning the root's yaw toward the move direction at 720°/s, no editor rule change, keyboard and mouse only, no measurement; T001-T003 re-scoped to it) — prepared by 0033:T005 from the approved M31 reservation (ADR-0024, ADR-0030 section 7) after the human chose M31 as the next stage. Nothing here is approved design; T000 obtains the human's decisions. M30 (0033) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Authority and starting boundary

[ROADMAP](../../../ROADMAP.md) owns priority, [MILESTONES](../../../MILESTONES.md) the stage order and dependencies, [PROJECT_STATUS](../../../PROJECT_STATUS.md) the checkpoint, [spec](spec.md) the requirements, [tasks](tasks.md) the atomic state and evidence, [research](research.md) the source facts and unselected options. Starting boundary: the delivered M24 and M26-M30 stages (colliders, Play/Stop, input actions, the character, the follow camera, the starter scene, the Play display poses and the editor's interpolated rendering) and the Sandbox content (research baseline).

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this feature's spec, the selected task and its prerequisite delivery record, then verify the predecessor with `scripts/verify_delivery.ps1 -Pr <n>`. Never start an implementation task before T000's delivery; never infer approval from this draft.

## T000 decision packet and approval gate

T000 presents the six decision areas of the spec's Architecture approval boundary, each with options against the then-current source, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses and revisit criteria, as AskUserQuestion-style forms for the human. It verifies the character, camera and display-pose code paths, searches CC0 character sources if a model is an option (licence, size, polygon count, static mesh only), records the human's exact answers (as a new ADR, expected ADR-0031, only if a technical decision or an amendment needs one), re-splits T001-T003 to the approved design preserving IDs and R1-R5, and states whether a gamepad is available for T004. Documentation only.

## Implementation boundaries (provisional until T000)

### T001 - The body
The approved body source and attachment (content, scene data and the starter scene's player), with CPU tests of its size and placement against the capsule and its save/load.
### T002 - Facing
The approved facing rule in the approved owner (simulation or display), its turn rate and rest behaviour, fed through the M30 display poses, with CPU tests on the real backend proving the direction, the rate, rest, exact restore and unchanged tick determinism.
### T003 - Editor integration
Whatever the editor needs for the approved design (authoring of any new field, picking/gizmo/obstruction rules for the body), ImGui-free helpers with behavioral tests, and a live smoke on the starter scene.
### T004 - Real-editor acceptance
The V-GUI matrix on the starter scene: the body visible in edit mode and Play, walking and turning toward its direction smoothly, the camera unobstructed by the body, Pause/Step/Stop with exact restore, and the editor regression.
### T005 - Convergence and the next-stage choice (the deferred M23 or M25, or another approved stage)

Each is bounded by the spec's non-goals and T000's approved design. Any gap found on the way goes to the human as an explicit decision; it is not fixed silently.

## Validation protocols

### V-DOC — Documentation and readiness

```powershell
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
pwsh -NoProfile -File scripts/verify_delivery.ps1 -Pr <n> -Json
```

Expect native zero exits and consistent selected-task/dependency/approval/checkpoint state; review local Markdown targets and cross-document IDs/stage order against their owners; obtain actual current-head documentary CI.

### V-CODE — Behavioral and applicable quality checks

One relevant local Debug preset, the affected behavioral tests and the task's changed-path editor smoke in the x64 Visual Studio developer shell (set `VCPKG_ROOT=C:\vcpkg` again after entering it):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks, recording the reason; run Tidy on changed units and Format before Ready; full current-head CI still runs the protected matrix.

### V-GUI — Real editor scenarios and logs

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS, project folder, gamepad and settings; capture full logs through clean shutdown and check that they show the scenario's activity. Provisional matrix (T000 refines it): (1) File > Load the starter scene; the character's body draws at the player in edit mode with its material; (2) Play: walk in every direction and turn; the body faces its walking direction smoothly and keeps its facing at rest and in the air; (3) the camera is not pulled in by the body; walls and props still stop the character; (4) Pause/Step/Stop with the scene and editor view restored exactly; (5) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, Input panel, the character course); (6) approved measurements. Driving notes from 0033:T004: absolute cursor moves do not reach the captured raw input (send relative motion), and a person's visual judgement of smoothness is recorded as their observation. A scenario that cannot be driven stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
