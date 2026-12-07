# Plan: 0037 - Terrain with layered dirt, grass and rock materials (M34 / Phase 17c-terrain)

Status: DRAFT (2026-12-07) — prepared by 0036:T005; boundaries are provisional until T000's human approval.

## Authority and starting boundary

The [spec](spec.md) owns requirements; [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md) owns the block order. The starting point is main after M33: the scene renderer (`engine/scene_renderer`, ADR-0020) with PBR, clustered point lights, the sun as the first directional light with cascaded shadows, the RGBA16F HDR target and post pass, the M32 physical sky and sun ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md)), the M33 volumetric fog ([ADR-0034](../../../docs/decisions/ADR-0034-volumetric-fog-hdr-post.md)), scene format version 3 with `exposure`, `sky` and `fog`, the textured PBR materials and bindless textures (ADR-0021), box and sphere colliders (ADR-0025), the character and its follow camera (ADR-0028, ADR-0029), Play/Stop (ADR-0026), the editor's Viewport and Renderer tabs, previews and thumbnails, the committed `sky_scene.json` and `fog_scene.json`. Nothing in this plan is approved design until T000 records it.

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this bundle's spec, the selected task in [tasks](tasks.md), ADR-0032, ADR-0034 and the ADRs they name; verify the predecessor's delivery with `scripts/verify_delivery.ps1`; never infer approval from this plan.

## T000 decision packet and approval gate

T000 researches each area of the spec's architecture approval boundary against the then-current source and primary references (official Vulkan, Slang and Jolt documentation; the terrain talks and papers listed in [research](research.md)), records the facts and options there, presents compared options with a recommendation per area, unmeasured cost hypotheses and revisit criteria, obtains the human's explicit decisions and records the design as a new ADR. It re-scopes T001-T004 to the approved design without losing R1-R7, and records the licence of every texture it proposes.

## Implementation boundaries (provisional until T000)

### T001 - Terrain data and collision
The terrain representation, its height data and normals with CPU tests, and the approved collision shape the character walks on.
### T002 - Terrain rendering and layered materials
Drawing the terrain in the scene renderer with the sun's shadows, the sky, the fog and the post pass, and the approved material blend of dirt, grass and rock; live smoke.
### T003 - Editor authoring, persistence and the terrain scene
The approved creation or import path and settings, undo, save/load and Play behaviour; the committed textures with their licences and a generated scene showing the terrain if T000 approves one.
### T004 - Real-editor acceptance
The V-GUI matrix: the terrain and its materials under several sun angles and fog settings, the character walking and jumping on it in Play, authoring and persistence, scenes without terrain unchanged, and the editor regression.
### T005 - Convergence and the M35 handoff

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

One relevant local Debug preset, the affected behavioral tests and the task's changed-path editor smoke in the x64 Visual Studio developer shell:

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks, recording the reason; run Tidy on changed units and Format before Ready; full current-head CI still runs the protected matrix.

### V-GUI — Real editor scenarios and logs

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS and project folder; capture full logs through clean shutdown and check that they show the scenario's activity. Provisional matrix (T000 refines it): (1) a scene with the terrain, the M32 sky and the M33 fog: the terrain draws in the Renderer tab with its relief, shadows and fog; (2) its materials: dirt, grass and rock blended by the approved rules, no visible tiling or stretching at the approved distances; (3) move the sun: the terrain's lighting and shadows follow it; (4) Play: the character stands, walks and jumps on the terrain and the follow camera does not pass through it; (5) authoring, undo, save/load and Play/Stop with the terrain restored exactly; (6) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, previews/thumbnails, `sky_scene.json`, `fog_scene.json` and the M22 HDR environment path without terrain); (7) approved measurements. A person's visual judgement is recorded as their observation; an agent's observation made at the human's request is recorded as such. Screen colours seen through a screen capture can shift with the desktop's colour settings: compare a desktop pixel against an earlier capture before trusting absolute colours. The editor's orbit is a right-drag, which the computer-use tools cannot press: drive it through a recorded input helper or ask the human. A scenario that cannot be driven stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
