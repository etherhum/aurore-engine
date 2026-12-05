# Plan: 0033 - Playable walking skeleton (M30 / Phase 13f-walking-skeleton)

Status: IN_PROGRESS, converging (2026-12-05: T000-T004 delivered, PR#196-#201; T005 records the convergence and the human's choice of M31 next; M30 closes when its delivery is folded on the 0034:T000 branch; opened 2026-12-04 by 0033:T000) — prepared by 0032:T005 from the approved M30 reservation (ADR-0024). T000 obtained the human's decisions on 2026-12-04, recorded as [ADR-0030](../../../docs/decisions/ADR-0030-playable-walking-skeleton.md) (ACCEPTED); T001+ implement only what it approves. M29 (0032) precedes it in the execution order; its terminal delivery is verified through its convergence PR.

## Authority and starting boundary

[ROADMAP](../../../ROADMAP.md) owns priority, [MILESTONES](../../../MILESTONES.md) the stage order and dependencies, [PROJECT_STATUS](../../../PROJECT_STATUS.md) the checkpoint, [spec](spec.md) the requirements, [tasks](tasks.md) the atomic state and evidence, [research](research.md) the source facts and unselected options. Starting boundary: the delivered M24 and M26-M29 stages (colliders, Play/Stop, input actions, the character, the follow camera), the committed `character_course.json` and the Sandbox meshes, materials and environment (research baseline).

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this feature's spec, the selected task and its prerequisite delivery record, then verify the predecessor with `scripts/verify_delivery.ps1 -Pr <n>`. Never start an implementation task before T000's delivery; never infer approval from this draft.

## T000 decision packet and approval gate

T000 presents the six decision areas of the spec's Architecture approval boundary, each with options against the then-current source, a recommendation, rejected alternatives, consequences, unmeasured cost hypotheses and revisit criteria, as AskUserQuestion-style forms for the human. It verifies the Sandbox content (licences in `projects/Sandbox/Assets/README.md`, mesh sizes, materials) and walks the delivered stages on the existing course to list real integration gaps, records the human's exact answers (as a new ADR, expected ADR-0030, only if a technical decision or an amendment needs one), re-splits T001-T003 to the approved design preserving IDs and R1-R6, and states whether a gamepad is available for T004. Documentation only.

## Implementation boundaries (fixed by T000, ADR-0030)

### T000 - Research, decision packet and approval (documentation only; delivered with ADR-0030)
### T001 - The four approved Poly Haven props
Download (each file confirmed with the human: name, source, size) and commit `wooden_crate_02`, `Barrel_01`, `concrete_road_barrier` and `painted_wooden_bench` at 1k under `projects/Sandbox/Assets/Props/<id>/`, byte-identical, with mesh and texture sidecars (existing importers), one `.material.json` per prop (`diff` sRGB base colour, `nor_gl` normal, `arm` occlusion/roughness/metallic) and the licence and authors in the Assets README. CPU tests: each prop imports within the KI-0011 slice, its textures and material resolve, the sidecar hashes match the committed bytes. No engine or editor code change.
### T001a - The generated starter scene
`tests/test_starter_scene.cpp` with a hidden `[starter-generate]` case writing `Assets/Scenes/starter_scene.json` (ADR-0030 section 1: courtyard, sky environment, sun, stair, ramp, platform, rock blocks, arch, the four props, the `sphere.glb` sphere and the NormalTangentTest plaque, static colliders of drawn size, two or three dynamic crates, one character, one follow camera) and CPU cases that load the committed file and walk it on the real backend. The course stays unchanged.
### T002 - Play interpolation in `aurore_simulation`
The `TickClock` remainder fraction and a runtime-only display-pose record (previous and current pose of each Play-moved root entity and of the follow camera, blended by alpha, the snap and pause rules of ADR-0030 section 5), with CPU tests on the real backend proving exact blends, snaps, alpha 1 when paused or after Step, and unchanged tick state and determinism. No editor change.
### T003 - Interpolated rendering in the editor
While Play runs the editor draws the moved roots (through world-transform propagation) and renders through the follow camera from the blended poses; paused or after Step it shows the tick state; picking, gizmos, the Inspector and Stop's restore keep the tick state. Behavioral tests for any ImGui-free helper; a live smoke on the starter scene with validation on.
### T004 - Real-editor acceptance of the slice
The V-GUI matrix on the starter scene with keyboard and mouse (gamepad waived by the human), including the paused pick and gizmos through the follow camera and the smooth motion.
### T005 - Convergence, the playable-character block closure and the next-stage choice (M31, now the character mesh and facing, or the deferred M23/M25)

Each is bounded by the spec's non-goals and ADR-0030. Any gap found on the way goes to the human as an explicit decision; it is not fixed silently.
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

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS, project folder, gamepad and settings; capture full logs through clean shutdown and check that they show the scenario's activity (scene load, Play session, captures, picks); drive keys only into a window confirmed in front. Matrix (refined by T000, ADR-0030 section 8; keyboard and mouse only, the gamepad waived by the human): (1) File > Load the starter scene; it draws with the sky, the textured props and lighting and loads without unexplained warnings; (2) Play: walk, jump and look around every part of it through the follow camera, push a crate, with smooth motion of the character, crates and camera; (3) walls, props and corners stop the character and do not clip the camera; (4) Pause/Step/Stop with the scene and editor view restored exactly, picking and gizmos through the follow camera while paused; (5) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, Input panel, the character course); (6) approved measurements. A scenario that cannot be driven (gamepad, two keys) stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
