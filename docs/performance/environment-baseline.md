# Environment (HDR skylight) measurements, 2026-12-01

Recorded by [0024:T006](../../.specify/specs/0024-hdr-skylight/tasks.md) for the ADR-0023 section 9 measurement scenarios. ADR-0023 approves no budget: these are recorded figures, not pass/fail limits and not a portable performance promise. They extend [the M21 baseline](asset-browser-baseline.md) and [the M20 baseline](textured-material-baseline.md); TD-0007's gaps apply (Debug build, one machine, idle-power GPU clock not locked).

## Provenance

- Revision: main `e6e3cde` (PR#146 merged) plus the THROWAWAY, never committed M19 timestamp patch (`build/m19t006-perf.patch`, re-applied with `git apply --3way` and reverted afterwards: bottom-of-pipe `vkCmdWriteTimestamp` around each recorded frame, 240-frame averages, `vmaCalculateStatistics` totals, enabled by `AURORE_PERF=1`; its query pool is never destroyed, so each patched run ends with one `vkDestroyDevice` leaked-object validation error that belongs to the patch).
- Machine: Windows 11 10.0.26200 x64, AMD Radeon RX 7900 XTX driver 2.0.395, Vulkan API 1.4.349, validation layers on, primary display 2560x1440 at 96 dpi (100%), refresh-paced presentation (wall 6.066 ms in every run). Build msvc-debug. Editor window 1600x900 (not maximized): swapchain 1584x861, rendered image 1218x564 of the selected tab. The extent is smaller than the M20/M21 records (2194x1331), so absolute GPU times are not comparable with them; every comparison below is within this one session.
- Resolution: the timestamp is logged to three decimals (0.001 ms), so the 0.001 ms difference of binding an environment is at the resolution of the figure and only the ordering of the rows is meaningful.
- Method: a fresh editor process per row on a temporary copy of `projects/Sandbox` (default scene: four meshes and the Sun with shadows), the environment chosen in the Scene window; the figure is the mean of the last five 240-frame windows (about 7 s of steady state). Logs are kept locally under `build/t006-skylight-evidence/`.

## Per-frame cost

| Row | GPU ms | CPU record ms |
|---|---|---|
| Renderer tab, no environment | 0.0898 | 0.359 |
| Renderer tab, Poly Haven sample bound, background off | 0.0908 | 0.360 |
| Renderer tab, sample bound, background on | 0.0930 | 0.372 |
| Viewport tab (unlit), sample bound | 0.0510 | 0.236 |
| Viewport tab, no environment | 0.0510 | 0.234 |

Binding an environment cost about 0.001 ms of GPU time in the lit tab (the IBL lookups in the lit shader), the background pass about 0.002 ms more, and nothing in the unlit Viewport tab.

## Processing and memory

- Build time of the GPU job (the `Scene environment ... built` log line, blocking): 8.1 to 8.9 ms for the 1024 x 512 sample (16 compute jobs, six builds from 8.1 to 8.9 ms; a drop onto the Renderer image built it in 6.7 ms with 15 jobs), 7.9 ms for a generated 256 x 128 image (14 jobs), 10.4 ms for a generated 2048 x 1024 image (17 jobs, 512 px source cube).
- Build time since 0044:T006 (one job per build, plus one for the BRDF lookup the first time; the same dispatches), msvc-debug, the same RX 7900 XTX, from the log lines of `aurore golden compare`: the sample image 5.9 ms with 2 jobs (7.4 and 7.7 ms with 16 jobs in the two runs before the change), the sky environment 3.4 to 3.9 ms with 2 jobs (5.2 to 8.4 ms with 16).
- GPU memory (allocator totals, allocation bytes): 126.60 MiB in the Renderer tab without an environment, 130.85 MiB with the sample bound (+4.25 MiB: the 256 px prefiltered cube with six levels, the 128 x 128 lookup and the parameter buffer), 114.51 MiB before the Renderer tab's first frame; block bytes stayed 288 MiB.
- Process memory (Windows counters, a few seconds after selecting the environment): 1024 x 512 sample: private +9.2 MiB, working set +6.5 MiB, peak working set unchanged (191.9 MiB); 2048 x 1024: private +26.8 MiB, working set +24.5 MiB, peak working set 196.2 MiB against 191.5 MiB. The growth is the resident decoded float image (RGB32F, 6 MiB and 24 MiB), which `AssetManager` keeps for the one resident environment.
- Descriptors: with and without the environment the editor logs the same 12 `bindless slot` lines (last slot 11) and no material slot, so an environment uses none of the 1024 texture and 256 material slots.
- Environment switching soak: 60 selections of the sample, a 2048 x 1024 image, a 256 x 128 image and two bad files (12 rounds) built 36 environments and refused 23 bad ones; the allocator total only alternated between 126.73 MiB (no usable environment) and 130.85 MiB (one resident environment) over 173 windows.
- Soak: 20 minimize/restore cycles of the Renderer tab with the sample and the background on: the allocator total stayed 130.85 MiB over the 49 windows after the build (no growth), the frame cost stayed between 0.091 and 0.098 ms (mean 0.095), and the only validation line was the patch's leaked query pool at shutdown.

## Not measured

Release or clang figures, locked GPU clocks, a 4096-wide environment, the editor preview (thumbnail) cost with an environment (a preview frame never touches the environment, which a CPU test pins, so it was not timed separately), VRAM as the driver reports it, frame time under load, and displays other than 100% scale.
