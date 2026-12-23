# Tasks: 0047 - Cross-platform foundations

Milestone: M46
Feature-ID: F4701
Status: IN_PROGRESS

## Shared task contract

- Read [Spec and decisions](spec.md), [plan](plan.md), [research](research.md),
  [ADR-0047](../../../docs/decisions/ADR-0047-cross-platform-foundations.md) and
  [ADR-0048](../../../docs/decisions/ADR-0048-host-aware-delivery.md) apply throughout.
- Read the constitution, checkpoint, index, relevant roadmap phase and the named
  sources before each task. Follow the [task template](../../templates/task-template.md).
- W, M, G, P and C refer to [validation](plan.md#validation). Always run state checks
  and applicable CI. A build does not prove a live scenario. A cross-host test needs
  evidence on each applicable machine. Keep each evidence line under 800 characters.
- Use the recorded execution host for replay and the current host for selection.
  Convergence depends transitively on every task. T015a and T015b are independent.
- Mac CI uses GitHub-hosted machines only ([amendment](spec.md#plan-amendments), 2026-12-22). From T004a
  to T016, every code PR runs the Windows and the Mac checks.

## Atomic tasks

- [x] T001 — Make task selection host-aware.
  Weight: heavy
  Host: windows
  Depends on: none
  Requirements: spec.md R1
  Scope: Introduce one host resolver (`any`, `windows`, `mac`) for the ledger, checkpoint, verifier and /next. Update the template, agent instructions and fixtures. Retain the old CI during bootstrap.
  Read: ADR-0048 Task selection, AGENTS.md §§1, 2, 11, scripts/update_state.ps1, verify_project_state.ps1 and their tests.
  Acceptance: The checkpoint and /next show the required Host. With T001 and T002 complete, Windows selects T008 and macOS selects T003. Both can select eligible any work. Replaying a recorded choice gives the same answer on an independent verifier. Historical ledgers keep strict order. An owned PR, a blocked or approval task and an incomplete dependency cannot be skipped.
  Validation: P on Windows with both simulated hosts, including unsupported tags (GPU and UI variants), cycles, incompatible rows, independent work, unknown hosts, convergence and PR recovery. Repeat natively in T003.
  Evidence: 2026-12-21, 3acaf6b, Windows x64 PowerShell 7. scripts/test_project_state.ps1 (69), test_update_state.ps1 (10), test_ci_change_scope.ps1 (59) and test_deliver.ps1 (10) passed. Git fixtures used normal Windows temp after sandbox path limits. verify_project_state.ps1 -CheckTracked -RequireReady, update_state.ps1 -Check and code map clean. On a copied M46 ledger, update_state.ps1 -Preview -AfterMerge -ExecutionHost windows/mac selected T008/T003 after T002 and T015b on both after T015a. Native Mac rerun in T003. See PR #324 and host fixtures.
  PR: #324 https://github.com/etherhum/aurore-engine-archive/pull/324

- [x] T002 — Inventory CPU tests and isolate the Windows backend.
  Weight: heavy
  Host: windows
  Depends on: T001
  Requirements: spec.md R2, R3
  Scope: Separate generic RHI and CPU targets from platform-specific sources and GPU tests. Introduce the case inventory and preserve the Windows aggregate and real GPU coverage.
  Read: build.md, CMakeLists.txt, engine/CMakeLists.txt, engine/rhi/CMakeLists.txt, tests/CMakeLists.txt, tests/layering.cmake.
  Acceptance: List every existing discovered case with label and target. No case vanishes. A neutral consumer compiles without Vulkan headers. Reject a deliberate backend link in the CPU closure.
  Validation: W full with old/new discovery diff, layering negative fixture, editor launch, G and all hidden GPU cases after target changes.
  Evidence: 2026-12-21, 41ad49e Windows x64 MSVC Debug dev.ps1 configure/build/test passed 1427/1427 (build/t002-ctest.log). ctest --show-only=json-v1 vs 30cf81b had identical names and labels, hidden GPU names and tags unchanged. scripts/test_inventory.ps1 listed 1358 CPU, 5 asset, 35 shader, 28 Windows, 1 layering, 16 hidden. CSV replay passed and missing row rejected (build/t002-cases.csv). RHI headers compiled with SDK entry points shadowed. Layering rejected the deliberate Vulkan link (build/t002-layer.log). MSVC Release aurore_shader_tests passed 32/32 to check Debug-only watcher separation. Format passed 586 files.
  Evidence: 41ad49e MSVC Debug RX 7900 XTX, aurore_tests "[gpu]" passed 9/9 with 309 assertions (build/t002-gpu.log), only intentional invalid bindings, push size and recording failures. aurore golden compare 9/9 zero changed pixels (build/t002-golden.json, build/golden-17978813043855832/*/editor.log). dev.ps1 editor -Scene Assets/Scenes/sky_scene.json -Detach on temp Sandbox, CLI wait-frames, capture, logs, file.quit all OK (PID 17808, %TEMP%/aurore-live-20261221-203036/view.png and editor.log). Live and golden logs through teardown validation=true, no Vulkan diagnostics, known ignored glTF extensions only. Mac execution pending T003 onward.
  PR: #325 https://github.com/etherhum/aurore-engine-archive/pull/325

- [x] T003 — Prove the Apple Silicon toolchain and dependency closure.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R2, R3, R6
  Scope: Qualify the manifest by OS, add a native bootstrap probe and record exact SDK, compiler, triplet, dependencies, Slang and Metal tools. Keep existing overlay and registry pins.
  Read: build.md, vcpkg.json, vcpkg-configuration.json, CMakePresets.json, docs/setup/toolchain.md, ADR-0045.
  Acceptance: Compile, link and execute the C++23 operations in build.md and real enkiTS and Jolt probes. Resolve SDL3, ImGui and all portable ports without Win32, GameInput, Vulkan or VMA. Record verified tool hashes and any required manual Xcode prerequisites.
  Validation: M clean and cached probe on M2 Pro, P native selector tests, missing-tool and wrong-architecture negatives. W verify dependency resolution. Stop on unsupported dependencies.
  Evidence: 2026-12-21, bf17a9c, M2 Pro 16 GB, macOS 27.0 beta 26A5421a, Xcode 27.3 (27C47), AppleClang 21.0.0. scripts/bootstrap_mac.sh probe --clean built all 14 packages from source and passed in 82 s (1.7 GB peak), cached in 8 s: C++23, enkiTS, Jolt, SDL3, ImGui, the other portable ports, three Metal libraries, no Win32, GameInput, Vulkan or VMA. scripts/test_bootstrap_mac.sh rejected 14/14. Digests in docs/setup/macos.md.
  Evidence: bf17a9c, P native on macOS PowerShell 7.7.1: test_project_state 69, test_update_state 10, test_deliver 10, test_ci_change_scope 59, test_dispatch_full_ci 5 passed, and update_state.ps1 -Preview -AfterMerge selected T003 (mac). W: vcpkg --dry-run plans for a simulated x64-windows triplet are identical before and after the manifest change.
  Evidence: 2026-12-21, 2b0b1df, repeated on public macOS 27.3.1 (26C91), same Xcode, compiler, Slang and vcpkg. Clean probe passed in 81 s (1.6 GB peak), cached in 9 s with 14 packages restored, deployment target 27.3, rejection cases 14/14. The beta run above is kept as history. The real Windows resolution and build are checked by the quality-gate of PR #326.
  PR: #326 https://github.com/etherhum/aurore-engine-archive/pull/326

- [x] T004 — Build and test the portable engine core on Mac.
  Weight: heavy
  Host: mac
  Depends on: T002, T003
  Requirements: spec.md R2, R3
  Scope: Add native Debug and Release presets, portable warning policy and minimal POSIX configure/build/test entry point. Build core, assets, ECS, world, procedural, scene I/O, physics and simulation with their tests.
  Read: build.md, engine/core, engine/assets, engine/physics, engine/scene_io and tests/test_asset_database.cpp.
  Acceptance: Native binaries run without GPU or Windows runtime. Assets link without RHI. Scene, terrain and vegetation fixtures round-trip, including UTF-8 paths, interrupted saves and case-sensitive volumes. No change to on-disk formats.
  Validation: M Debug and Release, W affected tests, layering check and compare portable case names. Treat platform-dependent numerical failures individually.
  Evidence: 2026-12-22, b66cdd4, M2 Pro 16 GB, macOS 27.3.1, Xcode 27.3, AppleClang 21.0.0, arm64-osx. scripts/dev.sh build and ctest --preset macos-debug and macos-release: 409/409 each, layering included. Clean Debug build 15.6 s with cached dependencies, 3.3 GB peak. Test binaries are arm64 and link only libc++ and libSystem. No Vulkan, VMA or GameInput port installed. scripts/test_inventory.ps1 is the same in Debug and Release (403 CPU, 5 asset, 1 layering, 1 hidden).
  Evidence: Before commit, same C++ sources: a fresh copy on a case-sensitive APFS volume, in a path with a space and an accent and with a non-ASCII TMPDIR, configured, built and passed 409/409. Scene, terrain and vegetation round trips and injected save faults are in that suite. A power loss was not simulated. All 409 case names are among the 1427 of the Windows msvc-debug job of run 50933366742.
  Evidence: b66cdd4: scripts/test_bootstrap_mac.sh 19/19, bootstrap_mac.sh probe passed with the Jolt rtti feature, test_project_state 69, test_update_state 10, test_ci_change_scope 59, test_deliver 10. vcpkg --dry-run plans for a simulated x64-windows triplet are identical before and after. Platform differences fixed one by one: Jolt typeinfo, atan2f at a half-turn, wchar_t size (build.md). The Windows build and tests are checked by the quality-gate of PR #4. No visual change, so no golden run.
  PR: #4 https://github.com/etherhum/aurore-engine/pull/4

- [x] T004a — Run the portable core in CI on a hosted Mac.
  Weight: heavy
  Host: any
  Depends on: T004
  Requirements: spec.md R1, R2, R3
  Scope: Add one arm64 job to CI on the GitHub-hosted `xcode-27` image that configures, builds and tests the T004 Debug preset. Install the pinned tools with scripts/bootstrap_mac.sh, cache dependencies and compiler output, and make quality-gate require the job on every code PR.
  Read: ADR-0048 Amendment, ADR-0050, .github/workflows/ci.yml, .github/actions/setup-windows, scripts/bootstrap_mac.sh, scripts/dev.sh and docs/setup/macos.md.
  Acceptance: The job selects a recorded Xcode and fails on a missing tool, an empty test discovery or a failed test. The gate rejects a missing, skipped, cancelled or failed Mac job when it applies. Documentation PRs do not start it. The Windows checks do not change.
  Validation: C on its own PR with a cold and a cached run, times and peak memory recorded, and a gate fixture for each rejected result. Record the image contents that T007 needs, including the Metal toolchain.
  Evidence: 2026-12-22, hosted xcode-27 image 20261216.0451.1 (macOS 27.0.1, virtual M1, 3 cores, 7 GB), Xcode 27.3 (27C47) selected over the default 27.1. macos-debug passed 409/409 in each run. Cold run 51014110653 (99c4a3e2): job 7 min 3 s, configure 4 min 9 s, build 1 min 45 s, tests 10 s. Cached run 51016993312 (02047b14): job 1 min 35 s, 202/202 compiler cache hits. The case names equal those of the local macos-debug build.
  Evidence: Peak memory 1274 MB, no swap: build processes sampled every second in cold run 51017463441 (02047b14, 0/202 cache hits, 409/409). That run was dispatched by hand for this figure and its other jobs were then cancelled; it is not a full-matrix pass. The figure printed by the first run (12.5 GB) counted shared memory several times and is discarded.
  Evidence: scripts/test_ci_quality_gate.ps1: 32/32, with the Mac job missing, skipped, cancelled and failed each rejected; removing the job from the gate script makes 6 cases fail. The workflow's own step scripts, run locally with stub commands, stop on a failed configure, build or test and on an empty discovery. setup-macos stops when Xcode 27.3 is absent. On a documentation change the job has the same condition as the Windows ones and the gate requires it to be skipped (fixture; no documentation PR was opened).
  Evidence: PR run 51016993312 on 02047b14: quality-gate, msvc-debug, clang-asan, clang-tidy 1-4, clang-format and state checks passed. The Windows jobs are unchanged in ci.yml. Daily full run 51013101167 on main (a6bf8752) passed. For T007: the image has no Metal toolchain (xcodebuild -downloadComponent MetalToolchain); its contents are in docs/setup/macos.md.
  PR: #5 https://github.com/etherhum/aurore-engine/pull/5

- [x] T005 — Verify shared jobs and Jolt on Apple Silicon.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R3, R6
  Scope: Wire the per-OS thread hook for native worker QoS and exercise the real pool, scratch, nested waits and Jolt integration with bounded concurrency.
  Read: ADR-0045 Decisions 1–3, engine/core/src/job_system.cpp, engine/physics/jolt, tests/test_job_system.cpp, test_physics_backend.cpp and test_vegetation_collision.cpp.
  Acceptance: One pool across repeated worlds. No leaked or stuck jobs. One and multiple workers give matching transforms on the same host. Record 50k forest and jobs benchmarks with native provenance.
  Validation: M repeat stress and lifecycle tests, compare medians with configuration and host stated. W core/physics/simulation. Do not equate cross-CPU bit equality with per-host determinism.
  Evidence: 2026-12-22, f76ecee1, M2 Pro 16 GB, macOS 27.3.1, AppleClang 21.0.0. ctest --preset macos-debug 413/413. Workers run at QOS_CLASS_USER_INITIATED, read back from a job on a test pool and on engine_pool(). Ten worlds on the 11-worker engine pool equal a one-worker pool bit for bit on this host; the 1 and 4 worker case passes too. The process held 13 threads throughout those worlds: main, 11 engine workers and the test's own one-worker pool.
  Evidence: Stress on 174d30d5 of 14 job, Jolt and 50,000-tree cases (ctest -j 4 --repeat until-fail, 60 s timeout): Debug 40 times, Release 150 times, no failure or timeout. leaks --atExit on the [jobs] cases: 0 leaks. The final code differs by vector reserves and small test edits (one for an MSVC padding warning found by CI run 51023758088).
  Evidence: ThreadSanitizer build of the engine core and its vcpkg ports, Jolt and enkiTS included, in a scratch directory: 413/413. It found that enkiTS 1.12 does not order a graph job after all the jobs it joins. Fixed in Pool::run; the new join test races on the old code and not on the new. One report remains, inside enkiTS (TD-0012). No wrong value in 6.8 million joins without the fix; no engine code runs such a graph.
  Evidence: docs/performance/macos-cpu-baseline.json, 203314ee against 174d30d5, seven alternating fresh Release processes on mains power. Jobs median 2.102 and 2.100 ms. 50,000 trees: start 15.753 and 15.879 ms, tick 0.0030 ms for both. Debug forest (3 runs) start 213.954 ms. The class changes nothing measurable, also beside 12 busy processes. Windows core, physics and simulation cases run in this PR's required msvc-debug and clang-asan jobs.
  PR: #6 https://github.com/etherhum/aurore-engine/pull/6

- [x] T006 — Port shader process execution and file watching.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R2, R6
  Scope: Isolate Win32 process and directory APIs. Add native argument-based launch, diagnostics, cancellation and Mac change notification using system APIs. Generate GPU layouts with native Slang.
  Read: engine/shader_system/src/shader_compiler.cpp, hot_reload_watcher.cpp, engine/gpu_layouts, tools/gpu_layout_gen, cmake/AuroreShaders.cmake.
  Acceptance: Compile and reflect real shaders in space-containing and UTF-8 paths. Failed compiles preserve the last valid result. Rename, rapid changes and shutdown leave no worker or child behind. Shared layout records agree across hosts.
  Validation: M shader compiler, cache, reflection, watcher and layout tests. W equivalent suite and live hot reload with G for changed shared paths.
  Evidence: 2026-12-22, 0db357cc, M2 Pro 16 GB, macOS 27.3.1, Xcode 27.3, Slang 2026.13.1. scripts/dev.sh test: Debug 489/489, Release 481/481. test_bootstrap_mac.sh 20/20. A real shader with its imports compiles to the same SPIR-V from a path with spaces, accents and a Chinese letter. Hot reload cases cover a broken save, rename, rapid saves and shutdown with a running compiler.
  Evidence: Same machine: 40 repeats of the hot reload and process cases, four at a time, no failure. ThreadSanitizer: 4 runs of 18 cases without a report. leaks on the hot reload cases: 0. Killing only the direct child, or not passing the stop to compile(), each makes a test fail.
  Evidence: CI run 51030714183 on ad6b26fc: msvc-debug and clang-asan 1441/1441 (10 new cases), macos-debug 489/489, clang-tidy, clang-format and quality-gate passed. The 10 generated GPU layout headers of msvc-debug, clang-asan, macos-debug and the local Mac are identical apart from line endings (artifacts evidence-*, gpu_layouts, kept 14 days).
  Evidence: CI run 51033891827 on 4bdac494 failed one clang-asan case: Windows refused a save by rename while the watcher read the shader. 0db357cc reads a shader only 50 ms after its save, and the case now renames eight times instead of two. The race was not reproduced on the Mac. Windows evidence for the fix is the quality-gate of the merged head.
  Evidence: Windows GPU, 2026-12-22, run and reported by the user on the PR branch before 0db357cc, which changes only the watcher: aurore_tests.exe "[gpu]", all tests passed, 309 assertions in 9 test cases. These tests compile shaders through the changed code. No separate statement on validation messages. No application uses HotReloadWatcher since M42, so there was no live editor scenario: its cases ran with the real slangc on Windows in CI.
  PR: #7 https://github.com/etherhum/aurore-engine/pull/7

- [x] T007 — Produce Metal libraries for every shader permutation.
  Weight: heavy
  Host: mac
  Depends on: T006
  Requirements: spec.md R6
  Scope: Add the Metal library blob format and native build rules. Extend manifest lookup and compiler tests without introducing a Metal device.
  Read: ADR-0043 Decision 4, research.md, engine/rhi/include/aurore/rhi/shader.hpp, engine/shader_system, tests/test_metal_probe.cpp and test_shader_library.cpp.
  Acceptance: Every registered permutation, stage and entry compiles to an Apple library. Missing, stale, wrong-format or malformed artifacts fail clearly. Windows SPIR-V and the zero-exception Metal source probe stay intact.
  Validation: M clean and incremental shader builds, native library and entry verification, dependency edits, malformed manifest tests. W shader tests and G if shared loader changes.
  Evidence: 2026-12-22, 3b8a9dc9, M2 Pro 16 GB, macOS 27.3.1, Xcode 27.3, Slang 2026.13.1, Metal 32023.928. scripts/dev.sh test: Debug 493/493, Release 485/485. test_bootstrap_mac.sh 21/21. Apple's compiler accepts all 61 permutations. metal-readobj finds in each of the 58 built libraries the function and stage its manifest names; a changed entry name in the manifest makes the test fail. The 58 SPIR-V files built on the Mac are byte-identical before and after.
  Evidence: Same machine, build rules run on a separate two-variant project: clean build, no work on a second build, an edited import rebuilds both formats, a broken import leaves no library, a repaired one restores them, a deleted library or another Metal version rebuilds it, and configuring without the Metal toolchain stops with the command to run. Tests refuse missing, truncated, wrong-format and malformed manifest entries.
  Evidence: The bindless table has 16,384 textures in Metal, approved by the user on 2026-12-22 (ADR-0043 amendment). Before it, Apple's compiler refused 25 permutations. A scratch compute shader read eight textures through a table of that size correctly on the M2 Pro with Metal API validation. Seven push-constant records have another layout in Metal: KI-0026, open, guarded by test_gpu_layouts.
  Evidence: CI run 51042290118 on 3b8a9dc9: msvc-debug and clang-asan 1442/1442 with the Metal source probe still without exception, macos-debug 493/493 with 58 libraries built, clang-tidy, clang-format and quality-gate passed. The hosted Mac downloaded the Metal toolchain in 19 s.
  Evidence: Windows GPU, 2026-12-22, run and reported by the user on the PR branch: aurore_tests.exe "[gpu]", all tests passed, 309 assertions in 9 test cases. No separate statement on validation messages. No live editor or golden run: the shared loader only adds a format check, and the Vulkan declaration of the table is unchanged.
  PR: #8 https://github.com/etherhum/aurore-engine/pull/8

- [x] T008 — Separate portable events and surface ownership from Win32.
  Weight: heavy
  Host: windows
  Depends on: T002
  Requirements: spec.md R4
  Scope: Keep public platform contracts SDK-free. Define borrowed native surfaces, input events and geometry. Migrate Windows consumers, retain a private ImGui event adapter and preserve existing actions.
  Read: platform.md, ADR-0027, engine/platform, engine/input, editor/editor_app.cpp, engine/rhi/vulkan and samples.
  Acceptance: Physical keys and text stay separate, capture is released on focus loss and teardown, and size changes reach rendering in pixels. No public raw-message hook or duplicate native window lifetime. Samples and editor still create valid surfaces.
  Validation: W input and editor tests, event order and Unicode, live platform sample and editor with mouse, keyboard, controller, resize, minimize and restore. G.
  Evidence: 2026-12-22, 116ea79, Windows 11 x64, MSVC msvc-debug, AMD RX 7900 XTX. dev.ps1 test: 1449/1449, including test_window_events (7 cases: pump order, keys apart from text, control and capacity limits, capture releases on focus loss, move, resize and close, minimize and Retina-scale geometry, UTF-16 surrogates, NativeWindow validity). Platform 51, input 97, editor 657 and rhi 189 pass. The new platform consumer is built with windows.h shadowed. It failed with its #error when a public platform header included windows.h, and the probe was then reverted. format: 606 files pass. tidy: 350 files pass.
  Evidence: Same revision, G: aurore_tests.exe "[gpu]": 9 cases, 309 assertions pass, no VUID. aurore golden compare, all 9 cases (clusters, courtyard, fog, foliage, grass, grass_low, noon, sunset, terrain): 0 changed pixels, validation=true, no diagnostics. Only the existing glTF extension warnings appear, in foliage and grass. Live editor on a temporary Sandbox copy with sky_scene (aurore-live-20261222-130234): wait-frames, capture and file.quit succeed after 395 frames. The log shows the Win32 surface and "exiting cleanly", with no error or warning. platform_demo and triangle_demo start, GameInput initializes and the swapchain is 1264x681 as before; no diagnostics.
  Evidence: 2026-12-22, 16fe0e5, the user's physical session on the same machine: dev.ps1 editor with sky_scene (aurore-live-20261222-131139). The user reports that all checks passed: mouse and keyboard, accented text in an ImGui field, resize, minimize and restore. Log: validation=true, a 1584x861 swapchain, mouse captured in the viewport and released by Escape, a Play session of 1309 frames, then "exiting cleanly"; no error, warning or VUID.
  Evidence: Not exercised live, accepted by the user on 2026-12-22 ("Deliver now"). Alt+Tab during capture: the log has no focus-loss release; the rule is covered by test_window_events. Controller: no connection logged; the gamepad poll is unchanged by this task.
  PR: #9 https://github.com/etherhum/aurore-engine/pull/9

- [x] T009 — Run the Mac window and input sample.
  Weight: heavy
  Host: mac
  Depends on: T004, T008
  Requirements: spec.md R4
  Scope: Implement the Mac-only SDL3 backend and private UI event hook. Build a platform sample independent of graphics backends.
  Read: platform.md, engine/platform/include/aurore/platform/window.hpp, application.hpp, samples/platform_demo and tests/test_input.cpp.
  Acceptance: Main-thread pump, hidden and visible windows, close, display scaling, text, key edges, capture, gamepad hotplug and focus transitions work on Mac. Preserve logical and pixel geometry without double scaling.
  Validation: M adapter tests and M2 Pro GUI session. Check Retina, scale changes, controller and focus loss. Missing physical checks remain pending. W sample smoke for shared changes.
  Evidence: 2026-12-22, e1dde584, M2 Pro 16 GB, macOS 27.3.1, Xcode 27.3, SDL 3.4.12. scripts/dev.sh test: Debug 515/515, Release 507/507. 14 adapter cases use SDL's event queue, its dummy video driver and a virtual gamepad: order in one pump, keys apart from text, one pixel scaling, focus loss, close, hook, gamepad hotplug with two pads, refused capture, second window and other thread refused. leaks on them and on the sample: 0.
  Evidence: Same machine, real AppKit window on the Retina screen, aurore_platform_tests "[gui]", Debug 3 of 3 and Release 1 of 1: 640 x 480 logical is 1280 x 960 pixels, the capture starts, and a resize, a move and a minimize each release it. mac_platform_demo --hidden --frames 5 is a CTest case. Events posted to the program's own AppKit queue: the W position typing "z", a tap in one pump, Ctrl+P, a click at 100, 80 read at 200, 160 pixels, and Cmd+Q.
  Evidence: 48b43541 fixes a build rule of T007 that the Release rebuild exposed. After an edit that kept the generated Metal source identical, the build passed with libraries missing: 54 became 38 with the old rule and stay 54 with the new one.
  Evidence: 2026-12-22, the user's physical session on the same machine, Debug mac_platform_demo at e1dde584, French layout, 3751 frames. Log: 960 x 600 logical is 1920 x 1200 pixels, focus gained at start, W A S D positions typing z q s d, é typed and repeated while held, a click starts the capture, motion reads -12, +155 and Escape releases it, focus loss releases a second capture and the focus returns, then a clean exit.
  Evidence: 2026-12-22, reported by the user after that session ("All six worked"): the six requested checks, which include a physical controller (connect, both sticks, bottom button, unplug and reconnect) and a display scale change. The only log available, the one above, shows neither of these two: they rest on the user's report and, for the controller logic, on the virtual gamepad cases.
  Evidence: CI run 51065808260 on 911683e4: msvc-debug, clang-asan and clang-format passed; macos-debug stopped before its tests, because test_inventory.ps1 took the sample for a Catch2 suite. The script now lists it as a CTest case only: 517 cases on the M2 Pro, 515 of them in CTest and passing. The hosted Mac evidence is the quality-gate of the merged head.
  PR: #10 https://github.com/etherhum/aurore-engine/pull/10

- [x] T010 — Preserve native modal dialogs on Mac.
  Weight: heavy
  Host: mac
  Depends on: T009
  Requirements: spec.md R4
  Scope: Implement private Objective-C++ AppKit open/save dialogs, preserving parent ownership and existing return semantics.
  Read: platform.md, engine/platform/include/aurore/platform/file_dialog.hpp, engine/platform/src/file_dialog_args.cpp.
  Acceptance: Correct initial directory, filters, default suffix, UTF-8 result and cancel behavior. No deadlock, unexpected overwrite or input capture left behind.
  Validation: M helper tests and real parented dialog smoke on temporary files including cancellation and overwrite refusal. W dialog regression if shared.
  Evidence: 2026-12-22, 7a1c3051, M2 Pro 16 GB, macOS 27.3.1, Xcode 27.3. scripts/dev.sh test: Debug 518/518, Release 510/510, 3 new cases: wildcard rules, default extension (compound, accented, already present), and a clean refusal without a native window. leaks on them: 0.
  Evidence: Same machine and revision, real AppKit dialogs, aurore_platform_tests "[gui]", Debug and Release: a sheet on the parent, title, initial folder with a space and accents, a missing folder ignored, two filters in the menu, a default name that cannot change the folder, cancel, a hidden parent, the replace question refused and accepted, one dialog right after another, and the working directory unchanged. A capture started before the dialog ends, and the window gets the keyboard back.
  Evidence: 2026-12-22, 72d09881, the user's session with mac_platform_demo, from its log: notes.txt and an accented name opened, cancel, level.scene.json accepted as existing. FAILED: "essai" and "level" were saved without their extension, because AppKit ignored the name completed by the panel's delegate. Fixed in 7a1c3051, which completes the name after the panel closes and asks its own replace question.
  Evidence: 2026-12-22, 7a1c3051, the user's second session with mac_platform_demo. Its log: "essai" returned as essai.scene.json (new), and level.scene.json accepted as existing. The user's report, not in a log: Cancel on the engine's replace question goes back to the panel, macOS asks before replacing a name typed in full, and notes.txt is greyed out until the filter is "All files".
  PR: #11 https://github.com/etherhum/aurore-engine/pull/11

- [x] T011 — Support portable UI draws in the RHI.
  Weight: heavy
  Host: windows
  Depends on: T002
  Requirements: spec.md R5
  Scope: Add generic opt-in alpha blending and dynamic scissors, plus a safe frame resource reuse mechanism. Update Vulkan, validation and shared test fakes. Keep opaque defaults.
  Read: imgui.md, ADR-0043, engine/rhi/include/aurore/rhi, engine/rhi/vulkan/src and tests/test_gpu_frame_recovery.cpp.
  Acceptance: GPU readback confirms alpha and clip boundaries, including empty and invalid rectangles. No stale state or overwriting in-flight ranges after skipped, failed or recovered frames.
  Validation: W RHI and graph tests, GPU readback, G and validation logs through teardown. Compare opaque pipeline output.
  Evidence: 2026-12-22, 6443a28, Windows 11, AMD RX 7900 XTX (driver 2.0.416), msvc-debug. Approval: ADR-0047 Decision 3 (2026-12-21) covers blending, scissors and the reuse contract; frames_in_flight() could not name a completed slot, so CommandList::frame_slot() was added. Opaque stays the default; blend_mode_error refuses depth-only, auxiliary and integer targets; set_scissor clips to the render area and every begin_* resets it. ./scripts/dev.ps1 test: 1451/1451, with new [rhi] cases for blend_mode_error and clip_scissor. Format passed; dev.ps1 tidy on 351 files passed with no finding in the changed files.
  Evidence: Same revision and GPU, aurore_tests "[gpu]": 10 cases, 398 assertions, all passed, validation=true, no validation error or warning. New tests/test_gpu_ui_draws.cpp reads back alpha over blue in linear space, clip edges of two independent draws, empty, outside, right-edge and invalid rectangles, the reset at the next rendering, opaque output with alpha, and slot reuse over 8 frames rendered without readback, two in flight, with an injected failed frame. Mutation check: frame_slot() fixed at 0 and the scissor dropped made it fail, including overwritten in-flight pixels in frames 1, 3-6.
  Evidence: Same revision, aurore golden compare (full suite, shared pipeline and rendering paths): clusters, courtyard, fog, foliage, grass, grass_low, noon, sunset, terrain all passed with 0 changed pixels and max error 0 (opaque output unchanged). Each editor.log has validation=true, no VUID or validation message through instance destruction; the only warnings are the known glTF extension notices of the vegetation assets. Run: build/golden-17979497370413290.
  PR: #12 https://github.com/etherhum/aurore-engine/pull/12

- [x] T012 — Translate ImGui draw data and manage UI images.
  Weight: heavy
  Host: windows
  Depends on: T011
  Requirements: spec.md R5, R6
  Scope: Implement the editor-owned renderer, Slang shaders, token registry, font updates and buffer lifetime in a separate ImGui-linked target. Measure the old editor before switching.
  Read: imgui.md, editor/asset_preview.cpp, editor/viewport_panel.cpp, tests/test_gpu_layouts.cpp and TD-0009.
  Acceptance: Handle multiple lists, more than 65k vertices, offsets, clipping, callbacks, atlas mutation, stale tokens, resource failure and teardown. No ImGui link from editor core or the engine.
  Validation: W synthetic draw and lifetime tests, actual RHI readback and G. Record old-path UI cost and memory for a repeatable scene.
  Evidence: 2026-12-22, 2fa668b, Windows 11, AMD RX 7900 XTX (driver 2.0.416), msvc-debug. Approval: ADR-0047 Decision 3 (2026-12-21) covers the editor-owned Slang renderer, checked 32-bit indices, frame-safe buffers and generation-checked tokens. editor/ui (aurore_editor_ui, the only ImGui link besides the editor; tests/layering.cmake rejects a deliberate ImGui probe) translates several lists, VtxOffset past 65535 vertices, display origin, 2x framebuffer, empty and invalid clips, callbacks and resets. It creates ImGui's textures, rebuilds them whole under the same token and destroys them, and grows per-frame_slot buffers before recording. ./scripts/dev.ps1 test: 1460/1460. Format passed; dev.ps1 tidy passed for 357 files.
  Evidence: Same revision and GPU. aurore_ui_tests, 6 CPU cases (179 assertions) on CountingDevice: translation; texture create, rebuild and destroy; a refused texture logged once and retried; slot buffers; growth, and a refused growth that draws nothing; stale tokens; callback state; teardown after real ImGui frames whose atlas grows at 48 px. Hidden aurore_ui_tests "[gpu]", 44 assertions, read back straight alpha, clip edges at 2x scale, a 70000-vertex list, a registered view, a skipped stale token, an atlas rebuild and 6 frames without readback, with validation=true and no validation error or warning. It failed with frame_slot pinned to 0 and with VtxOffset dropped. aurore_tests "[gpu]": 10 cases, 398 assertions passed.
  Evidence: Old-path baseline, docs/performance/editor-ui-baseline.md (throwaway patch on f32292c, kept in build/t012-evidence): a 1200-frame hidden scenario on Sandbox's default scene, 1584x861. ImGui_ImplVulkan_RenderDrawData takes 0.108 ms CPU and the UI pass 0.058 ms GPU, for 4110 vertices, 6615 indices, 8 lists and 22 commands, with a 512x128 atlas and 440,455,168 B of device memory in use. No golden run: the editor does not link the new renderer until T013, so nothing visible changes.
  PR: #13 https://github.com/etherhum/aurore-engine/pull/13

- [x] T013 — Switch the Windows editor to the common renderer.
  Weight: heavy
  Host: windows
  Depends on: T008, T012
  Requirements: spec.md R4, R5, R6
  Scope: Migrate editor panels, previews and frame recording. Remove unused native exports and the ImGui Vulkan binding after migrating remaining consumers. Keep Windows platform input.
  Read: imgui.md, editor/editor_app.cpp, viewport_panel.cpp, asset_preview.cpp, vcpkg.json and engine/rhi.
  Acceptance: Views and thumbnails use valid image tokens and render in order. No native graphics handles or Vulkan draw calls in the UI. No hidden descriptor lifetime dependency. Equal CPU and GPU coverage after cutover.
  Validation: W full and G. Record actual UI screenshots during docking, DPI, fonts, clipping, gizmos, picking, both views, preview churn, resize and Play/Stop. Compare timings and memory to T012 and investigate regressions.
  Evidence: 2026-12-22, f0830a6 to 78394f4, Windows 11, AMD RX 7900 XTX (driver 2.0.416), msvc-debug. Approval: ADR-0047 Decision 3 (2026-12-21) covers retiring the ImGui Vulkan backend and the native accessors. EditorApp prepares UiRenderer before render_frame and records it in the swapchain rendering. ViewportPanel and AssetPreview register UI tokens; a token ends before its image and the device defers the image, so the resize wait, the preview release queue (PreviewState::retire) and the descriptor pool are gone. vulkan_native_handles.hpp/.cpp, their accessors and imgui[vulkan-binding] are removed, and aurore_rhi_vulkan links Vulkan privately. grep: no Vk type, VK_ constant, Vulkan header or ImGui_ImplVulkan in editor/, only convention comments.
  Evidence: Same machine. ./scripts/dev.ps1 test: 1458/1458 (three retirement-queue cases removed, one submitted-frame counter case added). aurore_tests "[gpu]": 10 cases, 398 assertions; aurore_ui_tests: 6 CPU cases, 179 assertions, and "[gpu]" 44 assertions, all passed. Format passed (627 files); dev.ps1 tidy passed (356 files) with no new finding in the changed code. aurore golden compare, full suite on the final renderer: clusters, courtyard, fog, foliage, grass, grass_low, noon, sunset, terrain passed, 0 changed pixels, max error 0; each log validation=true, no VUID or validation message through teardown, only the known glTF extension notices (build/golden-17979700376451738).
  Evidence: Live editor, dev.ps1 editor on Sandbox copies (aurore-live-20261222-205725 and -210656), real mouse input, screenshots in build/t013-evidence/ui: default dock layout and fonts; viewport pick and ImGuizmo gizmo, drag to X 1.359; Renderer view with its timing overlay; asset list scrolled back and forth with thumbnails and preview pane (76 to 156 MiB loaded); Play with its input window and border, then Stop; maximize (swapchain 2560x1385) and restore; Assets undocked and floating, blended over the views; second monitor, clipped at the window edge; minimize and restore. Logs: validation=true, no warning or error, clean exit and device destruction.
  Evidence: DPI: the editor process is not DPI aware (engine/platform/src/win32_window.cpp:68) and both monitors run at 100%, so ImGui's FramebufferScale stays 1 and no DPI change reaches the renderer; the 2x framebuffer scale is covered by the aurore_ui_tests [gpu] readback.
  Evidence: Cost against T012's baseline, same 1200-frame hidden scenario (docs/performance/editor-ui-baseline.md, patch and logs in build/t013-evidence): UI pass GPU 0.0586-0.0590 ms against 0.058; device memory 437,964,800 B, 2,490,368 B less; same 4110 vertices and 22 draws. CPU 0.20-0.22 ms against 0.108 ms: translation was 0.18 ms through Debug-checked accessors, fixed in f4eefae (now 0.03 ms); the rest is 9 bind_group calls a frame at about 9 us (a fresh descriptor set each) plus checked draw recording. Recorded as TD-0013, since a bind-group cache changes the RHI descriptor contract (ADR-0043).
  PR: #14 https://github.com/etherhum/aurore-engine/pull/14

- [x] T014 — Exercise Mac automation through a private local endpoint.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R7
  Scope: Split portable CLI dispatch from Windows process plumbing. Implement the Unix transport and same-user client with an end-to-end fixture using real RPC and main-thread dispatch. Preserve Windows pipes.
  Read: ADR-0040 Decisions 1–2, editor/automation_pipe.cpp, automation_rpc.cpp, tools/aurore_cli and tests/test_automation_pipe.cpp.
  Acceptance: Mutual UID checks, private directory, simultaneous instances, bounded I/O, framing and cleanup work. Unsafe paths and peers are rejected. No network listener, raw shell expansion or false editor success.
  Validation: M real CLI and fixture over a Unix socket, peer rejection, malformed and partial frames, timeout, cancellation, stale endpoint and concurrent shutdown. W CLI, MCP, pipe, scenarios and capture checks.
  Evidence: 2026-12-22, bee853fe, M2 Pro 16 GB, macOS 27.3.1, Xcode 27.3. Approval: ADR-0047 Decision 5. CTest: Debug 539/539, Release 531/531, 21 new cases in aurore_automation_tests. 6 run the real aurore tool or MCP bridge against a fixture process (real endpoint, JSON-RPC, registry and frame loop). 15 cover the socket: partial, malformed and oversized lines, unsafe folders, wrong peer, stale, foreign and simultaneous endpoints, timeouts, abandoned requests and shutdown under load.
  Evidence: Same machine: 40 repeats of the socket cases, four at a time beside both full suites, no failure. ThreadSanitizer on them: no report. leaks on the fixture: 0. lsof: one Unix socket, no network one. Removing each protection in a copy (both user checks, process number, folder mode, link refusal, stale and live endpoint rules, teardown identity, stop signal, abandoned clients) makes a test fail or hang; for abandoned clients, two layers had to go.
  Evidence: Limit: a second account was not available, so the peer refusals change the expected user, not the real one. A scenario, golden or MCP capture on Mac reports that it needs the Windows editor.
  Evidence: CI run 51177884036 on 9959bfbe: msvc-debug and clang-asan 1462/1462, including the pipe cases and the real aurore.exe and MCP capture against the fixture; macos-debug 539/539; clang-tidy, clang-format and quality-gate passed. The first run, 51169413883, failed on a Windows-only test line that did not compile, and on the hosted Mac, where the Metal toolchain was reported missing just after its download. setup-macos now waits up to a minute for it.
  Evidence: Windows live check, 2026-12-22, on the user's PC, from the user's report ("Both passed"), without a log: aurore.exe golden compare --scene grass, which replays a scenario and captures through the new launch code, and the Editor CLI demo of docs/setup/toolchain.md over the live pipe.
  PR: #15 https://github.com/etherhum/aurore-engine/pull/15

- [x] T015 — Reconcile native CPU coverage and developer tooling.
  Weight: heavy
  Host: mac
  Depends on: T005, T007, T010, T013, T014
  Requirements: spec.md R2, R3, R5, R6, R7
  Scope: Complete POSIX developer commands and host-aware diagnostics, arm64 ASan and analysis presets. Build renderer planning, editor logic, fake RHI, UI translation, residency and CLI tests on Mac. Include the new UI shaders in the library check.
  Read: build.md, scripts/dev.ps1, scripts/verify_environment.ps1, scripts/verify_quality.ps1, tests/CMakeLists.txt and T002 inventory.
  Acceptance: Inventory every case on both hosts at the same revision. Fail on missing portable tests, accidental exclusions and empty discovery. Explain all platform-only cases and demonstrate their owning checks. Document complete fresh setup and memory bounds.
  Validation: M Debug, Release, ASan and full analysis on M2 Pro. W full CPU, compare inventories with intentional omission fixture, P on Mac including delivery recovery and path handling.
  Evidence: 2026-12-22, 9785ba01, M2 Pro 16 GB, macOS 27.3.1, AppleClang 21.0.0. scripts/dev.sh test: Debug 1469/1469 (539 before), Release 1461/1461, macos-asan 1469/1469 with an instrumented Jolt; the preset's flags stop a planted heap overflow. dev.sh tidy --all with clang-tidy 22.1.8: 325/325 units; dev.sh format: 646 files. Peak memory: Release build 3.8 GB, ASan build 4.1 GB, analysis 4.9 GB with 12 jobs (docs/setup/macos.md).
  Evidence: Inventories of CI run 51195167167 on 3b0d8fd4, compare_inventories.ps1: 1436 shared cases, 44 only on Windows and 42 only on macOS, each with a reason and an owning check in tests/platform_cases.json. The hosted Mac lists the same cases as the M2 Pro. The same Mac list without one shared case is refused, and 14 fixtures cover the other rejections (omission on either host, empty list, stale entry, unbuilt test file, two cases with one name).
  Evidence: The new cases found two differences between the hosts, both fixed: fused multiply-add on arm64 changed the generated vegetation scene (-ffp-contract=off, about 1% on terrain generation), and asset previews were queued in unordered_map order. Details in build.md.
  Evidence: Fresh clone on a case-sensitive APFS volume, path with a space and an accent: configure, build and 1469/1469. It showed that the guide lacked git lfs install. On the Mac, the state, scope, gate, delivery (recovery included), dispatch and quality fixtures pass, and test_bootstrap_mac.sh 26/26.
  Evidence: Windows and CI. Run 51195167167: msvc-debug and clang-asan 1462/1462, macos-debug 1469/1469, clang-tidy, clang-format and quality-gate passed. Full run 51190995374 on 9785ba01: all five Windows presets and the analysis passed; macos-debug failed one case, because its job did not fetch the Git LFS golden images. The job now does.
  PR: #16

- [x] T015a — Complete the hosted Mac checks.
  Weight: heavy
  Host: any
  Depends on: T004a, T015
  Requirements: spec.md R1, R2, R3
  Scope: Extend the T004a job to the T015 inventory. Add arm64 ASan, formatting and changed-file analysis to code PRs, and Debug, Release, ASan and full analysis to the daily and manual runs. Reuse the analysis cache and parts of ADR-0050.
  Read: ADR-0048 Amendment, ADR-0050, .github/workflows/ci.yml, scripts/verify_quality.ps1, scripts/test_verify_quality.ps1 and docs/setup/macos.md.
  Acceptance: CI runs every portable case that the T015 inventory lists for Mac. A memory error, an analysis finding, a format error and a missing case each fail. LLVM tools follow the Windows version policy. Memory and storage stay within the standard machine, or the task stops for a decision.
  Validation: C with one negative case per check, a cold and a cached run and one full dispatch. Compare the case names with the local M2 Pro inventory at the same revision.
  Evidence: 2026-12-23: the human waived the separate cached run ("Skip the rerun"), because the next pull requests show the cached times. No cached time of the new Mac jobs is claimed here.
  Evidence: Full run 51201741277 on b9a42dae, new jobs with empty caches, all 20 jobs passed: macos-debug and macos-asan 1469/1469, macos-release 1461/1461, clang-tidy 325/325 units, clang-format 646 files, test-inventory 1436 shared cases, 44 only on Windows, 42 only on macOS. Its 1478 Mac cases have the names, labels and targets of the M2 Pro (test_inventory.ps1 -Compare). Peak build memory 2.2 GB of 7 GB, 41 GB of free disk.
  Evidence: Negative run 51204114731 on a throwaway branch, one planted fault per check: macos-asan stopped on the heap overflow while macos-debug and macos-release passed; macos-quality failed on the moved string (clang-tidy) and on the spacing (clang-format); test-inventory refused the two cases without a reason; quality-gate rejected the run.
  Evidence: After the full run, formatting and analysis moved to the one macos-quality job (three Macs per pull request instead of five). The negative run used it: 27 minutes with empty caches. Its passing run is the delivery run of this pull request. Fixtures: quality gate 42, verify-quality 16 (one LLVM version on both hosts), CI scope 59, bootstrap 26.
  PR: #17

- [x] T015c — Shorten the CI of pull requests.
  Weight: heavy
  Host: any
  Depends on: T015a
  Requirements: spec.md R1
  Scope: Let the next task start while a delivery waits for CI. Make clang-tidy reuse the results of unchanged units after a run that compiled them. Keep every check.
  Read: ADR-0039 amendment of 2026-12-23, ADR-0050 point 5, scripts/deliver.ps1, scripts/verify_quality.ps1 and .github/workflows/ci.yml.
  Acceptance: Delivery keeps the branch and the changes of a task started meanwhile, and refuses a branch that contains another open PR or lacks main. A second run on unchanged code analyzes no unit again, on both hosts. A changed source, header, command, configuration or tool still analyzes the unit.
  Validation: P fixtures for delivery and the result cache, a proven cause for the lost results, and C with two runs of the same code. Record the time before and after.
  Evidence: 2026-12-23: the human approved this task before T015b ("Yes, speed up CI"). Before: the last 24 code pull request runs took 6 to 20 minutes, median 12; clang-tidy was the longest job in 18. Run 51199137906 analyzed 298 of 362 units again although no input had changed since run 51195167167.
  Evidence: 2026-12-23, cause (KI-0028): in direct mode sccache 0.20.1 drops the include lines of a cached Windows compile. Two clean builds on one hosted machine, the second from the cache: 468 of 734 header lists were empty (run 51211579219). With `SCCACHE_DIRECT=false`, the 734 lists are identical and the cached build takes 64 s instead of 414 s (run 51214323126).
  Evidence: 2026-12-23, two analysis runs of the same code (51214581602, then 51220754023): the second analyzed none of the 362 Windows and 325 Mac units again. The Windows parts went from 17-24 min to 3 min. The Mac job went from 36 to 14 min; it still compiled everything, because the throwaway branch had no saved Mac build.
  Evidence: 2026-12-23, this Mac, PowerShell fixtures: delivery 14, analysis cache 19, gate 42, update-state 10, project-state 69, all passed. The new delivery and cache cases fail against the scripts of 3053ad60. The time of a whole pull request is measured on the next ones, once `main` holds the new caches.
  PR: [#18](https://github.com/etherhum/aurore-engine/pull/18)

- [x] T015b — Verify CI applicability and required results.
  Weight: heavy
  Host: any
  Depends on: T015
  Requirements: spec.md R1
  Scope: Implement conservative applicability rules and a testable evaluator for the required job sets. Exercise in fixtures before enabling the new CI graph.
  Read: ADR-0048 Applicability and delivery, scripts/ci_change_scope.ps1, scripts/test_ci_change_scope.ps1, scripts/test_deliver.ps1.
  Acceptance: Docs, platform-private, mixed and unknown paths are correctly distinguished, including routine accompanying ledger edits. Invalid input, missing required jobs and changed heads cannot pass.
  Validation: P fixtures on Windows and Mac, including deletion, rename across hosts, symlink, executable bit, malformed diff, policy edits, cancelled and skipped checks. Preserve the active gate until T016.
  Evidence: 2026-12-23, e1bed0bc, `ci_change_scope.ps1` names the platforms of a change and `ci_quality_gate.ps1 -ByPlatform` requires the jobs of those platforms. `ci.yml` uses neither: the active gate still requires every job, and a fixture proves that it rejects a run of one platform only.
  Evidence: 2026-12-23, fixtures on this Mac and on a hosted Windows machine (run 51285875231): classification 126, gate 175, delivery 15, all passed. They cover deletion, rename across hosts, symlink, executable bit, malformed deltas, policy edits, ledger edits, missing, skipped, cancelled and failed jobs, another tested commit and a commit pushed after the gate. Ten rules broken on purpose are all caught.
  Evidence: 2026-12-23, the 55 Windows and 26 Mac files of the list compared with the files that the hosted Windows build (run 51214323126) and the three local Mac builds read: none is read by the other host, and each is compiled by its own.
  PR: [#19](https://github.com/etherhum/aurore-engine/pull/19)

- [x] T016 — Activate cross-host CI and the protected aggregate gate.
  Weight: heavy
  Host: any
  Depends on: T015a, T015b, T015c
  Requirements: spec.md R1, R2, R3
  Scope: Use the T015b classification to start only the lanes that a change needs, and make the protected aggregate and delivery check them. Keep one protected gate.
  Read: ADR-0048, ADR-0050, .github/workflows/ci.yml, scripts/ci_change_scope.ps1 and deliver.ps1.
  Acceptance: Hosted machines only, no secrets. Scope and gate run independently of Windows. Required missing, skipped, cancelled and failed jobs block. Unknown paths, renames, mixed changes and policy edits require both. Full dispatch includes all host matrices.
  Validation: P and C including negative routing fixtures, one full dispatch, cold and cached timing and least-privilege review. Verify check name and exact-head matching before retiring the run-everything rule.
  Evidence: 2026-12-23, 5f2df17c, `ci.yml` starts the jobs of the platforms that the classifier names and `quality-gate` requires exactly those. Changes simulated by pushes to temporary branches: documentation ran no build (run 51289478099), a Windows file with a document ran no Mac job (5.2 min, run 51289355549), a Mac file with a document ran no Windows job (12.5 min with the wait for Macs, longest job 7.5 min, run 51289317718). Without a valid base commit the classifier failed and the gate rejected the run (51289059456).
  Evidence: 2026-12-23, full manual run 51289178790 on 5f2df17c: every job of both platforms passed, `macos-quality` on its second attempt. The first one lost its connection during a download; `bootstrap_mac.sh` now retries that case, reproduced with a local server that cuts the connection. Full run of `main` without Mac caches: 37 min (51229249094); with caches: 25 min (51288093063).
  Evidence: 2026-12-23, `test_ci_quality_gate.ps1`: 160 passed. It tries every result of every job for every platform, and checks that `ci.yml` starts the same jobs, that scope and gate need no Windows or Mac machine, and that the workflow keeps hosted machines, a read-only token, no secret and pinned actions. It catches each wrong route or permission put in on purpose. The check name and the exact-head merge are unchanged (`test_deliver.ps1`).
  PR: [#20](https://github.com/etherhum/aurore-engine/pull/20)

- [x] T017 — Prove a Mac-only code delivery without Windows jobs.
  Weight: heavy
  Host: mac
  Depends on: T016
  Requirements: spec.md R1, R4
  Scope: Add a Mac-private platform sample diagnostic for window coordinates, pixel dimensions and live display scale. Use this isolated change to exercise the complete delivery path. Prepare its Mac-only source target in T009 so this PR needs no shared build changes.
  Read: ADR-0048, Mac platform sample from T009, scope fixtures and delivery scripts.
  Acceptance: Useful diagnostics run on the Mac. The actual Mac-only code PR plus ledger changes schedules no Windows jobs and reaches the protected gate. The matching mixed-path fixture still requires Windows.
  Validation: M sample smoke on the Mac, P and C. Record PR head, applicable jobs and evidence of delivery from the Mac with the PC off.
  Evidence: 2026-12-23, 6ad31e45, M2 Pro, Debug. `sdl::display_info` (private to the Mac backend) gives the display's name and bounds, the window's position, the pixel density and the content scale. mac_platform_demo on the Retina display: 960 x 600 logical, 1920 x 1200 pixels, 2 pixels per unit, content scale 2; a simulated drag logs one line where the window stops. A second display and a live scale change were not exercised.
  Evidence: Same machine: `ctest -L platform` 67 of 67, `aurore_platform_tests "[gui]"` 103 assertions in 2 cases on a real window, formatting and changed-file analysis passed.
  Evidence: `ci_change_scope.ps1` on 6ad31e45 against `main`: 8 paths, platforms `mac`, so `quality-gate` rejects the PR if a Windows job runs. The mixed-path fixtures still require both platforms (126 passed). The jobs and the head of the delivery are those of the PR's CI run on GitHub. The delivery starts from the Mac and needs no PC: the repository has no self-hosted runner. Whether the PC was switched off was not checked.
  PR: [#21](https://github.com/etherhum/aurore-engine/pull/21)

- [x] T018 — Converge M46 and give the two-host demo.
  Weight: heavy
  Host: any
  Depends on: T017
  Requirements: spec.md R1–R7
  Scope: Review code against the full approved bundle. Close coverage gaps, document remaining risks, compare baselines, update architecture, features, issues and debt. Run the human demo in plan.md.
  Read: All task evidence, ADR-0047 and ADR-0048, plan.md Human demo, docs/setup and docs/architecture/code-map.md.
  Acceptance: Mac CPU reports, platform sample, CLI fixture and Metal libraries demonstrated. Windows editor UI and Vulkan evidence clean. T017 merged without the PC. Docs routing requires no Windows job. No claim of Mac GPU parity.
  Validation: M, W full, G, P and C. Demonstrate docs routing independently of full dispatch. Require both full matrices on the exact final commit before delivery. Record the human demo and pending M47 boundaries.
  Evidence: Mac, 2026-12-23, 382992ea, M2 Pro, fresh LFS clone in a folder with a space and an accent: Debug and macos-asan 1470/1470, Release 1462/1462, formatting 647 files. Inventory: 1479 Debug cases, arm64, no Vulkan library linked. `dev.sh tidy --all` failed there: macOS spelled the accent another way than CMake. Fixed in f99399d9, 325 of 325 units pass, and a new fixture fails on the old script.
  Evidence: Mac demo on the same clone: physics 110 cases, scene round trip 7, Metal libraries 3 over 60 files, `aurore run` against the fixture (answer, unknown command refused, no endpoint, clean quit, no network socket), the sample on the Retina display. The user's session with the window, a controller and dialogs is in T009 and T010 and was not repeated. State selector 10, change classification 126 (mixed changes need both hosts), quality gate 160 fixtures passed.
  Evidence: The real-window tests ("[gui]") failed one check in one run and passed the 25 other runs of the day on this clone, 12 of them on a saturated machine. The output of the failed run was not kept, so its cause is unknown. CI does not run them.
  Evidence: Mac Release benchmarks against macos-cpu-baseline.json, 3 runs on battery: jobs median 1.83 ms (2.10), 50,000 trees start 11.5 ms (15.9), tick 0.0024 ms (0.0030). No regression; the baseline stays.
  Evidence: Documentation routing on a real pull request: bc8a6597, the first commit of this one, ran only state, scope and gate in 2 minutes (run 51306362293), and GitHub reported it ready to merge. Mac-only code: PR 21, run 51299775547, no Windows job.
  Evidence: Review of R1 to R7: no Vulkan type or ImGui backend in the editor, no ImGui in the engine, SDKs only in the adapters and host files, no TCP code, no skipped test, and a reason and an owning check for every one-host case. Four outdated descriptions corrected. Open and accepted for M47 and later: KI-0026, KI-0027, TD-0012, TD-0013. The constitution still words the CI cutover as future; changing it needs the human.
  Evidence: Windows 11, 2026-12-23, 947a1ec4, RX 7900 XTX (driver 2.0.416), msvc-debug, validation on: `dev.ps1 test` 1462 of 1462; `aurore_tests "[gpu]"` 398 assertions in 10 cases, `aurore_ui_tests "[gpu]"` 44 in 1; formatting 647 files. `aurore golden compare` on each of the nine scenes: 0 changed pixels, maximum error 0. Each log: validation=true, no Vulkan message through teardown, only the known glTF extension notices. Logs in build/t018-evidence.
  Evidence: TD-0005 follow-up: in clang-asan, 3 of the 10 `[gpu]` cases aborted while a handler recovered or rethrew (native stacks captured; a larger stack changed nothing). Fixed in 947a1ec4 by doing it after the handler, as elsewhere for this defect. The 10 cases pass in clang-asan. The behavior of a failed frame or job is unchanged.
  Evidence: UI cost with the T013 patch, two runs of the 1200-frame scenario: CPU 0.186-0.192 ms, GPU 0.058 ms, same draws and memory. No regression ([baseline](../../../docs/performance/editor-ui-baseline.md)); TD-0013 stays open.
  Evidence: The analysis fixtures failed 17 of 19 on this PC: the stub misread its arguments in a folder without spaces, and CI does not run them on Windows. The stub is fixed, 19 of 19 pass. The architecture page still named the native handle bridge that T013 removed: corrected.
  Evidence: Editor by CLI on vegetation_scene.json: capture, Play, pause, step, Stop, clean quit; the captures before Play and after Stop are identical, the log has no Vulkan message or error.
  Evidence: Human demo, 2026-12-23, plan.md step 4 on 0ebd87be: asked about the two views, text, gizmo, previews and Play then Stop, the human answered "All five look right". The log of that session has no error or Vulkan message and a clean exit, but no Play entry and no window resize, so those two rest on the next line.
  Evidence: Real editor window, same build: resized to 1100x700 and 1900x1000, Play, resized, maximized and restored during Play, Stop, quit. Six swapchains, no Vulkan message or error, clean teardown; the captured UI is complete each time (build/t018-evidence/ui-1 to ui-4, live-resize.log). Gizmo, picking and preview scrolling by mouse were last logged in T013.
  Evidence: `dev.ps1 tidy` passed on all 362 units. Convergence: R1 to R7 have evidence on their hosts, with no open gap between code, spec, plan and tasks. Mac GPU, rendering and editor remain M47 to M49, with no parity claimed. The full matrix of both hosts is dispatched on the final head and must pass before the merge; its result is the branch's workflow_dispatch run on GitHub.
  PR: [#22](https://github.com/etherhum/aurore-engine/pull/22)
