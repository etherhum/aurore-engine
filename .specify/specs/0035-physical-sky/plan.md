# Plan: 0035 - Physical sky and sun (M32 / Phase 17a-sky)

Status: COMPLETE (2026-12-06, PR#209-PR#218) — prepared by 0034:T005; boundaries approved by 0035:T000 as [ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md) and re-split into T001, T001a, T001b, T002, T002a, T002b, T003, T004, T005.

## Authority and starting boundary

The [spec](spec.md) owns requirements; [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md) owns the block order. The starting point is main after M31: the scene renderer (`engine/scene_renderer`, ADR-0020) with PBR, clustered point lights, one directional light with cascaded shadows, the M22 HDR environment (ADR-0023: Radiance `.hdr`, a GPU-built specular chain and BRDF lookup, CPU diffuse coefficients, one scene-level environment entry with yaw and intensity, an opt-in background), the editor's Viewport and Renderer tabs, previews and thumbnails. Nothing in this plan is approved design until T000 records it.

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this bundle's spec, the selected task in [tasks](tasks.md), ADR-0032 and the ADRs it names; verify the predecessor's delivery with `scripts/verify_delivery.ps1`; never infer approval from this plan.

## T000 decision packet and approval gate

T000 researches each area of the spec's architecture approval boundary against the then-current source and primary references (official API and shader docs, the Hillaire 2020 and Bruneton 2008 papers and their reference implementations, conference talks), records the facts and options in [research](research.md), presents compared options with a recommendation per area, unmeasured cost hypotheses and revisit criteria, obtains the human's explicit decisions and records the design as a new ADR. It re-scopes T001-T004 to the approved design without losing R1-R7.

## Implementation boundaries (approved by T000, ADR-0033)

Each task is one `/next` and one PR, in this order; each depends on its predecessor's verified delivery.

### T001 - RHI additions
3D images (`ImageDesc` depth, sampled trilinear and storage), in-frame compute dispatches that bind storage images with the barriers to fragment reads, the device-global atmosphere bindings with placeholders, and a storage-buffer output for compute jobs (ADR-0033 section 2). Null/counting fakes and CPU validation tests; a Vulkan smoke with validation on (a sample or test path that writes and samples a 3D image in-frame). Main owns the slice; the `vulkan` agent may take bounded parts.
### T001a - Atmosphere model and the settings-dependent lookups
`AtmosphereParams` (C++ and Slang, reflection-offset test), the CPU reference integrator (transmittance, single and multiple scattering) tested against analytic limits and the reference defaults, and the transmittance and multiple-scattering compute passes in the scene renderer, rebuilt on change and compared with the CPU reference on the real backend.
### T001b - Physical units, exposure and scene version 2
`kSceneFileVersion` 2, the pure version 1 to 2 migration (K = 1.2 * 2^15, `ev100` 15), the optional `exposure` and `sky` root entries (`scene` module, JSON round-trip, malformed handling), exposure applied before ACES in the lit and background shaders through the device-global records (the constant-ambient fallback rescaled to the same units; the preview rig, which reads no device-global record, unchanged), every repository scene re-saved as version 2 by its generator or by load-and-save; tests that a migrated scene shades with the same inputs. No sky drawing yet.
### T002 - Sky view, sky background, sun disc and sun transmittance
The per-frame sky-view pass, the sky background pass (replacing the image background when a sky is present) with the sun disc, the sun's transmittance applied to the uploaded directional light; the editor draws it for a loaded scene with a `sky` entry; live smoke with validation on.
### T002a - Aerial perspective
The per-frame froxel volume and its application in the lit shader before exposure; live smoke.
### T002b - Sky lighting
The on-change cube render from the lookups, the M22 prefilter chain and the GPU diffuse projection into the environment record; the sky replaces the HDR image environment; live smoke.
### T003 - Editor authoring and the sky scene
Scene settings controls for `exposure` and `sky` with undo, save/load and Play/Stop restore; the generated `sky_scene.json`; no ImGui in testable logic; live smoke.
### T004 - Real-editor acceptance
The V-GUI matrix on `sky_scene.json` (sun at several angles: sky, disc, light, shadows, haze and ambient change together), the starter scene's HDR path and an old-version scene through the migration, authoring and persistence, Play, and the editor regression. No measurement approved.
### T005 - Convergence and the M33 handoff

Each is bounded by the spec's non-goals and ADR-0033. Any gap found on the way goes to the human as an explicit decision; it is not fixed silently.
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

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS and project folder; capture full logs through clean shutdown and check that they show the scenario's activity. Provisional matrix (T000 refines it): (1) load the starter scene; the computed sky draws in the Renderer tab; (2) move the sun from noon to sunset: the sky, the sun disc, the light colour, the shadows and the haze change together; (3) the scene's ambient light follows the sky; (4) authoring, undo, save/load and Play/Stop with the sky settings restored exactly; (5) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, previews/thumbnails, the M22 HDR environment path); (6) approved measurements. A person's visual judgement is recorded as their observation. A scenario that cannot be driven stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
