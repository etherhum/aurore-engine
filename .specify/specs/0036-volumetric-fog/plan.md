# Plan: 0036 - Volumetric fog and light shafts (M33 / Phase 17b-fog)

Status: COMPLETE (2026-12-07, PR#219-PR#228: T000-T005 delivered, T005 converged M33 and prepared the 0037 M34 bundle; opened 2026-12-06 by 0036:T000 after M32's verified delivery; was DRAFT) — prepared by 0035:T005; boundaries approved by 0036:T000 as [ADR-0034](../../../docs/decisions/ADR-0034-volumetric-fog-hdr-post.md) and re-split into T001, T001a, T002, T002a, T002b, T003, T004, T005.

## Authority and starting boundary

The [spec](spec.md) owns requirements; [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md) owns the block order. The starting point is main after M32: the scene renderer (`engine/scene_renderer`, ADR-0020) with PBR, clustered point lights, the sun as the first directional light with cascaded shadows, the M32 physical sky and sun ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md): Hillaire 2020 lookups, the froxel aerial-perspective volume, the sky-built environment, EV100 exposure, scene format version 2 with `sky` and `exposure`), the M22 HDR environment path, the editor's Viewport and Renderer tabs, previews and thumbnails, the committed `sky_scene.json`. Nothing in this plan is approved design until T000 records it.

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this bundle's spec, the selected task in [tasks](tasks.md), ADR-0032, ADR-0033 and the ADRs they name; verify the predecessor's delivery with `scripts/verify_delivery.ps1`; never infer approval from this plan.

## T000 decision packet and approval gate

T000 researches each area of the spec's architecture approval boundary against the then-current source and primary references (official Vulkan and Slang docs, the Wronski 2014 and Hillaire 2015 talks, the Hillaire 2020 paper), records the facts and options in [research](research.md), presents compared options with a recommendation per area, unmeasured cost hypotheses and revisit criteria, obtains the human's explicit decisions and records the design as a new ADR. It re-scopes T001-T004 to the approved design without losing R1-R7.

## Implementation boundaries (approved by T000, ADR-0034)

Each task is one `/next` and one PR, in this order; each depends on its predecessor's verified delivery.

### T001 - HDR colour target and post pass
The scene renderer renders linear HDR radiance into an RGBA16F target with a sampleable depth; a full-screen post pass applies the M32 aerial perspective, EV100 exposure and ACES into the caller's sRGB output (ADR-0034 section 2); the lit and background shaders lose their in-shader exposure, ACES and aerial perspective; every client (editor Renderer and Viewport tabs with the KI-0003 transitions, asset previews and thumbnails, samples) goes through it; the RHI input mechanism recorded (section 6). Acceptance: fog-free scenes look as before (CPU tests of the pass wiring, the real backend check of a fixed scene before and after, a live smoke).
### T001a - Fog data and maths
`FogSettings` in the scene module, scene format version 3 with the identity 2-to-3 migration chained after 1-to-2, the optional `fog` root entry with malformed handling, committed scenes regenerated; `FogParams` (C++ and Slang, reflection-offset test); the CPU reference of the height fog density, its analytic integral along a ray, the Henyey-Greenstein phase, the exponential slice mapping and Frostbite's segment integration (ADR-0034 sections 1, 3 and 7).
### T002 - The froxel volume with the sun, shadows and sky
The injection pass (media, the sun with one cascaded-shadow comparison per froxel, the sky/environment ambient) and the integration pass at 8 x 8 px by 128 slices; the shadow cascades recorded before it; the integrated volume and `FogParams` at new set 0 bindings; the post pass applying the volume and the analytic fog beyond the volumetric distance; GPU against the CPU reference on the real backend; live smoke.
### T002a - Temporal reprojection and animated noise
The jittered samples, the ping-pong history with reprojection and its resets (load, cut, resize, Play start/Stop, settings change), the animated 3D noise modulating the density (ADR-0034 sections 3 and 5); live smoke of stability.
### T002b - Point lights in the fog
Point lights scattered per froxel from the light clusters, unshadowed, physical candela, the phase function (ADR-0034 section 4); live smoke.
### T002c - The fog volume sized to any view (added 2026-12-07, KI-0021)
The RHI's 3D-image edge limit raised from 256 to 2048 so the 8 px-tile volumes follow any view (Unreal style, human decision recorded in KI-0021 and the T002c ledger entry; an ADR-0033 section 2 amendment); a failed creation logged once, not retried every frame; tests of the limit and the volume size; live smoke of the maximized editor.
### T003 - Editor authoring and the fog scene
The Scene panel's fog controls through ImGui-free authoring, undo, save/load and Play/Stop restore; the generated `fog_scene.json` (ADR-0034 section 8); live smoke.
### T004 - Real-editor acceptance
The V-GUI matrix on `fog_scene.json` (fog and shafts at several sun angles, point lights in the fog, stability while moving), authoring and persistence, Play, fog-free scenes and `sky_scene.json` unchanged, a version 1 and a version 2 scene migrated, and the editor regression. No measurement approved.
### T005 - Convergence and the M34 handoff

Each is bounded by the spec's non-goals and ADR-0034. Any gap found on the way goes to the human as an explicit decision; it is not fixed silently.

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

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS and project folder; capture full logs through clean shutdown and check that they show the scenario's activity. Provisional matrix (T000 refines it): (1) a scene with fog and the M32 sky: the fog draws in the Renderer tab, hiding geometry by depth; (2) move the sun: the fog's colour and brightness follow the sky, and occluders cast light shafts into it; (3) move the camera and the sun: no visible flicker, banding or swimming; (4) authoring, undo, save/load and Play/Stop with the fog settings restored exactly; (5) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, previews/thumbnails, `sky_scene.json` and the M22 HDR environment path without fog); (6) approved measurements. A person's visual judgement is recorded as their observation. Screen colours seen through a screen capture can shift with the desktop's colour settings: compare a desktop pixel against an earlier capture before trusting absolute colours. A scenario that cannot be driven stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
