# Plan: 0036 - Volumetric fog and light shafts (M33 / Phase 17b-fog)

Status: DRAFT (2026-12-06) — prepared by 0035:T005; boundaries are provisional until T000's human approval.

## Authority and starting boundary

The [spec](spec.md) owns requirements; [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md) owns the block order. The starting point is main after M32: the scene renderer (`engine/scene_renderer`, ADR-0020) with PBR, clustered point lights, the sun as the first directional light with cascaded shadows, the M32 physical sky and sun ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md): Hillaire 2020 lookups, the froxel aerial-perspective volume, the sky-built environment, EV100 exposure, scene format version 2 with `sky` and `exposure`), the M22 HDR environment path, the editor's Viewport and Renderer tabs, previews and thumbnails, the committed `sky_scene.json`. Nothing in this plan is approved design until T000 records it.

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this bundle's spec, the selected task in [tasks](tasks.md), ADR-0032, ADR-0033 and the ADRs they name; verify the predecessor's delivery with `scripts/verify_delivery.ps1`; never infer approval from this plan.

## T000 decision packet and approval gate

T000 researches each area of the spec's architecture approval boundary against the then-current source and primary references (official Vulkan and Slang docs, the Wronski 2014 and Hillaire 2015 talks, the Hillaire 2020 paper), records the facts and options in [research](research.md), presents compared options with a recommendation per area, unmeasured cost hypotheses and revisit criteria, obtains the human's explicit decisions and records the design as a new ADR. It re-scopes T001-T004 to the approved design without losing R1-R7.

## Implementation boundaries (provisional until T000)

### T001 - Fog core
The media model, its CPU reference maths, and the GPU passes (density, in-scattering with the sun's shadows and the sky ambient, integration) behind the scene renderer.
### T002 - Fog in the image
Applying the integrated fog to lit geometry and the background, the light shafts, and the stability path T000 approves (temporal filtering, HDR target or post pass, or none); live smoke.
### T003 - Editor authoring and persistence
The fog controls, undo, save/load and Play behaviour; a generated or updated scene showing the fog if T000 approves one.
### T004 - Real-editor acceptance
The V-GUI matrix: fog and shafts at several sun angles, authoring and persistence, Play, scenes without fog unchanged, and the editor regression.
### T005 - Convergence and the M34 handoff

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

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS and project folder; capture full logs through clean shutdown and check that they show the scenario's activity. Provisional matrix (T000 refines it): (1) a scene with fog and the M32 sky: the fog draws in the Renderer tab, hiding geometry by depth; (2) move the sun: the fog's colour and brightness follow the sky, and occluders cast light shafts into it; (3) move the camera and the sun: no visible flicker, banding or swimming; (4) authoring, undo, save/load and Play/Stop with the fog settings restored exactly; (5) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, previews/thumbnails, `sky_scene.json` and the M22 HDR environment path without fog); (6) approved measurements. A person's visual judgement is recorded as their observation. Screen colours seen through a screen capture can shift with the desktop's colour settings: compare a desktop pixel against an earlier capture before trusting absolute colours. A scenario that cannot be driven stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
