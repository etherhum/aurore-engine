# Asset browser and preview measurement record (M21 / 0023:T005)

Recorded 2026-11-09 by [0023:T005](../../.specify/specs/0023-asset-browser-placement/tasks.md) for the measurement scenarios of [ADR-0022](../decisions/ADR-0022-asset-browser-placement.md) and the 0023 [research file](../../.specify/specs/0023-asset-browser-placement/research.md). ADR-0022 approves no budget: these are recorded figures, not pass/fail limits and not a portable performance promise. The method is the one of [the M20 record](textured-material-baseline.md) (the M19 timestamp patch, 240-frame windows), on a smaller window, so the GPU figures are **not comparable** with the M19/M20 ones.

## Provenance

- Revision: main `4ea3b01` (PR#135 merged) plus THROWAWAY, never committed edits (all reverted after the runs): the M19 timestamp patch (`build/m19t006-perf.patch`, applied unchanged: bottom-of-pipe `vkCmdWriteTimestamp` around each recorded frame, 240-frame averages of GPU time, the time inside the recording callback, the wall time between `render_frame` calls, `vmaCalculateStatistics` totals; enabled by `AURORE_PERF=1`; its `VkQueryPool` is never destroyed, so each measurement run logs one leaked-object validation error at shutdown, which is the patch's and not the product's); a counter patch in `editor/asset_preview.cpp` (the live ImGui descriptor sets of the preview targets, the number of preview renders completed, logged every 240 submitted frames) used only for the `Many` sweep rows below; and a CPU timing test (`tests/zz_t005_timing.cpp`, run once with `[.t005]`, deleted).
- Machine: Windows 11 10.0.26200 x64, AMD Radeon RX 7900 XTX driver 2.0.395, Vulkan API 1.4.349, validation layers on, display 2560x1440 at 100% scale, refresh-paced presentation (wall 6.064-6.070 ms in every window except the four sweep windows named below). Build msvc-debug. Editor window 1700 x 1000 (client 1684 x 961), the Renderer tab image 1318 x 664 with the Assets window docked at the bottom, idle-power GPU clock (not locked).
- Method: a fresh editor process per row group on a temporary copy of `projects/Sandbox` (23 assets) or on a generated project (`Many`: 120 meshes, 120 materials, 1200 textures, 1440 entries; throwaway generator, tiny assets); the figure is a 240-frame window. Phases were timed by marks written while the mouse automation ran (a scrollbar drag of 120 steps of 150 ms). The logs are kept locally under `build/m21t005/`, not committed.

## Figures

GPU ms is the timestamped span of the whole recorded frame (scene passes, any preview pass, ImGui). The CPU column is only the time inside the callback passed to `render_frame` (a Debug figure), not a frame time.

| Scenario (Renderer tab, default scene, sun shadows on) | windows | GPU ms (min / mean / max) | CPU record ms (mean) | VMA allocated |
|---|---|---|---|---|
| Sandbox, Assets window open, search matches nothing (no preview requested) | 8 | 0.108 / 0.1095 / 0.115 | 0.318 | 134.48 MiB |
| Sandbox, Assets window open, thumbnails of the visible rows (23 assets, 2-3 rows visible) | 8 | 0.109 / 0.1113 / 0.114 | 0.341 | 134.48 MiB |
| Sandbox, Assets window closed (the scene image grows to the freed area) | 8 | 0.114 / 0.1151 / 0.117 | 0.312 | 139.98 MiB |
| `Many`, top of the list, steady | 6 | 0.103 / 0.1038 / 0.104 | 0.343 | 98.39 MiB |
| `Many`, scrollbar sweep down through the 1440 assets | 23 | 0.105 / 0.1065 / 0.107 | 0.358 | 99.14 to 114.20 MiB |
| `Many`, bottom, steady | 6 | 0.105 / 0.1052 / 0.106 | 0.353 | 114.20 MiB |
| `Many`, scrollbar sweep back up | 23 | 0.105 / 0.1064 / 0.108 | 0.353 | 114.20 MiB |
| `Many`, top, steady again | 6 | 0.103 / 0.1038 / 0.104 | 0.347 | 114.20 MiB |

- **Preview work in the sweeps (counter patch).** The sweep down completed **433 preview renders in 5520 submitted frames (7.8% of the frames)** and the sweep up **312 in 5520 (5.7%)**; the steady windows rendered none. The live preview descriptor sets went from 3 to 256 during the sweep down and stayed at 256 (the cache's capacity) through the sweep up; the steady windows did not change them. The run loaded 607 transient textures and 71 transient meshes.
- **Preview cost.** The GPU mean of the sweep windows is 0.0027 ms (down) and 0.0026 ms (up) above the steady 0.1038 ms, and the CPU callback mean 0.015 and 0.010 ms above the steady 0.343 ms. Attributed entirely to the frames that rendered a preview that would be roughly 0.03-0.05 ms of GPU time and 0.1-0.2 ms of CPU time per preview frame; the windows of one run differ among themselves by up to 0.007 ms of GPU time and the two steady windows 0.1038 and 0.1052 differ by 0.0014 ms, so these are indicative magnitudes, **not** a per-asset measurement. Showing cached thumbnails (Sandbox rows 1 and 2) added 0.0018 ms of GPU time and 0.023 ms of CPU time, within the same spread. A first run of the sweep without the counters (0.1058 steady, 0.1083 down) agrees.
- **Wall time.** The wall time between frames was the vsync pace (6.064-6.070 ms) in all steady windows and in the sweep-up windows; the sweep-down windows ranged 6.041-6.092 ms, i.e. at most 0.026 ms over the pace on a 240-frame mean (the first, uninstrumented sweep run showed windows of 6.040, 6.060, 6.073 and 6.093 ms). No frame-time distribution was captured, only 240-frame means, so a single long frame is not excluded.
- **Memory per cached preview.** The allocator total grew from 98.39 to 114.20 MiB (**15.81 MiB = 253 x 64 KiB**) while the live preview sets went from 3 to 256 (253 more 128 x 128 RGBA8 images, 64 KiB each); the first thumbnails and the pane were already in the starting figure. It then stayed constant through the steady windows, the sweep up (312 more renders, evicting and reusing slots) and a second steady window: nothing leaked while the cache evicted. The 256-entry total was not measured separately from the pane and depth images. The 5.5 MiB difference of the "Assets window closed" row is the larger scene image after the dock area was freed, not a preview effect.
- **Resident asset consumption.** The 607 transient texture creations of the counter run used the bindless slots 1, 2 and 3 only (193, 198 and 216 times), and the first uninstrumented run's 362 creations (all during its sweep down) and a third run's 574 used slots 1-3 as well: the transient loads of the scope reused two or three slots again and again, no scene asset became resident and no slot count grew. The material table was exhausted deliberately in the cap scenario below.
- **Descriptor consumption.** The ImGui pool is sized by construction for the cache and the pane (`16 + AssetPreview::kImGuiDescriptorSets`). Measured with the counter: the preview targets held 3 sets at the start and at most 256 during and after the sweeps; no descriptor-allocation failure or validation message appeared in any run. The editor's own sets (fonts, the two view images) were not counted.
- **Per-frame budget.** The approved budget is one transient load per frame and one preview render per frame; the counter shows renders completing on 5.7-7.8% of the frames of the sweeps and never more than one per frame by construction (one render per `prepare_frame`); the transient-load budget was not instrumented.

## Catalog scan and filter (CPU, msvc-debug, a throwaway test)

N assets are spread over folders of 100, one third each of meshes, materials and textures, with a sidecar each; the scan is `AssetCatalog::scan`, "first refresh" is the first `AssetBrowser::refresh` after `reset()` (the cached sorted entries plus the display list), search and kind toggle are means of 50 calls on that list.

| Entries | scan (mean of 5) | first refresh | search | kind toggle | listed after the last search |
|---|---|---|---|---|---|
| 100 | 17.5 ms | 5.1 ms | 0.028 ms | 0.025 ms | 11 |
| 1000 | 187.0 ms | 96.0 ms | 0.30 ms | 0.25 ms | 111 |
| 5000 | 1043.3 ms | 603.8 ms | 1.89 ms | 1.54 ms | 1111 |

Searching and filtering are interactive at 5000 entries; the scan and the first (re)build of the list are not: about 0.6 s of list building plus 1 s of scanning at 5000 entries in a Debug build, once per start and once per Refresh press (the scan runs on the main thread). No Release figure was taken. This is recorded for the revisit criteria of ADR-0022 (a measured latency or hitch), not as a failure of an approved limit.

## Time to place

`place_cataloged_mesh` with a fake device (CPU only, Debug): the triangle model 1.95 ms cold (resolve, import, snapshot, insert) and 0.19 ms warm (already resident); the nested four-node model 2.31 ms cold and 0.38 ms warm. A real GPU upload adds the buffer creation time and was not isolated; in the live run the drop produced the entity within the same UI frame.

## Cap scenario (live)

A generated scene of 300 entities, each with a distinct flat material, loaded into the editor: 254 materials became resident and 46 failed on the 256-material cap. The log holds, per failing material, one `[critical] [RHI] create_material: all 256 material slots are in use` line followed by one `[warning] ... is unresolved (ImportFailed: no material slot is available ...)` line (46 each at the load); sweeping the Assets list over those materials produced the same pair again from the transient preview load (one `[critical]` and one `[warning] Cannot preview asset ...` per failed material, 46 each, never repeated for the same material): 92 `[critical]` and 92 `[warning]` lines in total, 0 `[error]`. The failure placeholder showed, the scene kept rendering, the editor did not crash and shut down cleanly with no validation message. The `[critical]` lines are the device's existing, expected cap diagnostic (ADR-0021 section 8, KI-0010).

## Not measured

Release/clang figures, locked GPU clocks, a frame-time distribution (only 240-frame means), the first-view latency of one preview in isolation, a measured per-asset preview cost (only the indicative per-preview-frame magnitude above), the transient-load budget per frame, the editor's own descriptor sets, memory of a project with real (non-tiny) assets, any display scale other than 100%, scenes larger than the ones above, the cost of the thumbnail of the 145-entity `sphere.glb` hierarchy in isolation.
