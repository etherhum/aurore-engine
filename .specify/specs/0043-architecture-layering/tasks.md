# Tasks: 0043 - Layering and hygiene

Milestone: M42
Feature-ID: F4301
Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T004b, T005, T006, T007, T008.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0042; [research.md](research.md) for the touched finding; `docs/architecture/code-map.md` for the touched slice.
- **Gates:** none beyond the decision batch (spec "Execution rule"). Golden references are never updated without the human.

## Atomic tasks

- [x] T001 — Retire the legacy samples and keep one fixed-step clock.
  Weight: heavy
  Depends on: none
  Requirements: spec.md R5; ADR-0042 Decision 8.
  Scope: delete `textured_mesh_demo`, `pbr_demo`, `scene_demo`, `physics_demo` and their CMake, docs and CI-scope references; remove `INSTANCED_TRANSFORM=0` from `textured_mesh.*.slang`, `lit_common.slang`, `shadow_depth.vert.slang` and their permutation lists; remove `PhysicsBackend::step(float)` and `PhysicsSync::step`, porting their tests to `step_one_tick`/`TickClock`. Keep `HotReloadWatcher`.
  Read: common read set; research.md CORE-8 and RND-10 rows; `samples/CMakeLists.txt`; `engine/physics` backend interface; `engine/simulation/src/tick_clock.cpp`.
  Acceptance: no sample or shader references `INSTANCED_TRANSFORM=0`; one fixed-step accumulator (`TickClock`); the remaining samples build; the editor's output is unchanged.
  Validation: V-CPU `-L physics -L simulation -L shader_system -L scene_renderer`; V-GOLDEN all eight cases at zero tolerance (shared shaders); V-CI.
  Evidence: msvc-debug at 2dbea1a (Windows 11, MSVC, Vulkan GPU): configure and build passed, remaining samples (platform, triangle, lighting, volume, atmosphere_check) built. Full ctest 1342/1342 passed; -L physics 166/166, simulation 127/127, shader_system 51/51, scene_renderer 194/194. scripts/verify_quality.ps1 -Check Format passed for 493 files. aurore golden compare matched 8/8 cases (clusters, courtyard, fog, foliage, grass, noon, sunset, terrain) at zero error and 0 changed pixels in build/golden-17975067018275284: the editor output is unchanged.
  Evidence: grep finds no INSTANCED_TRANSFORM in shaders, engine, editor, samples or tests; the textured mesh and shadow vertex stages lost their permutation lists. PhysicsBackend::step(float) and PhysicsSync::step are gone, so TickClock is the one fixed-step accumulator; tests run through tests/physics_frames.hpp (TickClock plus step_one_tick, or PhysicsSync::tick with reconcile on a zero-tick frame, as PlaySession does). Three sync tests that relied on a zero-tick write-back now check the pose after the next tick. Historical records naming the samples stay as written.
  PR: [#284](https://github.com/etherhum/aurore-engine-archive/pull/284) (sole owned PR).

- [x] T002 — Split ids and types so the ECS and scene never reach the renderer.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1; ADR-0042 Decisions 1-2.
  Scope: `core::AssetId` with JSON and hash (scripted rename of `assets::AssetId`); header-only `aurore_physics_types`; `HeightImage` out of `assets`; `ecs` links `core` (+ physics types); `scene` links what it uses explicitly; a layering CTest over the CMake link closure.
  Read: common read set; research.md CORE-1 row; `engine/ecs/CMakeLists.txt`, `engine/assets/CMakeLists.txt`, `engine/scene/CMakeLists.txt`; `aurore/ecs/components.hpp`; `aurore/assets/asset_id.hpp`.
  Acceptance: `components.hpp` no longer includes `physics_backend.hpp`; the layering test passes and fails when a forbidden link is added; scenes load unchanged.
  Validation: V-CPU full suite (87 and 54 includers); clang-asan locally for the move; V-CI.
  Evidence: Windows x64 at 4ec43f0, scripts/dev.ps1 configure/build/test on msvc-debug and clang-asan (explicit CMAKE_CXX_COMPILER:FILEPATH for clang-cl, serial link retry after a file lock). Both full CTest suites passed 1343/1343, including test_asset_id.cpp, test_scene_save_load.cpp, test_sandbox_content.cpp and test_terrain.cpp. scripts/verify_quality.ps1 -Check Format passed 495 files. No schema or rendering behavior changed.
  Evidence: ctest --preset msvc-debug -R ^layering$ passed. Negative probe at 4ec43f0 using tests/layering.cmake in a standalone CMake project with INTERFACE targets and aurore_scene -> aurore_bridge -> $<BUILD_INTERFACE:aurore_X> failed as expected for each X in assets, materials and rhi. The ECS and scene include neither physics_backend.hpp nor assets headers. ADR-0042 types use a separate include root. core owns HeightImage samples and assets retains the decoders.
  PR: [#285](https://github.com/etherhum/aurore-engine-archive/pull/285) (sole owned PR).

- [x] T003 — Make ECS lookups dense and views allocation-free.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R2; ADR-0042 Decision 3 (amends ADR-0008).
  Scope: `registry.hpp`, `view.hpp`, `sparse_set.hpp`: sequential type ids, pools in a vector, `const` `has/get/view` that never insert, views iterating the smallest pool with cached pointers; a Catch2 benchmark case; ADR-0008 amendment line.
  Read: common read set; research.md CORE-5 row; ADR-0008; `engine/ecs/include/aurore/ecs/*.hpp`.
  Acceptance: no `type_index` or `unordered_map` on the hot path; benchmark numbers before and after recorded; behavior unchanged.
  Validation: V-CPU `-L ecs -L scene -L simulation`, then the full suite; clang-asan locally; V-CI.
  Evidence: ec9e582 on Windows x64, scripts/dev.ps1 configure/build/test. msvc-debug labels ecs 637/637, scene 761/761, simulation 128/128. Full msvc-debug and clang-asan (explicit CMAKE_CXX_COMPILER:FILEPATH for clang-cl) each passed 1345/1345. Format passed 496 files. tests/test_view.cpp covers const references, missing pools, smallest-pool order, unrelated pool growth and recycled generations. A standalone MSVC /MDd _CrtSetAllocHook probe over View and ConstView (10k entities, int/long/EntityGuid intersection plus missing float and double) counted 0 allocations or reallocations, checksum 20000.
  Evidence: plan.md "T003 measurements" and tests/test_ecs_benchmark.cpp, clang-release aurore_tests.exe '[!benchmark]' --benchmark-samples 40 --benchmark-resamples 1000. Mean microseconds per scan, 79be159a plus benchmark to ec9e582. 10k has/get/view 156.82/147.90/196.53 to 20.63/12.33/9.11. 100k 1559.34/1492.45/1961.98 to 270.39/125.03/96.03. Pools use process-local ids. Only the independent GUID reverse index retains hashing. SparseSet already exposes its dense indices and const access, so its storage stays unchanged.
  Evidence: On 8fb1a9a the changed registry header triggered clang-analyzer-security.ArrayBound in the character determinism test via GLM quaternion indexing. Reproduced with clang-tidy -p=build/clang-analysis tests/test_character_system.cpp. Reading all four named components preserves the bit comparison and clears the diagnostic. Rebuilt and repeated both full suites on the corrected test, 1345/1345 each including the recorded action sequence.
  PR: [#286](https://github.com/etherhum/aurore-engine-archive/pull/286) (sole owned PR).

- [x] T004 — Move domain types into a world module and generation into a procedural module.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R1; ADR-0042 Decision 1.
  Scope: `engine/world` (`aurore::world`): components, hierarchy, world transform, terrain and vegetation data, eligibility rules; `engine/procedural` (`aurore::procedural`): terrain noise and vegetation scattering; scripted `ecs::` to `world::`/`procedural::` rename; empty placeholders deleted; umbrella wiring; layering test extended; code map regenerated.
  Read: common read set; research.md CORE-12 row; `engine/CMakeLists.txt`; `engine/scene/CMakeLists.txt`; `terrain.cpp:40-107`; `vegetation_scatter.cpp`.
  Acceptance: `ecs` holds only the kernel; `world` links neither `procedural` nor `scene`; `scene` holds only I/O; saving each Sandbox scene before and after gives identical bytes.
  Validation: V-CPU full suite; byte comparison of Sandbox saves; V-CI.
  Evidence: 8aea98b Windows x64, MSVC Debug configure/build and scripts/dev.ps1 test passed 1345/1345 including layering. All 23 public world/procedural/scene headers passed standalone cl /Zs. Format passed 502 files. tests/layering.cmake rejected 18 indirect links in an isolated INTERFACE fixture via a bridge with BUILD_INTERFACE (all five roots to rhi, assets, materials plus world to scene and procedural, procedural to scene). Simulation uses world directly. Scene delegates parenting to world and keeps JSON adapters, migrations and sidecar codecs.
  Evidence: Standalone MSVC Debug driver using Scene::load then Scene::save on every projects/Sandbox/Assets/Scenes/*.json with a fresh Scene per file and the same output basenames. Linked separately against e94e19c and 8aea98b. Compared names and byte sequences in build/43t4-before and build/43t4-after, 11/11 identical (character_course, fog_scene, sky_scene, starter_scene, terrain_scene, vegetation_scene and two .r16, two .splat, one .veg). No project files modified.
  Evidence: 8aea98b, msvc-debug aurore golden compare on Vulkan, build/golden-17975103854699857. All 8 cases passed with zero changed pixels and zero maximum error. All editor logs show validation=true and instance teardown without Vulkan diagnostics. Only ignored KHR_materials_specular, KHR_materials_ior and KHR_texture_transform import warnings in grass and foliage, also present in the T001 run.
  PR: [#287](https://github.com/etherhum/aurore-engine-archive/pull/287) (sole owned PR).

- [x] T004b — Rename the scene module to scene_io.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R1; ADR-0042 Decision 1.
  Scope: a scripted rename of `aurore_scene` to `aurore_scene_io`: directory `engine/scene_io`, namespace `aurore::scene_io`, include paths `aurore/scene_io/*`, CTest label `scene_io`, docs and code map; no behavior change and nothing else in the PR.
  Read: common read set; `engine/scene/CMakeLists.txt`; `tests/CMakeLists.txt` label derivation; `aurore/scene/scene.hpp` includers (69).
  Acceptance: no `aurore::scene::` or `aurore/scene/` reference remains; Sandbox saves byte-identical; the layering test names `scene_io`.
  Validation: V-CPU full suite; byte comparison of Sandbox saves; V-CI.
  Evidence: f587dca Windows x64, MSVC Debug configure/build and scripts/dev.ps1 test passed 1345/1345 including layering; the generated layering script checks root aurore_scene_io and forbids it to world, procedural and ecs. ctest -L ^scene_io$ selects 545 tests, -L ^scene$ none. Format passed 502 files (14 reflowed by the longer name). No aurore::scene::, aurore/scene/, aurore_scene or engine/scene/ reference remains in engine, editor, tests, tools, samples or CMake; historical records stay as written.
  Evidence: Standalone MSVC Debug driver (Scene::load then Scene::save on every projects/Sandbox/Assets/Scenes/*.json, fresh Scene per file) linked against 8aea98b (code identical to main 3e2b5fa) and against f587dca. Outputs build/43t4b-before and build/43t4b-after: 11/11 files byte-identical (six scenes, two .r16, two .splat, one .veg). No project files modified. No golden or live run: the rename changes no rendering or editor behavior.
  PR: [#288](https://github.com/etherhum/aurore-engine-archive/pull/288) (sole owned PR).

- [x] T005 — Adopt the error policy and crash-safe scene saves.
  Weight: heavy
  Depends on: T004b
  Requirements: spec.md R3, R7 (CORE-15 disposition); ADR-0042 Decisions 4-6 (amends ADR-0009).
  Scope: `core::Error`; `core::fs::write_atomic` replacing `assets::write_file_atomic`; content-addressed sidecars with the scene replaced last and stale sidecars removed; `Scene::save/load` returning `expected` and split into helpers; a parent map; `component_registry()` split per component; sidecar byte layouts documented; ADR-0009 amendment line.
  Read: common read set; research.md CORE-9, CORE-10, CORE-15 rows; ADR-0009; `engine/scene_io/src/scene.cpp` (ranges); `terrain.cpp`, `vegetation.cpp` save paths; `asset_metadata.cpp`.
  Acceptance: a fault-injection test failing after any write leaves the previous scene loadable; round-trip and v1-v6 migration tests pass; unchanged data keeps its sidecar name.
  Validation: V-CPU `-L scene_io -L assets -L editor`; V-LIVE save and reload a terrain and vegetation scene on a temp Sandbox copy; V-CI.
  Evidence: 5c84cf5 Windows x64, MSVC Debug configure/build and scripts/dev.ps1 test passed 1356/1356 (11 new cases in test_core_fs and test_scene_save_commit). Format passed 508 files; dev.ps1 tidy on the changed files passed. clang-asan build and ctest -L scene_io|assets|editor|core passed 995/995; dev.ps1's ASan runtime lookup rejects the cache entry CMAKE_CXX_COMPILER:UNINITIALIZED, so the same vcvars, VCPKG_ROOT and clang resource PATH were set by hand. An independent code-reviewer pass found no blocking defect; its should-fix items (byte-compared sidecar reuse, exact own-name stale rule, self/cyclic parent_ref refused, stray metadata exception mapped to Parse, legacy-rename test, Sandbox README) are applied and covered.
  Evidence: Acceptance: WriteFaultScope lets 0, 1 and 2 writes succeed: each save returns Io, the directory snapshot is unchanged (no new, removed or .tmp file) and the previous scene reloads with its heights; with 3 writes the save commits. A resave of unchanged data writes only the scene (a fault after one write does not trigger) and keeps every sidecar name. Round-trip and v1-v6 migration tests in test_scene_save_load and test_scene_migration pass, their failure checks now pinned to Invalid, Unsupported or Parse. A failed load (missing, not JSON, unknown version, bad or cyclic parent, malformed Transform) leaves entities and settings unchanged.
  Evidence: 5c84cf5 msvc-debug editor, AMD Radeon RX 7900 XTX, validation=true, temp Sandbox copy %TEMP%/aurore-live-20261217-192356, -FixedStep 0, driven by aurore CLI. Loaded main's vegetation_scene (legacy terrain0/vegetation7 sidecars) from a legacy folder; scene save renamed them to terrain.5543b3ff648f397a.r16, terrain.7f50dd2ce31fc966.splat and vegetation.dd338e878a23f028.veg, the hashes of the regenerated Sandbox files, and removed the legacy files; a resave kept the same four files. Reload capture was byte-identical to the pre-save one. Deleting the vegetation entity and saving removed the .veg; the reload succeeded. Log: only the known KHR_* glTF import warnings, then Vulkan instance destroyed.
  Evidence: 5c84cf5 aurore golden compare, build/golden-17975316909217364: all 8 cases passed with zero maximum and mean error; logs show validation=true and no Vulkan diagnostics beyond the known KHR_* import warnings in grass and foliage. The terrain and vegetation Sandbox scenes were regenerated once by their [.] generator tests: the sidecar bytes equal main's (cmp, git R100 renames) and only the JSON references change; no golden reference changed.
  PR: [#289](https://github.com/etherhum/aurore-engine-archive/pull/289) (sole owned PR).

- [x] T006 — Clean up logging, UTF-8 paths and shared helpers.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R4; ADR-0042 Decision 7.
  Scope: `aurore/core/logging.hpp` without spdlog; cached categories, runtime level, `--log-level` (editor and `scripts/dev.ps1`), `AURORE_LOG_ACTIVE_LEVEL`; tests that attach spdlog sinks move to the log ring; UTF-8 path helpers replacing the 115 `.string()` calls; `/utf-8`; shared `is_finite` and wide-string helpers; a path-string check in CI; KI-0023 closed.
  Read: common read set; research.md CORE-8, CORE-11, CORE-14 rows; `engine/core` logging; KI-0023.
  Acceptance: no spdlog include outside `core/src`; the KI-0023 reproduction opens a project under a non-ASCII path; Release strips trace calls.
  Validation: V-CPU full suite; a Release build; clang-asan build; V-LIVE editor on a non-ASCII temp Sandbox path; V-CI.
  Evidence: e55a8a1 Windows x64, MSVC Debug configure/build and scripts/dev.ps1 test passed 1364/1364 (new: test_core_utf8, a non-ASCII sidecar round trip in test_scene_save_commit, the --log-level parser case, three smoke cases). msvc-release built and its [smoke],[utf8],[math] cases passed 7/7, including the STATIC_REQUIRE that trace calls are compiled out (evaluated 0). Format (now running check_path_strings.ps1 first) passed 512 files; dev.ps1 tidy passed 306 files. clang-asan full ctest passed 1364/1364 with the vcvars, VCPKG_ROOT and clang resource PATH set by hand (dev.ps1's ASan compiler lookup, as in T005).
  Evidence: Acceptance: no spdlog include or link outside engine/core/src/logging.cpp and engine/core/CMakeLists.txt (PRIVATE). check_path_strings.ps1 finds no path.string()/generic_string() in engine, editor, tools or samples. The first clang-asan run failed four play-session cases: a test helper listed %TEMP% through path.string() and threw on the live run's %TEMP%/aurore-界面テスト folder; it and the terrain/vegetation scene-folder helpers now use to_utf8, and both suites passed with that folder present.
  Evidence: e55a8a1 msvc-debug editor, AMD Radeon RX 7900 XTX, validation=true, driven by the aurore CLI. KI-0023 reproduction (%TEMP%/aurore-ki23/ + 150 x U+754C, --log-level debug): the project opened (Project 'KI-0023' logged); a scene save there is refused by the existing 511-byte scene path limit, which KI-0023 now states. Sandbox copy under %TEMP%/aurore-界面テスト: vegetation_scene loaded, saved as copie-é界.json with copie-é界.terrain.5543b3ff648f397a.r16, .terrain.7f50dd2ce31fc966.splat and .vegetation.dd338e878a23f028.veg on disk, equal to the names the JSON records; the reload capture was byte-identical; sphere.glb imported; exit 0. Log: only the known KHR_* glTF warnings. A --log-level warning run wrote an empty log.
  Evidence: e55a8a1 aurore golden compare (before the review fixes, same renderer code), build/golden-17975337146663606: all 8 cases passed with zero maximum and mean error. An independent code-reviewer pass found one must-fix, now fixed and covered: sidecar names and other UTF-8 text were joined to paths through the code page (mojibake sidecar names on disk in the first live run). Its should-fix items are applied: shader intermediates, dev.ps1 -LogLevel case, helper contract comments, core tests, the remaining local finite and quaternion checks.
  PR: [#290](https://github.com/etherhum/aurore-engine-archive/pull/290) (sole owned PR).

- [x] T007 — Share the RHI test fakes and keep RHI headers to contracts.
  Weight: light
  Depends on: none
  Requirements: spec.md R6.
  Scope: `tests/fake_rhi.hpp` with `FakeDeviceBase` and `FakeCommandListBase`, adopted by the 3 fake devices and 6 fake command lists; history comments in `engine/rhi/include` reduced to contracts.
  Read: common read set; research.md RHI-16 row; `tests/counting_device.hpp` (ranges); `tests/null_device.hpp`.
  Acceptance: adding a `Device` call needs one fake change; `counting_device.hpp` shrinks substantially; tests unchanged in behavior.
  Validation: V-CPU `-L rhi -L scene_renderer -L materials`; V-CI.
  Evidence: 8119d31 Windows x64, MSVC Debug build; scripts/dev.ps1 test -Label rhi 193/193, -Label scene_renderer 194/194, -Label materials 105/105 and the full suite 1364/1364 (the same count as before: no test added or removed, behavior unchanged). Format passed 512 files; dev.ps1 tidy on the changed files passed 148 (its first run caught partial designated initializers in the new slot pools under clang -Werror; fixed with a constructor).
  Evidence: Acceptance: tests/fake_rhi.hpp holds FakeDeviceBase and FakeCommandListBase; grep finds no other rhi::Device or rhi::CommandList subclass outside engine/rhi/vulkan, so a new RHI call needs one fake change. The 3 devices (CountingDevice, NullDevice, the material FakeDevice) and 6 command lists (Job/FrameCommandList, Grass, Terrain, Vegetation and frame recorders) derive from them; 65 empty overrides, the material FakeDevice's 30 no-op overrides and the NullDevice copy are gone. counting_device.hpp shrank 1152 -> 1092 lines (-5%), less than the audit expected: the rest mirrors backend contracts and keeps its 38 getters so 295 test call sites stay unchanged (plan as-built note).
  Evidence: RHI headers: comments keep contracts and ADR references; grep finds no task ID, spec, milestone or Phase reference in engine/rhi/include. Stale statements corrected: sync.hpp's swapchain-only image barriers, command_list.hpp's 'render graph is the only caller' of transition_image and 'the render graph places the dispatch barrier', pipeline.hpp's compute-pipeline history, descriptor.hpp's M7/spec 0008 narrative. Comment-only header changes: no golden or live run applies.
  PR: [#291](https://github.com/etherhum/aurore-engine-archive/pull/291) (sole owned PR).

- [x] T008 — Converge M42 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T004b, T005, T006, T007
  Requirements: spec.md R1-R7; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; the audit disposition (ED-6, CORE-15, RHI-9/12/17 moved); known-issues, debt and code-map updates; the full local suite and a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the golden suite passes unchanged; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI (`gh workflow run CI --ref <branch>`).
  Evidence: 7add686 Windows x64, code vs spec, plan and T001-T007. R1 T002/T004/T004b and ctest --preset msvc-debug -R layering passed. R2 T003 measurements below. R3 T005 plus the repair regression below. R4 T006 and KI-0023 plus the Unicode demo. R5 T001 and all eight unchanged goldens. R6 T007 shared bases and contract comments verified, retaining the counting fake's validation and getters. R7 docs/technical-debt.md M42 audit disposition and KI-0018 map ED-6 and CORE-15 to their source evidence and the remaining work to 0044:T001-T003. Full-matrix CI required before delivery.
  Evidence: Windows x64 a4582a0, plan T003 clang-release [!benchmark] 40 samples, 1000 resamples. Two runs of has/get/view in us at 10k and 100k: 20.65/13.91/11.80 and 304.79/133.93/111.14, then 20.84/13.35/10.70 and 317.95/145.31/121.67. Slower than the T003 post-change sample, still well below its pre-change times. No change to registry, view or the benchmark since ec9e582. Timing variation remains unexplained. Local logs build/m42-bench{,2}.log.
  Evidence: 7add686 scripts/dev.ps1 configure/build/test msvc-debug passed 1364/1364. tests/test_scene_save_commit.cpp "a sidecar edited*" failed twice within one run before a4582a0 (missing heights and file), then passed 13 assertions. WriteFaultScope(1) fails the scene write after a repair. Cleanup now keeps repaired names referenced by the previous scene. Format passed 512 files at a4582a0, clang-format --dry-run --Werror on both final files passed. dev.ps1 tidy passed both translation units with nonfatal warnings in existing code (build/m42-tidy.log).
  Evidence: 7add686 msvc-debug RX 7900 XTX, aurore golden compare, build/golden-17975393359013619. Clusters, courtyard, fog, foliage, grass, noon, sunset and terrain each had 0 changed pixels, max and mean error 0. All editor.log files show validation=true through teardown, no Vulkan diagnostics, only known KHR_* glTF import warnings in grass and foliage. No references changed.
  Evidence: M42 demo in plan.md, msvc-debug RX 7900 XTX, %TEMP%/aurore-界/aurore-live-20261217-212738. At a4582a0 Paint Rock recorded 35 x 34 samples with -FixedStep 0.016 (0 froze painting). CLI save replaced terrain_scene.terrain.7f50dd2ce31fc966.splat with da4447abead5dd4e, kept 5543b3ff648f397a.r16. Repeated save/load and Play/Stop at 7add686 after adding the missing debug diagnostic. Both runs restored the authored scene, paint.png, reload.png, check.png and check2.png had identical SHA-256. editor.log and recheck.log show validation=true, no warnings or errors through teardown. recheck.log reports 2 referenced and 0 new sidecars at debug level.
  PR: [#292](https://github.com/etherhum/aurore-engine-archive/pull/292) (sole owned PR).
