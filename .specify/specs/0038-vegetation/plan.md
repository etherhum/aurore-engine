# Plan: 0038 - Vegetation: alpha-tested foliage, instancing, wind and scattering (M35 / Phase 17d-vegetation)

Status: COMPLETE (2026-12-11, PR#242-PR#255: T000-T006 delivered, T006 converged M35 with the M36 bundle deferred by the human; 2026-12-09: opened by 0038:T000) — prepared by 0037:T005; boundaries approved by 0038:T000 as [ADR-0037](../../../docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md) and re-split into T001, T002, T002a, T003, T003a, T003b, T004, T004a, T004b, T005, T006, with T005a and T005b added 2026-12-11 (the human's grass-shadow disposition).

## Authority and starting boundary

The [spec](spec.md) owns requirements; [ADR-0032](../../../docs/decisions/ADR-0032-nature-atmosphere-priority.md) owns the block order. The starting point is main after M34: the scene renderer (`engine/scene_renderer`, ADR-0020) with PBR, clustered point lights, the sun as the first directional light with four cascades over a 200 m shadow distance, reverse-Z main views with a 5 km editor far plane ([ADR-0036](../../../docs/decisions/ADR-0036-reverse-z-view-range.md)), the RGBA16F HDR target and post pass, the M32 physical sky ([ADR-0033](../../../docs/decisions/ADR-0033-physical-sky-atmosphere.md)), the M33 volumetric fog ([ADR-0034](../../../docs/decisions/ADR-0034-volumetric-fog-hdr-post.md)), the M34 terrain with its layers, collision and sculpt/paint authoring ([ADR-0035](../../../docs/decisions/ADR-0035-terrain-layered-materials.md)), scene format version 4, the textured PBR materials and bindless textures (ADR-0021) with the CPU-filled 96 B instance stream, box and sphere colliders (ADR-0025), the character and its follow camera (ADR-0028, ADR-0029), Play/Stop (ADR-0026), the editor's Viewport and Renderer tabs, previews and thumbnails, the committed `sky_scene.json`, `fog_scene.json` and `terrain_scene.json`. Nothing in this plan is approved design until T000 records it.

## Fresh-session recovery

Read PROJECT_STATUS's checkpoint, this bundle's spec, the selected task in [tasks](tasks.md), ADR-0032, ADR-0035, ADR-0036 and the ADRs they name; verify the predecessor's delivery with `scripts/verify_delivery.ps1`; never infer approval from this plan.

## T000 decision packet and approval gate

T000 researches each area of the spec's architecture approval boundary against the then-current source and primary references (official Vulkan and Slang documentation; the vegetation talks and papers listed in [research](research.md)), records the facts and options there, presents compared options with a recommendation per area, unmeasured cost hypotheses and revisit criteria, obtains the human's explicit decisions and records the design as a new ADR. It re-scopes T001-T005 to the approved design without losing R1-R8, and records the licence of every plant model and texture it proposes.

## Implementation boundaries (approved by T000, [ADR-0037](../../../docs/decisions/ADR-0037-vegetation-gpu-driven-foliage.md))

### T001 - Alpha-tested foliage materials
glTF alpha mode, cutoff and double-sidedness in `MaterialParams`' reserved fields (64 B kept), coverage-preserving alpha mips, alpha-tested lit, entity-id and shadow pipelines, two-sided leaves and translucency (ADR-0037 section 2); live smoke on one approved plant in a temporary project copy.
### T002 - Vegetation data, scene wind and scene format version 5
`ecs::Vegetation`, stored instances in a `.veg` sidecar, the scene `wind` replacing `FogSettings::wind` with a look-preserving v4 → v5 migration (sections 4, 5, 7).
### T002a - Rules fill, brushes and re-snap (CPU)
The deterministic rules fill, add/erase operations and the height re-snap after terrain edits (section 4).
### T003 - GPU-driven instancing and culling
Additive RHI indirect draws and buffer usages, compute culling per view and cascade into compacted `InstanceData` and indirect arguments, distance fade, set 0 binding 18 `VegetationParams` (sections 3, 8).
### T003a - Wind
The shared hierarchical bending in the lit, shadow and entity-id passes on the renderer clock (section 5).
### T003b - Procedural grass
Compute-generated blades from the splat layers, wind, and bending around the character in Play (sections 1, 5, 6).
### T004 - Editor authoring
Inspector Vegetation section, scene wind, Scatter by rules, Add/Erase brushes, undo, re-snap on terrain edits, save/load, Play/Stop (sections 4, 5, 7).
### T004a - Tree collision
Static trunk bodies from stored tree instances at Play start (section 6).
### T004b - Content and the vegetation scene
The approved CC0 Poly Haven set with licences and a generated `vegetation_scene.json` (section 9).
### T005 - Real-editor acceptance
The V-GUI matrix below plus the approved informational measurement: the GPU frame time of `vegetation_scene.json` with and without its vegetation at the editor's size.
### T005a - The human's convergence dispositions
The grass-shadow gap and the unmeasured GPU frame time found by T006's review, recorded with the human's answers (documentation only).
### T005b - Grass shadows
The procedural grass casts the sun's cascaded shadows with the shared wind and the character's push (sections 1, 3, 5).
### T006 - Convergence (M36 deferred)
Code vs Spec vs Plan vs Tasks review, DoD, rollups and a self-demo; the human deferred the M36 bundle on 2026-12-11 and will choose the next milestone.

Each is bounded by the spec's non-goals and ADR-0037. Any gap found on the way goes to the human as an explicit decision; it is not fixed silently.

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

From the repository root launch `build\msvc-debug\editor\aurore_editor.exe --project <temp copy of projects/Sandbox>` on real Vulkan hardware with validation on; record revision, GPU/driver, OS and project folder; capture full logs through clean shutdown and check that they show the scenario's activity. Provisional matrix (T000 refines it): (1) `terrain_scene.json` (or the approved vegetation scene) with the vegetation under the M32 sky and the M33 fog: grass and plants drawn in the Renderer tab with cut-out leaves, shadows cast and received, fog and aerial perspective; (2) density follows the approved rules (no plants where the rules exclude them), no popping or shimmering beyond what T000 accepts at the approved distances; (3) move the sun and change the wind: lighting, shadows and motion follow, shadows stay attached; (4) Play: the character walks among the plants, the follow camera behaves as approved, Pause holds the plants steady; (5) sculpt, paint and regenerate the terrain: the plants follow; authoring, undo, save/load and Play/Stop with the vegetation restored exactly; (6) regression of the editor (picking, gizmos, framing, orbit, undo/redo, import, authoring, save/load, resize, minimize/restore, previews/thumbnails, `sky_scene.json`, `fog_scene.json`, `terrain_scene.json` without vegetation and the M22 HDR environment path); (7) approved measurements. A person's visual judgement is recorded as their observation; an agent's observation made at the human's request is recorded as such. Screen colours seen through a screen capture can shift with the desktop's colour settings: compare a desktop pixel against an earlier capture before trusting absolute colours. The editor's orbit is a right-drag, which the computer-use tools cannot press: drive it through a recorded input helper (0036:T004 and 0037:T004 used a user32 `SetCursorPos`/`mouse_event` helper) or ask the human; the desktop launcher's `open_application` starts a second editor without `--project`, close it. A scenario that cannot be driven stays pending unless the human waives it, and a waiver is recorded as a waiver, not a pass.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record): one owned draft-to-Ready-to-MERGED PR per task, the real PR recorded before final CI, `[v]` only after actual acceptance, `[x]` only after the verified MERGED PR, the delivery line folded in by the next ordinary task's PR.
