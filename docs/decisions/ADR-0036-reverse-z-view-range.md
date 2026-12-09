# ADR-0036: Reverse-Z depth, a long view range and a separate shadow distance (M34, KI-0022)

Status: ACCEPTED (2026-12-09) — the human's disposition of [KI-0022](../known-issues.md#ki-0022--the-editor-camera-does-not-draw-beyond-100-m), recorded by 0037:T003c. Implementation, acceptance and delivery belong to 0037:T003d in the [0037 task ledger](../../.specify/specs/0037-terrain/tasks.md); nothing here is observed behaviour. Adds to the scene renderer ([ADR-0020](ADR-0020-editor-lit-scene-rendering.md)) and the RHI pipeline description ([ADR-0003](ADR-0003-renderer-rhi-abstraction.md)); [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md)'s froxel volume and [ADR-0035](ADR-0035-terrain-layered-materials.md)'s terrain are unchanged.

## Context

At main `4411671` (0037:T003b delivered) the editor camera keeps `core::Camera`'s defaults (near 0.1 m, far 100 m) and its orbit distance is capped at 50 m (`editor/main.cpp`, `kMaxOrbitDistance`), so a terrain wider than about 100 m is clipped at the far plane and cannot be seen whole (KI-0022, found live by 0037:T002). The main depth target is `D32_SFLOAT` with standard Z: `core::perspective` is `glm::perspective` (depth 0 at near, 1 at far), the Vulkan pipelines hard-code `VK_COMPARE_OP_LESS` (`vulkan_pipeline.cpp`) and depth clears default to 1.0 (`rhi::CommandList`). Three systems follow the camera's near/far range: the four sun cascades are split between near and far with `kCascadeSplitLambda` 0.5 (`scene_renderer/scene_logic.cpp`); the clustered lights' depth slices (`lit_common.slang`); and the post pass, which reconstructs world positions from the depth (`depth < 1.0` is a surface) and fogs the background up to the far plane (`post_process.frag.slang`). The M33 froxel volume already has its own range (the authored volumetric fog distance, default 128 m) with analytic fog beyond it, so it does not depend on the far plane. Shadow maps are separate `D32_SFLOAT` targets with orthographic projections.

## Problem

Let the editor and Play views see an outdoor terrain of several hundred meters to a few kilometers without depth artifacts, without blurring the near shadows and without changing how the M32 sky, M33 fog and older scenes look (spec R4, R6).

## Options

The human was asked on 2026-12-09 (AskUserQuestion, one question) with the measured consequences: with standard Z and a 0.1 m near plane, depth steps are about 0.6 m at 1 km; with the present split, a 1 km far plane makes the first cascade about 125 m deep instead of about 13 m (shadows near the camera about ten times coarser).

1. Reverse-Z depth with a multi-kilometer far plane, a separate shadow distance for the cascades and an orbit range up to about 1 km (Unreal and Frostbite practice; recommended).
2. Standard depth with a 2 km far plane, the same separate shadow distance and orbit range.
3. Raise only the far plane (1 km) and the orbit cap; cascades over the whole range.
4. Keep 100 m, accept T004 on the 128 m `terrain_scene.json` and defer KI-0022.

## Decision

The human chose "Reverse-Z + shadow dist. (Recommended)" on 2026-12-09. Numbers below are working values for 0037:T003d to confirm, not measurements.

### 1. Reverse-Z for the main views

The main views (the editor's Viewport and Renderer views, Play's camera, previews and thumbnails drawn by the scene renderer) use reverse-Z: the projection maps the near plane to depth 1 and the far plane to depth 0, depth targets clear to 0, and depth tests use greater (or greater-or-equal where a pass relied on less-or-equal). A float depth buffer with reverse-Z spreads its precision almost evenly over distance (Reed 2015; NVIDIA, "Depth Precision Visualized"), which is why Unreal and Frostbite use it. The far plane stays finite (working value 5 km for the editor camera) so the formulas that need it (fog of the background, cluster slices) keep a defined range; an infinite far plane is a possible later refinement. Shadow maps keep standard depth: their projections are orthographic, so their precision is already uniform.

### 2. The RHI

The pipeline description gains the depth comparison as an explicit, additive field whose default keeps today's `LESS`, so samples and passes that do not opt in are unchanged; the main-view pipelines opt into reverse-Z. Depth clears already take a value (`clear_depth`). No new format, no push-constant change (KI-0004).

### 3. A separate shadow distance

The cascades are split over [near, shadow distance] instead of [near, far], with the same practical split; working value 200 m (Unreal's default dynamic shadow distance), a scene-renderer setting, not scene data. Beyond it surfaces receive no sun shadow; the transition is faded over the last part of the range rather than cut.

### 4. Ranges that must not follow the far plane

The clustered lights keep a light range of their own (working value: the far plane before this change, 100 m, or the farthest light, whichever the implementing task finds correct) so their slices do not coarsen. The post pass tests "no surface" against the reverse-Z clear value and fogs the background to a fixed distance (working value: the former 100 m) so the M32 sky and the M33 fog scenes keep their look. The froxel volume is unchanged.

### 5. The editor camera

The editor's camera uses near 0.1 m and the long far plane; its orbit distance cap grows to about 1 km (zoom speed proportional to distance, so close work is unchanged). Authored `ecs::Camera` far planes keep their own clamp (`kMaxCameraFarPlane`), and their values keep their meaning.

## Consequences

- Distant terrain is drawn without being clipped at 100 m and without z-fighting at that range; near shadows keep their resolution.
- Every main-view pipeline, depth clear and depth read changes together: a missed one shows as an empty or inverted image, so the implementing task needs a full visual regression (the V-GUI regression list of [plan](../../.specify/specs/0037-terrain/plan.md#v-gui--real-editor-scenarios-and-logs), samples included) with validation on.
- Sun shadows stop at the shadow distance; a scene that needs shadows farther away needs a larger setting or distance-field shadows later.
- No scene-format, asset-format or public component change.

## As built (0037:T003d, 2026-12-09)

Recorded reversible choices inside sections 1-5, not new decisions: the reverse-Z matrix lives in the scene renderer (`reverse_z_view_projection`); the editor's CPU gizmo, placement and culling math keep `core::perspective`, which has the same x, y and w. The cascade split lambda is 0.75 (was 0.5) so the first cascade over [0.1, 200] m stays about 13 m deep, as it was over the editor's former [0.1, 100] m. The shadow fade covers the last 10 % of the shadow distance. The clusters' range is the farthest point light's reach (distance plus range), at least 100 m and at most the far plane, so no lit result changes. The background fog distance is a `FrameInput` value: the editor's orbit view passes 100 m, and Play's authored camera and the samples keep their far plane. The editor's far plane is 5 km, its orbit cap 1 km, and its scroll zoom steps 0.5 m up to 5 m and 10 % per notch beyond.

## Rejected alternatives

- Standard depth with a 2 km far plane: simpler, but about 0.6 m depth steps at 1 km and more at 2 km; overlapping distant surfaces (vegetation in M35, roads) would flicker.
- Raising only the far plane: near shadows about ten times coarser.
- Deferring: M34's observable exit and the M25 reference scene need the terrain seen whole.

## Future reconsideration criteria

Worlds beyond about 5 km (an infinite far plane or a larger range); a need for shadows beyond the shadow distance (more cascades, cached or distance-field shadows); measured depth artifacts at the working values.
