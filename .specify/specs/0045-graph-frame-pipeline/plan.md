# Plan: 0045 - One graph-built frame pipeline (M44 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Authority and starting boundary

- [ADR-0044](../../../docs/decisions/ADR-0044-graph-frame-pipeline.md) owns the design (it amends ADR-0006); [research.md](research.md) holds the findings and sources.
- Starts after M43 (0044:T009): the shadow map, clusters and feature buffers are renderer-owned, and `capabilities()` exists.

## Order and slices

1. **T001** graph v2 in `engine/render_graph` and attachment load/store/discard in the RHI and Vulkan backend; CPU tests on the counting device assert derived barriers and store ops.
2. **T002** one graph per view: `SceneRenderer::add_passes(graph, view)` with unmigrated features as opaque passes; viewport, previews and `lighting_demo` execute the graph; the direct API is deleted.
3. **T003** feature-module interface and the shadow, light-culling, scene and post modules.
4. **T004** atmosphere (lookups, sky view, aerial perspective) and fog modules; their persistent resources and history imported per frame.
5. **T005** vegetation, grass and terrain modules; the research samples (`volume_demo`, `atmosphere_check`) move to the graph or keep a documented exemption; a grep check that no manual barrier remains.
6. **T005a** transient memory aliasing, once no manual barrier remains: lifetime intervals, a first-fit placement into VMA memory blocks, aliasing barriers, initial discard or clear; debug switches for pooling-only and clobbering; transient memory before and after.
7. **T005b** async compute: a second queue in the RHI (capability-gated), timeline-semaphore cross-queue waits, `AsyncCompute` scheduling with ownership transfers or concurrent sharing per resource; candidates (light culling, sky and aerial-perspective lookups, fog injection) marked async only where timings improve.
8. **T006** CPU culling (after T003; can run beside T004-T005).
9. **T007** `QualityProfile` (after T005 and M43 capabilities).
10. **T008** in-frame, time-sliced sky environment (after T004).
11. **T009** convergence.

## Validation protocols

- V-CPU: `./scripts/dev.ps1 test -Label render_graph` and `-Label scene_renderer` (plus `editor` when the viewport changes).
- V-GOLDEN: all eight cases at zero tolerance after every task. A change stops the task for the human.
- V-LIVE: [live-editor-check](../../../.agents/procedures/live-editor-check.md) with clean validation; GPU pass timings before and after on the same scene.
- V-CI: the per-PR gate; the full matrix at convergence.

## Risks

- The opaque passes of T002 must not duplicate the graph's barriers.
- A wrong `DontCare` store loses data only on tile GPUs; tests assert the store ops.
- Pass reordering or fog history may break byte identity for reasons other than bugs.
- Aliasing bugs read stale memory only on some drivers: the clobber mode and both-ways golden runs guard them. Fine-grained aliasing can cost about 5% on PC drivers (Halcyon); measure it.
- Async compute adds cross-queue hazards; synchronization validation must be clean, and every async pass keeps a graphics-queue fallback.

## Human demo

At M44 convergence (T009), on the RX 7900 XTX:

1. `./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json` on a temp Sandbox copy.
2. Switch quality profiles from the menu (Low to Ultra): the frame changes without restart; the Renderer tab's GPU timings change; validation stays clean.
3. Drag the sun: no stutter; the sky lighting follows within a few frames.
4. Read the before/after table in the convergence evidence: manual barriers (54 to 0), shadow draws, transient memory with and without aliasing, and pass timings with async compute on and off.
5. `aurore golden compare` at High: all eight cases pass with zero changed pixels.
