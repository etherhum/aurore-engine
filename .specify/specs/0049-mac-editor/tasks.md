# Tasks: 0049 - The scene renderer and the editor on the Mac

Milestone: M48
Feature-ID: F4901
Status: COMPLETE

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0052](../../../docs/decisions/ADR-0052-mac-editor-and-image-parity.md) apply throughout.
- M, MG, G and P refer to [validation](plan.md#validation). Always run the state checks and the applicable CI.
- The prototype of research.md is not a base for the code. Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Compare golden images with FLIP and its worst tile.
  Weight: heavy
  Host: any
  Depends on: none
  Requirements: spec.md R4; D3
  Scope: An overlay port of FLIP pinned by commit with its notice, private to the CLI. `golden_diff` gains the FLIP mean and worst tile. The JSON report carries both. A unique output folder for runs started together. The exact comparison stays the default for a host's own set.
  Read: research.md "Metal against the Windows references" and "FLIP", tools/aurore_cli/golden.cpp, golden_diff.cpp, tests of the golden command, vcpkg-overlays/metal-cpp.
  Acceptance: The values equal those of NVIDIA's own tool on a committed pair of small images. The research table is confirmed or corrected with NVIDIA's code. The three edited images of the research fail the limit and the nine Metal captures pass. Two runs started together never share a folder.
  Validation: M; CPU tests on both hosts through CI; P.
  Evidence: 2026-12-24 at `f7df125`, M2 Pro, macOS 27.3.1, macos-debug: CTest 1482/1482. The scores of 14 pairs (nine Metal captures, three edited images, the two fixtures) equal those of NVIDIA's `flip-tool` 1.7, built from the pinned commit, to its six digits, and the worst tiles are at the same place. The table of research.md is confirmed. Limit 0.075: the captures pass (worst 0.049), the edited images fail (mildest 0.108).
  Evidence: clang-tidy has no error on the changed sources. Five planted faults each fail a test: no conversion to linear, exchanged channels, a partial tile divided by a full one, the lowest tile, a folder checked before it is created. ASan and UBSan are clean on the scoring. In a throwaway prototype of the Mac editor, four `golden compare` started together used four folders and reported their scores, and an identical image passed with 0.
  Evidence: Found: Metal's shader validation changes a few pixels, and each mode repeats its own bytes (research.md). T004 and plan.md now keep the exact Mac set out of it. With MSVC in Debug a differing image takes seconds, not measured there.
  PR: https://github.com/etherhum/aurore-engine/pull/38

- [x] T002 — Build and start the editor on macOS.
  Weight: heavy
  Host: mac
  Depends on: none
  Requirements: spec.md R1
  Scope: Presets and vcpkg feature, the arguments per host, `imgui_platform_mac.cpp`, the settings path, shortcut texts and Cmd+P under capture, `scripts/dev.sh editor` on a temporary copy of Sandbox, macos.md. The Mac CI jobs build the editor.
  Read: plan.md "Design", editor/main.cpp, editor/imgui_platform.hpp, imgui_platform_win32.cpp, user_settings.cpp, menu_bar.cpp, play_input.cpp, engine/platform/mac/include, scripts/dev.ps1, scripts/path_platform.ps1.
  Acceptance: The editor opens the Sandbox, takes mouse, keys, text and the clipboard, keeps its quality and layout after a restart and exits cleanly. Menus show the Mac shortcuts and they work. The Windows arguments keep their Unicode behavior. The added time of a Mac CI job is recorded.
  Validation: M, macos-asan for one start and stop, a live run with validation, P. Windows builds and tests through CI.
  Evidence: 2026-12-24 at `3b8529f3`, M2 Pro, macOS 27.3.1: macos-debug builds, CTest 1486/1486, clang-tidy has no error on 377 files, format, scope (146) and inventory fixtures pass. Live editor on copies of Sandbox, API and shader validation on, French keyboard: selecting, typed accents, copy and paste, Cmd+Z, Cmd+Shift+Z, Cmd+D, F, Cmd+P to play and to stop under capture, Escape, Quit from the Mac menu. No validation message in any log, exit 0.
  Evidence: Quality, selected tab and panel sizes are back after a restart; the quality was also checked in a folder with a space and an accent. `dev.sh editor` attached and detached: exit 0, 0 problems. macos-asan: the editor starts and stops clean, and so are the UI and platform tests. One of these starts received a native close event after half a second, sender unknown, exit clean; 11 more starts did not repeat it.
  Evidence: Added CI time: the editor is 16 of about 1270 build outputs and 3% of the compile time (33 of 1196 s summed, macos-debug on the M2 Pro). Hosted build step: macos-debug 446 s on this branch (run 51472590008) and 324 s on main without the editor (51546759612), macos-asan 380 s and 366 s. The day before it took 50 s on main, so the compiler cache decides most of it and these runs do not isolate the editor. Its time with full caches is not measured. That branch run is the full matrix: every Windows and Mac job passed.
  Evidence: Found: on a Retina display the capture rectangle and the camera drag used the wrong unit; fixed here, a factor of 1 on Windows. Characters outside the editor's font show as `?`, the text is intact. The physical Cmd key is the new `Key::Command`.
  PR: https://github.com/etherhum/aurore-engine/pull/39

- [x] T003 — Render the viewport at the density of the display.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R2; D4
  Scope: `viewport_layout` with a scale, picking, drops, gizmo, outlines, previews and thumbnails, the View option for half resolution. A change of display or scale recreates the targets.
  Read: research.md "Findings in the code", editor/viewport_pick.cpp, viewport_panel.cpp, asset_preview.cpp, gizmo.cpp, tests/test_viewport_pick.cpp.
  Acceptance: At 200% a capture has two pixels per unit in each direction. A click on the edge of an object selects what is drawn there, at 100% and 200%. `--render-size` gives the same bytes at both scales. At a scale of 1 nothing changes.
  Validation: M with -L editor, a live run on the Retina display with picks through the UI, P.
  Evidence: 2026-12-24 at `e9fdd601`, M2 Pro, macOS 27.3.1, macos-debug: CTest 1489/1489 (one line wrap later, -L editor 688/688 again), clang-tidy has no error on the 31 changed files, format passes. New cases: the layout at 50%, 100% and 200%, the texels on both sides of an edge, a fixed size at each density, the settings, the pane.
  Evidence: Captures of `character_course`, compared by bytes with the editor from before the task. The 100% runs use an app bundle without high resolution. At 100% old and new are equal, also in `fog_scene`. At 200% the view is 2462x1184 for 1231x592 units. `--render-size 1280x720` gives the same bytes at 100% and 200%. Half resolution at 200% equals the old image, and a restart keeps it.
  Evidence: Live at 200% with API and shader validation, real pointer: pairs of clicks 12 to 14 texels apart, one on each side of an edge of a crate and a pillar, select what is drawn there, at full resolution (six picks) and at half (four, 6 and 7 texels apart). A material dropped on the crate's edge lands on it, the gizmo drags the pillar, the preview pane is sharp. No validation message, exit 0.
  Evidence: Not run: picks through the UI at 100% (the layout and texel tests cover them, and the captures are equal to the old ones), and a move between displays of different scales, for which T006 has the session. The cost of full density is T007.
  Evidence: CI at `c567fab2`: macos-asan failed in "Silent and stuck clients are dropped after a bounded time", a test this task does not touch. Its 100 ms limit also covered sending a 700 KB request. The old test fails 13 of 320 runs with 40 at a time on the M2 Pro, the corrected one 0 of 480.
  PR: https://github.com/etherhum/aurore-engine/pull/40

- [x] T004 — Run scenarios and golden images on the Mac.
  Weight: heavy
  Host: mac
  Depends on: T001, T002
  Requirements: spec.md R3, R4; D2
  Scope: The launcher of `host_mac.cpp`, signals and exit codes, the MCP capture image, the reference sets and `update` per host, the MCP registration on a Mac, live-editor-check.md for both hosts, KI-0001.
  Read: tools/aurore_cli/host_win32.cpp, host_mac.cpp, mcp_capture.cpp, golden.cpp, tests/golden/suite.json, tests/test_automation_cli.cpp, .agents/procedures/live-editor-check.md.
  Acceptance: Nine cases pass on the M2 Pro and repeat byte for byte in three runs without shader validation. With it, the command says that the exact comparison does not apply and still checks the FLIP limit. At least four faults planted in the renderer or the Metal backend, one of them small and local, fail a case. An editor that crashes gives an error, never a pass. Paths with spaces and accents work.
  Validation: M, MG complete, P with the inventory of both hosts.
  Evidence: 2026-12-24 at `4e09424c`, M2 Pro, macOS 27.3.1, macos-debug: CTest 1491/1491, then after a one-line path change -L editor 690/690. Clang-tidy has no error on 377 files, format, scope, inventory and state checks pass. New cases, with a script in place of the editor: arguments with accents, quotes and `$`, a failing, crashing and missing editor, both sets, their limits, `update`.
  Evidence: MG: `golden compare` three times without shader validation, nine of nine each time. Seven cases change no pixel. `foliage` changes 3 to 5 and `grass` 2 to 4, by 1 level. With shader validation nine pass the FLIP limit, highest tile 0.0491, and the report says that the exact comparison does not apply. Every log has validation on and no message.
  Evidence: Deviation from the acceptance, approved by the human on 2026-12-24 ("Set the limit"): `grass` and `foliage` do not repeat byte for byte, so they get a Mac limit of 200 pixels and 16 levels. KI-0029 has the measurements, the cause in `grass` and what was ruled out in `foliage`.
  Evidence: Planted faults, in a separate worktree. Metal: anisotropy off, nearest mip, unfiltered shadows, no barriers. Shaders: one light missing in one tile, a sun disc 5% wider, about one grass blade in 4096 missing. Each fails a case. The mildest results are 10 pixels in `sunset` and 23 in `grass`, by up to 191 and 70 levels. FLIP alone passes 12 of the 20 changed images.
  Evidence: Live with the real editor: a scenario in folders with spaces, accents and an apostrophe exits 0 with its two images. An editor killed by SIGSEGV during `golden compare` gives exit 2 and the signal. MCP `capture_view` returns the 2462x1184 image and leaves no folder. `claude mcp add --scope local` connects, tried in a separate configuration.
  Evidence: Not run: Windows, which CI builds and tests; T011 compares its nine cases. A Mac limit can hide a fault under 200 pixels and 16 levels in these two cases.
  PR: https://github.com/etherhum/aurore-engine/pull/41

- [x] T005 — Build the renderer's samples on the Mac.
  Weight: light
  Host: mac
  Depends on: none
  Requirements: spec.md R5
  Scope: `lighting_demo`, `volume_demo` and `atmosphere_check` in the Mac build, with the list of shaders the tests walk. `platform_demo` too if it needs no change.
  Read: samples/CMakeLists.txt, tests/CMakeLists.txt (shader directories), tests/platform_cases.json.
  Acceptance: `atmosphere_check` passes, `volume_demo --frames 60` exits 0 and `lighting_demo` shows its lit scene, all without a validation message.
  Validation: M with -L shader_system, the three samples live, P.
  Evidence: 2026-12-24, sources of `25bc1dfc`, M2 Pro, macOS 27.3.1, macos-debug: every sample builds with no source change and no warning. CTest 1491/1491, -L shader_system 133/133, which now walks the shaders that the samples build. Clang-tidy has no error on 381 files; format, scope, inventory and state checks pass.
  Evidence: Live with API and shader validation, and no message in the three logs: `atmosphere_check` prints PASSED and exits 0. `volume_demo --frames 60` exits 0. `lighting_demo` shows nine textured spheres on the ground with colored lights that move between two captures and with shadows, then exits cleanly when its window is closed.
  Evidence: `platform_demo` starts and stays open; it was ended by a signal. Not tried on the Mac: the keys of `platform_demo` (Escape, input log) and of `lighting_demo` (H, G, Escape). Not run: Windows, where only the order of the samples in CMake changes; CI builds it.
  PR: https://github.com/etherhum/aurore-engine/pull/42

- [x] T006 — Exercise every editor workflow on the Mac.
  Weight: heavy
  Host: mac
  Depends on: T003, T004
  Requirements: spec.md R1, R2
  Scope: A live session, and fixes in the editor's Mac files, the Mac platform or the Metal backend for what it finds. Open and save dialogs, mesh, texture, height map and environment import, sculpting, plants, undo, Play with a captured mouse and a gamepad, shader hot reload, resize, minimize, another display scale, closing with unsaved work.
  Read: docs/setup/toolchain.md "Editor CLI", engine/platform/mac/src, docs/known-issues.md KI-0027.
  Acceptance: A table in plan.md gives each workflow with its result. No validation message and no leak of Metal objects at exit. A defect is fixed or has a known issue with an owner. The human confirms the dialogs and the look.
  Validation: MG for affected cases, macos-asan for the session, the human for file dialogs, P.
  Evidence: 2026-12-24, sources of `93818d6d`, M2 Pro, macOS 27.3.1: the table in plan.md "Workflows on the Mac". Two live sessions of `macos-asan` with Metal's API validation, one with shader validation too, closed cleanly with no ASan or validation message. CTest 1493/1493 on macos-debug; the platform and UI tests pass with ASan, with the real windows and dialogs. Clang-tidy, format, scope, inventory-comparison and state checks pass.
  Evidence: Metal objects at exit: `leaks` finds 0 after 12 rounds of four scenes and Play. The heap keeps 4 buffers and 3 depth states, as does a control program that releases everything; four buffers leaked there on purpose raise the count from 4 to 8.
  Evidence: Fixed: accented names from the Save panel. In the real panel, `forêt d'été` and its three sidecars now have composed names, and the scene reloads. `dev.sh editor` now runs with API validation: `validation=true`, no message. Recorded: KI-0030 (closing with unsaved work), KI-0027 (mouse speed, left to T011).
  Evidence: The human confirmed the dialogs and the look in the conversation on 2026-12-24 ("Both work"); no log of that session was found. Not run: a real gamepad (none at hand), a second display scale, the golden cases (no renderer, shader or Metal change), Windows (CI builds and tests it).
  PR: https://github.com/etherhum/aurore-engine/pull/43

- [x] T007 — Record the Mac's frame times.
  Weight: light
  Host: mac
  Depends on: T004
  Requirements: spec.md R6
  Scope: Release, 1920x1080 and the full density of the viewport, the nine cases: CPU, GPU and the passes with a duration, the cost of recording indirect draws, memory. A page in docs/performance. No optimization.
  Read: docs/performance (one existing baseline), engine/rhi/metal/src/metal_timings*, research.md "Not known yet".
  Acceptance: Medians and spread of repeated runs, the method and the commands. The GPU clock is fixed or its effect stated. The page names the two largest costs and says which scenes meet D5 at full density.
  Validation: Two series agree within the reported spread; P.
  Evidence: 2026-12-24, `aa833f0c`, M2 Pro, macos-release at 1398 MHz in every run: [frame times](../../../docs/performance/mac-frame-times.md). Two series agree within 10%. At full density six scenes take 1.0 to 4.9 ms; `grass_low`, `grass` and `foliage` take 28 to 47 ms and miss D5, mostly for their shadow cascades. The estimate in research.md had timed the plain tab and is corrected.
  Evidence: Series B was stopped after one to two runs per case, since the answer was clear. The measurement patch is not in the repository. No code changed.
  PR: https://github.com/etherhum/aurore-engine/pull/44

- [x] T008 — Choose the default quality of the Mac from the measurements.
  Weight: light
  Host: mac
  Depends on: T007
  Requirements: spec.md R6; D5
  Scope: The limit of `default_quality_level` for shared memory, its tests and texts. No separate Mac profile, no change of a level's values. A scene that misses D5 is named with its cost, not tuned here.
  Read: engine/scene_renderer/include/aurore/scene_renderer/quality.hpp, engine/scene_renderer/src/quality.cpp, their tests, ADR-0044 Decision 4, the page of T007.
  Acceptance: A Mac without a saved choice starts at the level D5 names, and a saved choice still wins. A Mac with 8 GB does not get High. The RX 7900 XTX keeps High. The nine cases do not change.
  Validation: M with -L scene_renderer and editor, MG complete, P.
  Evidence: 2026-12-24, `7a9337cf`, M2 Pro, macos-debug: `-L scene_renderer` and `-L editor` pass, with the limit checked at 9, 10 and 11 GiB of shared budget and an 8 GB Mac at Low. The editor starts at High without a saved choice and at Medium with Medium saved, Metal validation on and no message. Nine golden cases pass; `foliage` changes 3 pixels and `grass` 2, by 1 level, as in T004.
  Evidence: `grass_low`, `grass` and `foliage` miss D5 at 28 to 47 ms ([frame times](../../../docs/performance/mac-frame-times.md)). Not run: the golden cases with shader validation, since no rendering code changed, and the RX 7900 XTX, whose rule is unchanged and covered by the test.
  PR: https://github.com/etherhum/aurore-engine/pull/45

- [x] T011 — Prove the Windows editor unchanged.
  Weight: light
  Host: windows
  Depends on: T006, T008
  Requirements: spec.md R4
  Scope: The full golden suite and a live session of the editor: arguments with accents, settings, shortcuts, picking, dialogs, Play capture. Fixes for what M48 broke.
  Read: plan.md "Risks", .agents/procedures/live-editor-check.md.
  Acceptance: Nine cases with zero changed pixels. The hidden [gpu] cases pass. The live session shows no difference. The FLIP values of the Mac set against the Windows set equal those computed on the Mac.
  Validation: G complete, the hidden [gpu] cases on the RX 7900 XTX, P.
  Evidence: 2026-12-24, sources of `d5083086`, RX 7900 XTX, Windows 11, msvc-debug: `golden compare` on the nine cases, zero changed pixels, validation on, only the known import warnings in the logs. CTest 1474/1474. The hidden [gpu] cases pass: 36 in `aurore_gpu_tests`, 2 in `aurore_tests`, 1 in `aurore_ui_tests`. Their logged errors are the faults the cases inject.
  Evidence: FLIP of `tests/golden/metal` against the Windows set, computed here with the CLI's code: the nine worst tiles equal research.md to its three decimals, highest 0.04907 in `grass_low`. `noon` and `grass_low` change 616,553 and 776,280 pixels, the counts recorded on the Mac. The means of `grass`, `grass_low` and `foliage` are 0.0001 above the table, which was made with shader validation. The fixture scores of NVIDIA's tool pass in CTest.
  Evidence: Live, with the real mouse and keyboard, project, scene, log and settings in paths with accents, spaces and an apostrophe: picking in the Viewport and, at half resolution, in the Renderer view, gizmo, Ctrl+Z, Ctrl+Y, Ctrl+Shift+Z, Ctrl+D, F, the menus, Save As with an accented name, a canceled Load, Play with capture, walking, Escape, and Ctrl+P while captured, which restores the scene. Quality and half resolution persist after a restart. No validation message; clean exits.
  Evidence: `look` with a real mouse, by the human in the open editor: the camera turns normally, and asked about the speed against the Mac they answered "Oui, tout est normal" (2026-12-24, conversation). The log shows the capture, the release by Escape, 2021 ticks of Play and a clean exit. KI-0027 is accepted on that answer; no angle was measured. Not run: a real gamepad, a second display scale.
  PR: https://github.com/etherhum/aurore-engine/pull/47

- [x] T012 — Converge M48.
  Weight: heavy
  Host: mac
  Depends on: T005, T011
  Requirements: spec.md R1 to R8
  Scope: Code versus spec, plan, ADR and tasks. Update the architecture page, code map, macos.md, features, known issues and debt. State what the editor UI (M49) needs. Correct the comment on the second queue in metal_device.cpp. Run the demo.
  Read: spec.md, plan.md, ADR-0052, docs/architecture/overview.md.
  Acceptance: Every requirement has evidence, accepted differences are listed, and the human demo of plan.md runs from its commands.
  Validation: MG complete on the final code, the full CI matrix, P.
  Evidence: 2026-12-24, sources of `167eee5f`, M2 Pro, macOS 27.3.1, macos-debug: CTest 1493/1493 on `385bbcb7`; since then one comment changed, and it builds. `golden compare` with and without shader validation: nine of nine each time, highest tile 0.0491. Seven cases change no pixel, `foliage` 3 and `grass` 4, by 1 level. Every log says `validation=true` and holds only the known import warnings. The hidden [gpu] cases pass with both validations: 36, 16 and 1.
  Evidence: R1 to R6 have evidence in T001 to T011; R7 and R8 are deferred by the human. The review, the accepted limits and what M49 needs are in plan.md "Convergence (T012)". Corrected: the demo's first tab shows no plants, and the architecture page, macos.md and the README described a Mac without the editor.
  Evidence: Demo, driven through the CLI on `dev.sh editor --scene Assets/Scenes/vegetation_scene.json`: framing, moving the player, undo, Play and Stop, two captures of 2462x1184, exit clean, no validation message. `atmosphere_check` prints PASSED and `volume_demo --frames 60` exits 0. Windows (demo step 3) is T011; no renderer code changed since. Not done here: the mouse and the Renderer tab by hand, which T006 and T007 cover. The full matrix runs on the final head and is linked in the PR.
  PR: https://github.com/etherhum/aurore-engine/pull/48
