# Textured material measurement record (M20 / 0022:T006)

Recorded 2026-11-05 by [0022:T006](../../.specify/specs/0022-textured-pbr-material-assets/tasks.md) for the ADR-0021 section 10 measurement scenarios. ADR-0021 approves no budget: these are recorded figures, not pass/fail limits and not a portable performance promise. They extend [the M19 baseline](editor-lit-scene-baseline.md) (same method) but are **not comparable with it**: M19 rendered a 1218x807 image, this run a 2194x1331 image (the maximized 2560x1385 window), so every GPU figure below is higher than its M19 namesake for the same scene (default scene, Renderer tab, sun shadows on: 0.105-0.107 ms at 1218x807, 0.173 ms here).

## Provenance

- Revision: main `d366bcd` (PR#128 merged) plus THROWAWAY, never committed edits (reverted after the run): the M19 timestamp patch (`build/m19t006-perf.patch`: bottom-of-pipe `vkCmdWriteTimestamp` at the start and end of each recorded frame, 240-frame averages of GPU time, the time inside the recording callback and the wall time between `render_frame` calls, `vmaCalculateStatistics` totals; enabled by `AURORE_PERF=1`; its `VkQueryPool` is never destroyed, so every measurement run logs one `vkDestroyDevice` leaked-object validation error at shutdown, which is the patch's and not the product's) and two environment switches in `VulkanResourceManager` (`AURORE_NOMIP=1` sets the shared sampler's `maxLod` to 0.25 so only the base level is sampled; `AURORE_NOANISO=1` disables anisotropy). The product code has none of it.
- Machine: Windows 11 10.0.26200 x64, AMD Radeon RX 7900 XTX driver 2.0.395, Vulkan API 1.4.349, validation layers on, display 2560x1440 at 100% scale, refresh-paced presentation (wall 6.064-6.068 ms in every run). Build msvc-debug. Editor window maximized (client 2560x1385), rendered image 2194x1331 of the selected tab, idle-power GPU clock (not locked).
- Method: a fresh editor process per row on a temporary copy of `projects/Sandbox`; the scene loaded through the Scene panel; the figure is the mean of the last five 240-frame windows (about 7 s of steady state, the first window after a change is omitted). The logs are kept locally under `build/t006-live-evidence/`.

## Figures

GPU ms is the timestamped span of the whole recorded frame (shadow cascades, light culling, the tab pass and ImGui). The CPU column is only the time inside the callback passed to `render_frame` (a Debug-build figure); it is not a frame time.

| Scene (Renderer tab unless stated) | GPU ms | CPU record ms |
|---|---|---|
| Default scene (4 meshes + Sun, no `MaterialRef`), sun shadows on | 0.173 | 0.31 |
| Default scene, Viewport tab (unlit) | 0.131 | 0.19 |
| Textured scene (`textured.json`: a Rock051 cube with two child cubes, the mirrored `NormalTangentTest` hierarchy with WoodFloor043, a white `LiveTest` sphere; two five-map materials), mips and 16x anisotropy on | 0.202 | 0.37 |
| Same scene, `AURORE_NOMIP=1` (base level only) | 0.225 | 0.37 |
| Same scene, `AURORE_NOANISO=1` | 0.202 | 0.37 |
| Same scene with every `MaterialRef` pointing at a map-less material (`nomaps.json`) | 0.194 | 0.37 |
| Textured scene, Viewport tab (unlit, base colour only) | 0.136 | 0.22 |
| Default scene plus the imported `sphere.glb` hierarchy (145 entities, 123 sub-mesh draws) | 0.758 | 1.55 |

The maps cost about 0.008 ms of GPU time over the map-less material in this scene (0.202 versus 0.194); sampling only the base level (no mips) cost about 0.023 ms more (0.225), which is the expected cache behaviour of an unfiltered minified texture; 16x anisotropy against none made no measurable difference at this camera (0.202 both), but the oblique cube top face is visibly sharper with it. The windows of one run differ by up to 0.004 ms, so the maps-versus-no-maps and anisotropy differences are within a few times that spread: treat them as indicative, not as a result. Each textured-scene row also logs one warning for the deliberately unresolved occlusion texture of the `LiveTest` material (its slot stays empty), and every measurement run logs the throwaway patch's leaked-query-pool validation error at shutdown.

## Memory

Allocator totals of the whole Debug process (`vmaCalculateStatistics`, allocation bytes): 181,540,076 B (173.1 MiB) for the default scene; the same process with the two five-map materials resident is 224,422,948 B against 181,824,548 B with the map-less material, so the ten textures cost **42,598,400 B (40.6 MiB)**: five 1024x1024 and five 1024x512 RGBA8 images, each with an 11-level mip chain, whose arithmetic size is 40.0 MiB (26.7 MiB for the Rock051 set, 13.3 MiB for the WoodFloor043 set) before allocator alignment. The totals of the other rows differ from these by a constant 28,196,864 B in the Viewport rows and in the textured Renderer row; the logs show a second 2194x1331 tab-image allocation after a tab switch (and, in one run, a transient 1584x1376 swapchain with a 1218x1322 image), so the offset is render-target memory, not textures (an inference from the allocation log lines, not queried), so only the three rows above (map-less, no mips, no anisotropy) are comparable. The material buffer is 256 x 64 B = 16 KiB (logged at start) and the mesh attribute stream grew by 16 B per vertex (T003).

## Load time (Debug, one synchronous upload per image)

Decode, mip generation and upload of the ten textures of the textured scene took 157 ms between the first and the last of the ten 'Created texture' log lines (13:17:50.445 to 13:17:50.602; the decode of the first image precedes its line, so this is a lower bound, about 16 ms per 1024x1024 or 1024x512 JPEG after the first); a single five-map material assigned from the Inspector took about 95 ms (Rock051) and 40 ms (WoodFloor043) between its first and last line in the authoring sessions. Not measured: 2K-4K images, a Release build, shader cost of the five runtime-branched samples in isolation.

## Not measured

Release/clang figures, locked GPU clocks, shadows off for the textured scene, frame time, a ten-minute soak, VRAM as the driver reports it, any scene larger than the ones above, the CorrugatedSteel009 set and so the three-set total (the arithmetic of ADR-0021's hypothesis, about 80 MiB for three sets, was not checked), the 16 B per vertex mesh memory and the 16 KiB material buffer (read from the T003/T003a design and the start-up log, not measured).
