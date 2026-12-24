# Plan: 0045 - One graph-built frame pipeline (M44 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Authority and starting boundary

- [ADR-0044](../../../docs/decisions/ADR-0044-graph-frame-pipeline.md) owns the design (it amends ADR-0006); [research.md](research.md) holds the findings and sources.
- Starts after M43 (0044:T009): the shadow map, clusters and feature buffers are renderer-owned, and `capabilities()` exists.

## Order and slices

1. **T001** graph v2 in `engine/render_graph` and attachment load/store/discard in the RHI and Vulkan backend; CPU tests on the counting device assert derived barriers and store ops.
2. **T002** one graph per view: `SceneRenderer::add_passes(graph, view)` with unmigrated features as opaque passes; viewport, previews and `lighting_demo` execute the graph; the direct API is deleted.
3. **T003** feature-module interface and the shadow, light-culling, scene and post modules. As built (private to `engine/scene_renderer/src/features/`):
   - `add_passes(graph, textures, frame)` also takes the `FrameView`, and only a module with CPU work has `prepare(frame)`. T007 adds the `QualityProfile` argument.
   - The shadow and scene modules take a callback that draws the surfaces not yet in modules (terrain, vegetation, grass) inside their passes. T005 replaces or keeps it.
4. **T004** atmosphere (lookups, sky view, aerial perspective) and fog modules; their persistent resources and history imported per frame. As built:
   - The sky's environment (`sync_sky_environment`, its builder and buffer) stays in `SceneRenderer` until T008 replaces it.
   - A fog frame without a usable history binds the black volume in its place: the graph refuses to read an image nothing has written, as at the first fog frame.
5. **T005** vegetation, grass and terrain modules; the research samples (`volume_demo`, `atmosphere_check`) move to the graph or keep a documented exemption; a grep check that no manual barrier remains. As built:
   - A graph pass may read one buffer in several ways (indirect arguments and a vertex stream). The graph tracks every reader since the last write, and the next write waits for all of them.
   - Each dispatch of the culling and the generation is its own pass, so the graph orders them: one argument reset and one culling pass per view for the plants, three passes for the grass. The GPU timings list them apart.
   - The terrain adds no pass: it draws inside the cascades and the scene pass, like the plants and the grass. The callbacks of T003 stay.
   - Both samples run on the graph, `atmosphere_check`'s compute job included. The check is `tests/test_graph_barriers.cpp`; only `environment_builder.cpp` is exempt, until T008.
6. **T005a** transient memory aliasing, once no manual barrier remains: lifetime intervals, a first-fit placement into VMA memory blocks, aliasing barriers, initial discard or clear; debug switches for pooling-only and clobbering; transient memory before and after. As built: one block per set of memory types, the largest resource placed first at the lowest offset free during its passes (`engine/render_graph/src/transient_memory.cpp`); graphs of one frame and of later frames share a block, which remembers the last uses of each part, and an exported transient keeps memory of its own. The RHI gained memory blocks, placed resources, `AliasingBarrier` and `fill_buffer`. One view saves nothing yet: its only transients, the scene colour and depth, live in the same pass; frames that also draw a preview save its targets.
7. **T005b** async compute: a second queue in the RHI (capability-gated), timeline-semaphore cross-queue waits, `AsyncCompute` scheduling with ownership transfers or concurrent sharing per resource; candidates (light culling, sky and aerial-perspective lookups, fog injection) marked async only where timings improve. As built: `CommandList::async_compute`, `signal` and `wait`; `engine/rhi/vulkan/src/vulkan_frame_commands.cpp` records and submits both queues, each with its timeline semaphore, and the frame's fence covers both. Buffers and storage images are shared concurrently, so no ownership transfer is needed; a pass using any other image stays on the graphics queue. Any resource shared by two passes of different queues orders them, and the transients of an async pass keep their memory for the whole graph. Sky view and aerial perspective are marked: together they shorten a GPU-bound frame by 0.04 to 0.05 ms. Light culling lengthens it, and fog injection needs the shadow map and feeds the scene, so it has nothing to overlap.
8. **T006** CPU culling (after T003; can run beside T004-T005). As built: `cull_draws` in `scene_logic.cpp` tests each draw's local bounds through its model matrix, so the box turns with the mesh, against the camera's frustum and each cascade without its depth planes; `FrameView::culling` holds the views of each draw, and the instance stream is unchanged. The bounds are those the importer and the built-in meshes already measured (`assets::MeshBounds`). A draw without bounds, such as an asset preview's, is never culled. Cascades lose casters only when the camera stands away from them: the first one is about 30 m wide, the size of the `starter_scene` courtyard.
9. **T007** `QualityProfile` (after T005 and M43 capabilities). As built: `scene_renderer/quality.hpp` holds the four levels and the default choice (High from 6 GiB of budget, Medium from 3 GiB or when it is unknown, else Low; a unified-memory GPU counts half and has High from 5 GiB of it since 0049:T008; never Ultra).

   | | Low | Medium | High | Ultra |
   |---|---|---|---|---|
   | Shadow cascades, map size, distance | 3, 1024, x0.5 | 4, 1536, x0.75 | 4, 2048, x1 | 4, 4096, x1 |
   | Fog tile (pixels), slices | 16, 64 | 12, 96 | 8, 128 | 8, 192 |
   | Sky view, steps | 96x54, 16 | 144x81, 24 | 192x108, 32 | 256x144, 48 |
   | Terrain level distance, finest level | x1, 1 | x1, 0 | x1, 0 | x1.5, 0 |
   | Vegetation distance | x0.6 | x0.8 | x1 | x1.5 |
   | Grass distance, density | x0.6, x0.5 | x0.8, x0.75 | x1, x1 | x1.25, x1 |

   `SceneRenderer::set_quality` runs between frames. It creates the new shadow map, fog volumes and sky view before it replaces any, and refuses a larger profile that the memory budget cannot hold; a refusal keeps the previous profile. A smaller cascade still holds the casters as far toward the sun as High's at the same depths, or light leaks through distant walls. The shadow filter reads the map's texel size from the cascade record. The aerial perspective and the sky's environment keep one size (the latter is T008's). In the editor, View > Quality and the commands `view.quality_low`, `_medium`, `_high` and `_ultra` switch, `view.quality` reports the level and the memory of each, and the choice is kept in `%LOCALAPPDATA%\Aurore\editor_settings.json`. A scenario, so every golden run, starts at High and ignores that file. Asset previews stay at High.
10. **T008** in-frame, time-sliced sky environment (after T004). As built: `features/sky_environment_feature.cpp` builds the environment with compute passes of the frame's graph, from the sky view an earlier frame wrote and before this frame replaces it; `EnvironmentBuilder` keeps only the image environments. The first build takes one frame, the one it lights, as before. A later one fills a second environment over five frames (the source cube, the diffuse coefficients and the mirror level; level 1 two faces at a time; the smaller levels) and the next frame swaps the two. The old environment lights the scene until then, also when a build fails. A sun that moves in every frame starts a new rebuild as each one ends, so the light follows about six frames late. The lit environment is imported into every graph, so the fog's compute reads of the coefficients are ordered before a later write.
11. **T009** convergence. As built: `EnvironmentBuilder` records its jobs as graphs, so no manual barrier is left; the opaque pass kind is gone; `ViewDesc` names the output size apart from the frame's render size (ADR-0044 Decision 6), and the two must be equal until an upscaling pass exists. The layers and levels of an imported image that successive passes use for the first time move in one batch: with a barrier per cascade, each cascade waited for the one before and `starter_scene` lost 0.027 ms of GPU time.

## Validation protocols

- V-CPU: `./scripts/dev.ps1 test -Label render_graph` and `-Label scene_renderer` (plus `editor` when the viewport changes).
- V-GOLDEN: all nine cases at zero tolerance after every task. A change stops the task for the human.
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

1. `./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json` (it opens a temporary copy of the Sandbox), then the **Renderer** tab.
2. Switch quality profiles from **View > Quality** (Low to Ultra): the frame changes without restart; the Renderer tab's GPU timings change; validation stays clean.
3. In `Assets/Scenes/sky_scene.json`, drag the sun: no stutter; the sky lighting follows within a few frames.
4. Read the before/after table in the convergence evidence: manual barriers (54 to 0), shadow draws, transient memory with and without aliasing, and pass timings with async compute on and off.
5. `aurore golden compare` at High: all nine cases pass with zero changed pixels.
