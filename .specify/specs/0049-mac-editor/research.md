# Research: 0049 - The scene renderer and the editor on the Mac

Written inline on 2026-12-24 for `/objective M48`; no planner slice.

## Prototype

A throwaway worktree of `efd50dae` with the smallest changes that build the editor on macOS: the preset and vcpkg feature (`imgui[sdl3-binding]`),
a portable `main`, a 25-line ImGui bridge over the SDL hook, a `posix_spawn` launcher in the CLI, and the three samples. None of it is delivered code.
Machine: M2 Pro (19 GPU cores, 16 GB), macOS 27.3.1, `macos-debug`. The renderer, the render graph, the shaders and the Metal backend were not changed.

- The editor, the CLI and the three samples compiled and linked with no error. 431 build steps took 32 s with 12 jobs.
- All nine golden scenes rendered. API and shader validation were on and reported nothing.
- `volume_demo --frames 60` exits 0. `atmosphere_check` prints PASSED: its GPU lookups and fog volume match the CPU reference.
- The visible editor starts, answers the CLI, sets the camera, captures and quits with exit code 0.
- `terrain`, `grass` and `clusters` rendered twice give the same bytes. The other scenes were not repeated. (T004: two runs were too few to see that `grass` varies.)

So the split of ADR-0051 Decision 1 (scene in M48; sky, fog, terrain and vegetation in M49) no longer matches the work: M49's scenes already draw. The human then joined both milestones (D1).

## Frame times

**Corrected on 2026-12-24 (T007):** these times are those of the plain Viewport tab, without shadows, grass, plants, sky or fog. The full image of the foliage
view takes about 40 ms, not 3: see [the measurements](../../../docs/performance/mac-frame-times.md).

Same prototype, a visible editor in `macos-debug` with validation off, medians of 100 frames (90th percentile in brackets), one run each. Presentation
waits for the 120 Hz display, so the GPU lowers its clock when it can: these times are upper bounds and do not rank the quality levels.

| View | Render size | Quality | GPU frame | Main pass | Time between frames |
|---|---|---|---|---|---|
| foliage camera of `vegetation_scene` | 1920x1080 | High | 2.78 ms (6.32) | 1.96 ms | 8.33 ms |
| the same | 2462x1184 | High | 3.73 ms (6.34) | 2.44 ms | 8.32 ms |
| the same | 2462x1184 | Medium | 4.10 ms (7.01) | 2.53 ms | 8.32 ms |
| fog camera of `fog_scene` | 2462x1184 | High | 1.36 ms (4.95) | 0.70 ms | 8.60 ms |

- 2462x1184 is every pixel of the default viewport on the built-in display. High holds the display's 120 Hz there.
- **The default level is Medium on this Mac.** `default_quality_level` counts half of a shared budget: 12.7 GB gives 5.9 GiB, just under the 6 GiB of High.
- **What a second queue can win is bounded.** Everything outside the main and post passes, the interface included, takes 1.2 ms of the foliage view and 0.5 ms of the fog view.

## Metal against the Windows references

1920x1080, 8-bit sRGB. "Tile" is the highest mean over tiles of 40x40 pixels. FLIP is LDR-FLIP at 67 pixels per degree. The values, first computed
by a NumPy implementation of the paper, are those of NVIDIA's own tool to the digits shown, for the nine scenes and the three faults (T001, version 1.7).

| Image | Changed pixels | Mean error | Largest error | PSNR | Tile, mean error | FLIP mean | Tile, FLIP |
|---|---|---|---|---|---|---|---|
| noon | 616,518 | 0.154 | 70 | 54.3 | 1.45 | 0.0079 | 0.033 |
| sunset | 764,868 | 0.147 | 32 | 56.3 | 0.49 | 0.0069 | 0.016 |
| fog | 414,380 | 0.092 | 30 | 57.2 | 1.27 | 0.0078 | 0.033 |
| courtyard | 657,478 | 0.196 | 94 | 51.4 | 2.66 | 0.0097 | 0.035 |
| terrain | 1,118,354 | 0.472 | 27 | 48.7 | 2.35 | 0.0157 | 0.039 |
| grass | 663,844 | 0.276 | 138 | 47.6 | 3.21 | 0.0094 | 0.042 |
| grass_low | 775,400 | 0.369 | 210 | 46.2 | 3.82 | 0.0110 | 0.049 |
| foliage | 626,124 | 0.254 | 132 | 47.3 | 2.72 | 0.0090 | 0.039 |
| clusters | 2 | 0.000 | 207 | 66.2 | 0.06 | 0.0000 | 0.004 |
| *Fault: courtyard moved by one pixel* | | 2.081 | 204 | 32.6 | 15.40 | 0.0382 | 0.195 |
| *Fault: terrain 3% brighter* | | 3.008 | 6 | 37.9 | 5.00 | 0.0808 | 0.108 |
| *Fault: a 60-pixel square 20% darker* | | 0.072 | 45 | 43.3 | 41.43 | 0.0009 | 0.461 |

The faults are edits of the reference images, not renderer faults. The difference maps show texture-filtering noise on detailed surfaces and no missing object,
shadow or light.

- **Exact comparison cannot work between the two GPUs**: up to 54% of the pixels differ, by amounts nobody sees.
- **No mean over the whole image is enough.** The dark square scores lower than every healthy scene, with FLIP too.
- **The worst tile separates them.** With FLIP the worst healthy scene is 0.049 and the mildest fault 0.108, a factor of 2.2. With the plain error it is
  3.82 against 5.00, a factor of 1.3.
- **An exact Mac reference is possible** for seven scenes, because the Mac repeats them. T004 found that `grass` and `foliage` vary in a few pixels ([KI-0029](../../../docs/known-issues.md)). It would show changes of one pixel, which the FLIP limit hides.
- **Shader validation changes the image** (T001). The table was made with it. Without it `noon` differs from Windows in 616,553 pixels instead of 616,518 and
  `grass_low` in 776,280 instead of 775,400. Each mode repeats its own bytes, API validation alone changes nothing, and the worst tile is the same to six decimals.

## FLIP

- [NVIDIA's repository](https://github.com/NVlabs/flip): `src/cpp/FLIP.h`, one header of 128 KB, BSD-3-Clause in its text. No GitHub release and no vcpkg port
  in our baseline, so a pin is a commit in an overlay port, as for metal-cpp.
- The authors [advise the mean](https://research.nvidia.com/publication/flip) when a single number is needed. The table shows why we need the worst tile too.

## Findings in the code

- **Windows parts of the editor:** `main.cpp` (command line), `imgui_platform_win32.cpp`, `user_settings.cpp` (no path on the Mac, so the quality is not
  saved), the `shell32` link. `view_png.cpp` already compiles.
- **Retina.** `viewport_layout` makes one render pixel per ImGui unit. On a display at 200% the view rendered 1231x592 pixels for an area of 2462x1184,
  then was enlarged. Picking reads the same size. Windows has one unit per pixel and is unaffected.
- **Shortcuts.** ImGui exchanges Cmd and Ctrl on a Mac (`ConfigMacOSXBehaviors`), so the shortcuts already answer to Cmd. The menu texts say Ctrl.
  Ctrl+P during a mouse capture is read from the platform keys and has no exchange.
- **`golden compare`** names its folder after the time: two of eight runs started together got the same name and one failed.
- **`.mcp.json`** names the Windows build of the CLI, so the bridge does not start on a Mac.
- **Metal has no draw of several records.** Each indirect draw is its own call. Its cost is not measured.

## Not known yet

- Frame times in Release, of the other scenes, and at a fixed GPU clock.
- Dialogs, imports, Play with a captured mouse, hot reload, minimizing and moving between displays in the Mac editor.
- Whether another Apple GPU or macOS version gives the same bytes. Exact Mac references may need an update after a macOS update.
