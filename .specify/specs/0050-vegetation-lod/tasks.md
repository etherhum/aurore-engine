# Tasks: 0050 - Simplified plants for distance and shadows

Milestone: M50
Feature-ID: F5001
Status: COMPLETE

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0053](../../../docs/decisions/ADR-0053-plant-levels-of-detail.md) apply throughout.
- M, MG, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Make simplified versions of a plant.
  Weight: heavy
  Host: mac
  Depends on: none
  Requirements: spec.md R1, R2; D1
  Scope: meshoptimizer in the manifest. The versions of a mesh part in `assets`: surface simplification, fewer and larger leaves, an error in metres, the version table of MeshData, tests. No drawing and no cache.
  Read: engine/assets/include/aurore/assets/mesh_data.hpp, engine/assets/include/aurore/assets/gltf_mesh_importer.hpp, vcpkg.json, ADR-0002.
  Acceptance: The five plant models of the Sandbox get versions near 1/4, 1/16 and 1/64 of their triangles, or a stated reason to stop. The area of the foliage stays within 10%. The same input gives the same bytes. An image shows each version beside the original at its distance. The time in Release and Debug is recorded.
  Validation: M with -L assets, P.
  Evidence: 2026-12-25, code of d8a29297, M2 Pro, macos-debug: `ctest -L assets` 307/307. The whole suite passed (1576/1576) just before the last small edits (two clang-tidy findings, a guard for a part without area, comments, the copy of the DLL on Windows). Format and clang-tidy on the two new sources are clean. Same bytes on a second run for the five models.
  Versions, times in Release and Debug, and the image are in research.md, "The versions (T001)". The trunk, most dandelions and ferns and the wood of the firs stop early: their area would change by more than 10%, or fewer than 16 triangles would remain. Fir twigs are about 10% darker from 1/16, for T004 to judge.
  Not run locally: Windows and the sanitizers (CI of the PR). Internal choice: large pieces go last and keep their size (plan.md, "Making them").
  PR: https://github.com/etherhum/aurore-engine/pull/64

- [x] T002 — Load the versions in the background and cache them.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R1, R6; D2
  Scope: The cache file and its folder on both hosts, generation on a worker for the meshes that plants use, the versions in the buffers and the budget of the residency manager. Nothing in the project's files.
  Read: engine/residency/src/residency_manager.cpp (mesh path), engine/residency/src/mesh_upload.cpp, editor/user_settings.cpp, ADR-0045 Decision 4.
  Acceptance: The second opening computes nothing. A missing, short, damaged or outdated file is made again without an error for the user. Two editors at once do not damage a file. The scene opens as fast as before and the original draws until the versions are ready.
  Validation: M with -L residency, then the editor opened twice; macos-asan for the worker path; P.
  Evidence: 2026-12-25, code of 33366522, M2 Pro: CTest 1588/1588 on macos-debug; macos-asan, `[residency]`, `[resolution]`, `[scene_assets]` and `[plant_versions]`, 51 cases without a report. After that run, one test file changed (a clang-tidy finding) and its 13 cases passed again. Format and clang-tidy on the changed sources are clean. The tests cover missing, short, damaged and misplaced files, two writers at once, a full failure of the device or the folder, and a plant or a manager that goes meanwhile.
  Editor on `vegetation_scene.json`: the second opening makes nothing and loads in 4.2 s (first: 4.8 s, versions 6 s later) in Release. In Debug with Metal validation, two editors at once on an empty cache made the same five files, without an error. For the tree the cache adds 50 ms to an import of 2.3 s. The project's files do not change. `golden compare --scene foliage` passed (6 pixels by one level, KI-0029).
  Not run locally: Windows and the other golden cases, since nothing draws the versions yet.
  PR: https://github.com/etherhum/aurore-engine/pull/65

- [x] T003 — Draw each plant with the version it needs.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R2, R3, R4; D3
  Scope: The choice of a version per plant and view in the culling shader and its C++ twin, the indirect draws of each version, the dithered cross-fade, the limits in VegetationQuality. No change of the RHI interface.
  Read: engine/scene_renderer/src/features/vegetation_feature.cpp, engine/scene_renderer/include/aurore/scene_renderer/vegetation_logic.hpp, shaders/vegetation_cull.comp.slang, shaders/layouts/vegetation.slang, shaders/shadow_alpha.vert.slang, plan.md "Design".
  Acceptance: The C++ twin and the shader choose the same version in the tests. Picking and the wind work on every version. A camera that moves away and back shows no jump in the plants or their shadows. 50,000 plants stay under the memory cap. Clean API and shader validation. The six scenes without plants change no pixel.
  Validation: M with -L scene_renderer, MG, one short editor session that the human watches, P.
  Evidence: 2026-12-26, code of cab6ac03, M2 Pro: CTest 1593/1593 on macos-debug; after that run two test files changed (clang-tidy findings) and the 62 `[vegetation]` cases passed again. On the GPU with API and shader validation, the shader and its C++ twin choose the same versions for 6,000 plants in five views, and a camera path in the editor gives no message. 50,000 plants of three parts take under a fifth of the memory cap. Format is clean; clang-tidy too, except an SDK header error that unchanged GPU tests also have.
  `golden compare`: the six scenes without plants change no pixel; `grass`, `grass_low` and `foliage` differ, as planned until T004. In Release `grass` goes from about 35 to 6 ms of GPU time and `foliage` from 37 to 7 ms. 60 steps from 5 to 45 m show no jump. The human was asked to watch the plants and their shadows in motion in the editor, and accepted them and the delivery (2026-12-26, "Oui, livre la PR").
  Not run: Windows (T005). Picking was checked through the entity that each instance carries, and the wind through its unchanged vertex stages, not by hand.
  PR: https://github.com/etherhum/aurore-engine/pull/66

- [x] T004 — Set the limits for 120 frames per second.
  Weight: light
  Host: mac
  Depends on: T003
  Requirements: spec.md R5, R7
  Scope: The limits of each quality level, from the frame times and the image. The vegetation rows of docs/performance/mac-frame-times.md. New Mac references of the three scenes after the human approves their image.
  Read: docs/performance/mac-frame-times.md, engine/scene_renderer/src/quality.cpp, tests/golden/suite.json, KI-0029.
  Acceptance: The three scenes meet R5, or the miss is named with its cost. The human accepts the image against the old one, side by side and in motion.
  Validation: One series of the three scenes in Release, MG, P.
  Evidence: 2026-12-26, M2 Pro, Release, three runs per size: at 2462x1184 `grass_low` takes 3.31 ms, `grass` 5.83 and `foliage` 7.53 (medians; worst 7.60), so R5 is met. The frames were drawn without waiting for the display, by a temporary patch that is removed. Medium and Ultra were not timed. CTest 1593/1593 on macos-debug with origin/main merged; format is clean.
  The human was shown the old and new images side by side, was asked to watch the shadows in motion, and accepted both ("J'accepte, livre T004"). Three new Mac references; the six other scenes change no pixel. `grass_low` and `foliage` vary between runs beyond the old limits of KI-0029: the human accepted 500 pixels by 32 levels for these two (2026-12-26).
  `golden compare` passes for all nine scenes against the Mac set, but still ends in failure: `foliage` (0.145) and `grass_low` (0.096) exceed the FLIP limit of 0.075 against the Windows images, which predate the versions. T005 renews those and must check this again. Not run: Windows.
  PR: https://github.com/etherhum/aurore-engine/pull/67

- [x] T005 — Prove it on Windows and renew the references.
  Weight: light
  Host: windows
  Depends on: T004
  Requirements: spec.md R7
  Scope: The nine cases and one live session on the RX 7900 XTX, new Windows references of the three scenes, their FLIP values against the Mac set, the frame times before and after. Fixes for what M50 broke.
  Read: .agents/procedures/live-editor-check.md, tests/golden/suite.json, plan.md "Order".
  Acceptance: The six other scenes change no pixel. The human approves the three new images. The FLIP values of the Mac set against the new Windows set are recorded; a miss has a proven cause and an owner (T005a, human decision of 2026-12-26).
  Validation: G, P.
  Evidence: 2026-12-26, RX 7900 XTX, Windows 11, code of f97004a9, msvc-debug: `golden compare` passes on the nine cases with 0 changed pixels and clean logs, validation on. Before the renewal the six scenes without plants had 0 too. The human was shown the three new images beside the old ones: "Approve all three". Runs repeat every byte, also with an empty plant cache and in Release. The hidden [gpu] cases (41) and 604 tests of assets, residency, scene_renderer and rhi pass on 9ba487c6; 335 of assets and residency after the fix.
  Live editor: camera from 5 to 45 m and back, the four quality levels, Play and its stop, a clean exit, no validation message. Picking and the wind were not checked by hand. Frame times before and after are in research.md, "On Windows (T005)": 1.3 to 2.3 ms for `foliage` instead of 7.1.
  FLIP against the Mac set: `foliage` 0.095 misses the limit of 0.075; `grass` 0.051, `grass_low` 0.063. Cause, proven in research.md: meshoptimizer was fused on the Mac. Fixed by an overlay port, algorithm number 2 and a test of three plants, which fails with a fused library. The human chose "Fix now, Mac task next (Recommended)": T005a renews the Mac set. The first CI run failed on both Macs: the test compared vertex numbers, which follow the host's tangents; it now compares places. Not run here: the Mac's images.
  PR: https://github.com/etherhum/aurore-engine/pull/68

- [x] T005a — Renew the Mac references of the plants.
  Weight: light
  Host: mac
  Depends on: T005
  Requirements: spec.md R7
  Scope: New Mac references of the three scenes, made with the plants that both hosts now share. The vegetation rows of docs/performance/mac-frame-times.md if they moved.
  Read: research.md "On Windows (T005)", KI-0029, .agents/procedures/live-editor-check.md.
  Acceptance: The six other scenes change no pixel. The human approves the three new images. `golden compare` exits 0 on the Mac, so every scene is under the FLIP limit against the Windows set. The limits of KI-0029 do not grow.
  Validation: MG, P.
  Evidence: 2026-12-26, M2 Pro, code of 116bd5ad: three new Mac references, made with the plants that both hosts share. The six other scenes change no pixel. `golden compare` exits 0 in Release and in Debug with Metal's API validation, without an error in the logs; FLIP against Windows: `foliage` 0.039, `grass` 0.042, `grass_low` 0.049 (limit 0.075). CTest 1593/1593 on macos-debug (one case failed until `git lfs pull` had fetched the Windows images, then passed).
  The runs still take two images, inside the limits of KI-0029, which do not grow. Frame times did not move (medians of three runs at 2462x1184: 3.31, 5.87 and 7.13 ms). The human was shown the old, the new and the Windows images side by side and accepted (2026-12-26, "J'accepte, livre la PR").
  PR: https://github.com/etherhum/aurore-engine/pull/69

- [x] T006 — Converge M50.
  Weight: light
  Host: mac
  Depends on: T005a
  Requirements: spec.md R1 to R7
  Scope: Code versus spec, plan, ADR and tasks. The architecture page, code map, features, known issues and debt where the milestone made them false. Run the demo.
  Read: spec.md, plan.md, ADR-0053, docs/architecture/overview.md.
  Acceptance: Every requirement has evidence, and the human demo of plan.md runs from its commands.
  Validation: MG on the final code, the full CI matrix, P.
  Evidence: 2026-12-26: R1 to R7 have evidence in T001 to T005a; the review and the accepted limits are in plan.md, "Convergence (T006)". No code changed. README, notices, KI-0029 and the frame times were corrected. `golden compare` nine of nine on the final code. The full matrix runs on the final head and is linked in the PR.
  Demo, from its commands in Release, driven by the CLI: the tree at 7, 22 and 45 m and back, about 120 frames per second, plants moving in the wind at each distance, clean exit, no error in the log. The human accepted the images and the demo ("J'accepte, livre la PR"). Not recorded: a click on a distant plant; the test on the GPU checks the entity that picking reads.
  PR: https://github.com/etherhum/aurore-engine/pull/69
