# Tasks: 0048 - Native Metal backend

Milestone: M47
Feature-ID: F4801
Status: IN_PROGRESS

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0051](../../../docs/decisions/ADR-0051-metal-backend.md) apply throughout.
- W, G, M, MG and P refer to [validation](plan.md#validation). Always run the state checks and the applicable CI.
- "On" a conformance case means that it passes on Metal under MG. A case that cannot pass yet is listed in the task's evidence, never skipped silently.
- Keep each evidence line under 800 characters. A build does not prove a GPU case.

## Atomic tasks

- [x] T001 — Give push constants one layout in SPIR-V and Metal.
  Weight: heavy
  Host: windows
  Depends on: none
  Requirements: spec.md R1; D6
  Scope: A packed three-float type in `shaders/layouts`, explicit pads, the accessor at each use in the seven records of KI-0026, and the layout generator. No change of a C++ offset.
  Read: research.md "Measured on the shaders", docs/known-issues.md KI-0026, shaders/layouts/frame.slang, atmosphere.slang, fog.slang, shadows.slang, tools/gpu_layout_gen/layout_gen.cpp, tests/test_gpu_layouts.cpp.
  Acceptance: The generated C++ records keep every offset and size. The list of different records in test_gpu_layouts.cpp is empty and the test compares Metal reflections on Windows too, from slangc alone. KI-0026 is resolved.
  Validation: W with -Label gpu_layouts, shader_system and scene_renderer; G complete. A changed pixel stops the task. Mac CI runs the layout test on the built libraries.
  Evidence: 2026-12-23 at `e7a1f3e`, Windows 11, msvc-debug, RX 7900 XTX. `PackedFloat3` (`shaders/layouts/packed.slang`) in the seven records; the generated offsets and sizes are those of before. `test_gpu_layouts.cpp` compares offsets and sizes with slangc's Metal reflections, has no exception list, and fails when `PostPushConstants` takes a raw `float3`. It moved to `aurore_shader_tests`: the layering check keeps the compiler out of `aurore_cpu_tests`. CTest 1463/1463, `[gpu]` 10/10. `golden compare`: nine cases, 0 changed pixels before and after, `validation=true`, no Vulkan diagnostic. KI-0026 resolved. The built Metal libraries are compared by the Mac CI of the PR.
  PR: https://github.com/etherhum/aurore-engine/pull/24

- [x] T002 — Carry the push-constant slot, the thread-group size and per-stage slots in reflection.
  Weight: light
  Host: any
  Depends on: none
  Requirements: spec.md R1; D6
  Scope: `rhi::ShaderBindings`, `reflection_json.cpp` and the merge of two stages, which must accept different Metal slots for one block and keep refusing a real conflict. Vulkan behavior is unchanged.
  Read: research.md "Measured on the shaders", engine/rhi/include/aurore/rhi/bind_group.hpp, engine/shader_system/src/reflection_json.cpp, their tests.
  Acceptance: For every built shader, the slots and the thread-group size equal those of slangc's reflection in both formats. A Metal pair with `pc` and a block at the same index in different stages merges. A stage with three blocks, the table and push constants is accepted on Metal and still limited by the sets on Vulkan.
  Validation: W with -Label rhi and shader_system, the hidden [gpu] cases, M through CI.
  Evidence: 2026-12-23 at `7ebf655`, Windows 11, msvc-debug, RX 7900 XTX. `ShaderBindings` gains `push_constant_slot` and `thread_group_size`; `stage_slots_error` is Metal's rule for two stages and `add_stage_bindings` is unchanged. `test_metal_probe.cpp` compiles every permutation to SPIR-V and Metal source with slangc and compares the slots and group sizes with the entry point's own list; nine graphics shader pairs pass each device's rule. `test_bind_group.cpp` covers `pc` and a block at one index, and three blocks, the table and `pc` in one stage. CTest 1466/1466, `[gpu]` 10/10, no Vulkan diagnostic. The built Metal libraries are checked by the Mac CI of the PR.
  PR: https://github.com/etherhum/aurore-engine/pull/25

- [x] T003 — Make the GPU cases one conformance suite over the public RHI.
  Weight: heavy
  Host: windows
  Depends on: T002
  Requirements: spec.md R2; D5
  Scope: One executable, `aurore_gpu_tests`, for bind groups, uploads, textures, frame recovery, render graph and UI draws. Results are read with the public readbacks, through a shader that compares buffers. Shaders compile for the device's format. Validation messages have one neutral log category. Cases on private Vulkan classes stay in `aurore_tests`.
  Read: tests/gpu_bench.hpp, tests/test_gpu_*.cpp, tests/test_upload_service.cpp, tests/CMakeLists.txt, tests/platform_cases.json, scripts/ci_change_scope.ps1.
  Acceptance: No suite source includes a backend header or names a shader format. Every property checked before is still checked, with a table old case to new case in the evidence. New cases cover orientation, front face, depth compare, indirect draws, fill, 3D and cube images, and the bindless table. A planted error in each group fails.
  Validation: W, the suite on the RX 7900 XTX with validation, clang-asan for its lifetimes, P with the inventory of both hosts.
  Evidence: 2026-12-23 at `a469753`, Windows 11, RX 7900 XTX (driver 2.0.416), validation on. `aurore_gpu_tests "[gpu]"` 18 cases, 680 assertions; `aurore_tests` 2 cases; `aurore_ui_tests` 1 case: all pass with no validation message, in msvc-debug and clang-asan (the ASan run came before three self-checks of the comparison were added). CTest 1467/1467. The suite includes no backend header (the build shadows the native ones) and names no shader format.
  Evidence: The table of old and new cases, with the planted faults, is in plan.md "Conformance cases (T003)". 19 temporary faults in the Vulkan backend each failed a case. A flipped viewport first passed the orientation case, whose picture was symmetric; the case was fixed and then failed. clang-tidy has no error on the changed sources. Scope fixtures 130, inventory comparison fixtures 14; the CI of the PR compares the inventories of both hosts. No golden run: the engine change is a log category.
  PR: https://github.com/etherhum/aurore-engine/pull/26

- [x] T004 — Measure Metal's conventions on the M2 Pro.
  Weight: heavy
  Host: mac
  Depends on: none
  Requirements: spec.md R5, R6; D2, D3
  Scope: The metal-cpp overlay port (macOS only, pinned commit of research.md, third-party notice), then a small program in tools/mac_probe that uses it, without the engine: negative viewport height and front face, argument buffers written by hand for a real built library, the vertex slots, placement heaps, timestamps at both granularities and an empty encoder. Also report the device of the hosted Mac in one CI run.
  Read: research.md "Not known yet" and "Other facts", tools/mac_probe, docs/setup/macos.md, ADR-0051.
  Acceptance: research.md records each result with the OS and SDK. The clip-space method is chosen with evidence for both windings. A result that contradicts ADR-0051 stops the task for the human.
  Validation: MG for the probe, run twice with the same result. `bootstrap_mac.sh probe --clean`. The Windows dependency plan does not change. P.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1 (26C91), SDK 27.3. `aurore_metal_probe` with API and shader validation, twice: the same results, no message (308 repeated runs also agree). Results and choices are in research.md "Measured on the M2 Pro". Clip space uses a viewport of negative height; the front face keeps its name for both windings and three cull modes. Blocks of 8-byte handles are exact on three built libraries, with the bindless table and vertex slots 28 to 30. Placement heaps alias. An encoder without work leaves timestamps at 0. Nothing contradicts ADR-0051.
  Evidence: Five faults planted in copies of the probe were each caught by validation or by the values. Shader validation reaches stderr only with `MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1`, which MG now sets. `bootstrap_mac.sh probe --clean` passed in 73 s, `test_bootstrap_mac.sh` 26 of 26, scope fixtures 130. The vcpkg plan for x64-windows, resolved on the Mac, has the same 19 packages before and after. The hosted Mac (run 51391103676) offers an Apple Paravirtual device, family Apple5, without Metal 4.
  PR: https://github.com/etherhum/aurore-engine/pull/27

- [x] T005 — Create the Metal device, its frames and its window surface.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R3, R7; D2, D3, D4
  Scope: Target `aurore_rhi_metal`, `Device::create`, capabilities, memory budget, frame slots, timeline, `CAMetalLayer` on the borrowed window, clear and present, resize, validation log, device loss. The path rules of `engine/rhi/metal/src` in ci_change_scope.ps1. Operations of later tasks throw a clear error.
  Read: ADR-0051, engine/rhi/include/aurore/rhi/device.hpp, engine/rhi/vulkan/src/vulkan_frame_context.cpp and vulkan_device.cpp (render_frame), engine/platform/mac/src/sdl_window.cpp, docs/decisions/ADR-0048-host-aware-delivery.md.
  Acceptance: A window clears to a color, survives resize, minimize and scale change, and closes cleanly. A device without a window works. A throwing recording drops its frame and the next ones complete. A neutral consumer sees no Metal type, and the metal-cpp headers join the ones it shadows. A Metal-only path fixture starts no Windows job.
  Validation: M, MG with the frame-recovery case, macos-asan, a real window session with its log, P.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1, SDK 27.3. `dev.sh test`: 1478 of 1478 in macos-debug and in macos-asan. With API and shader validation, in both builds: `aurore_gpu_tests [gpu]` 40 assertions (frame recovery), `aurore_tests [gpu]` 29 (no window, lost device, shader report), `aurore_tests [gui]` 34. The log says `validation=true`; the only message is the one a case causes on purpose. The window session resizes, drags, minimizes, restores and halves the scale of a real window, compares the displayed colors within 3 of 255 after each, and closes with no layer left.
  Evidence: Eight faults planted in the backend: seven caught; removing the layer's color space changes nothing visible on this display. Each of the four Metal headers fails the neutral consumer. Scope fixtures 142, with Metal-only paths that select the Mac alone. The whole-tree tidy found five files with blocking errors, fixed and analyzed again alone: metal-cpp's null `release()` is patched in our port (plan.md). With a window, validation needs `MTL_DEBUG_LAYER=1` in the environment, since AppKit makes the first Metal device (macos.md). Plain buffers, images, uploads and the RGBA8 readback came forward from T006 for the frame-recovery case.
  PR: https://github.com/etherhum/aurore-engine/pull/28

- [x] T006 — Implement Metal resources, uploads and readback.
  Weight: heavy
  Host: mac
  Depends on: T003, T005
  Requirements: spec.md R4
  Scope: Buffers, images, sampled images, placement heaps, textures in one or several parts, mips, the upload path for unified memory, both readbacks, the residency set and deferred destruction.
  Read: device.hpp resource contracts, engine/rhi/include/aurore/rhi/bindless_members.hpp, engine/rhi/vulkan/src/vulkan_upload_service.cpp and vulkan_resources.cpp in ranges, ADR-0043 Decision 6.
  Acceptance: The upload, texture and sampled-image cases are on, except where they need a pipeline: those are listed for T007 or T008. A resource destroyed with a pending upload outlives it. Refusals match the messages of the contract.
  Validation: M, MG, macos-asan. Memory returns to its start after 1,000 create and destroy cycles.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1, SDK 27.3. `dev.sh test`: 1478 of 1478 in macos-debug and in macos-asan. With API and shader validation, in both builds: `aurore_tests [gpu]` 16,539 assertions, `aurore_gpu_tests [gpu]` 84, `aurore_tests [gui]` 34; the only message is the one a case causes on purpose. `resources destroyed with a pending upload outlive it` is on, moved to `test_gpu_lifetime.cpp`; Windows only compiles the move, in CI. The other upload, texture and sampled-image cases need a compute pipeline and are listed for T008 (plan.md, platform_cases.json). `test_metal_resources.cpp` reads the same content back with native copies.
  Evidence: After 1,000 create and destroy cycles, resident objects, texture slots and allocated memory are back at their start; shader validation may take one more 2 MiB pool step, seen in 2 of 6 repeated runs. Fifteen faults planted in the backend: fourteen caught; leaving out the barrier between two uploads changes nothing visible on this GPU. Metal's shader validation reads a freed heap when a command buffer is reused, reproduced without the engine, so the backend renews command buffers in that mode only (plan.md). Tidy clean on the changed units; scope fixtures 143.
  PR: https://github.com/etherhum/aurore-engine/pull/29

- [x] T007 — Draw the first triangle with Metal pipelines.
  Weight: heavy
  Host: mac
  Depends on: T006
  Requirements: spec.md R5
  Scope: Graphics pipelines from built libraries, vertex input, push constants, clip space and front face, depth, blending, scissor, offscreen and depth-only rendering, the unsigned attachment, indirect draws. `triangle_demo` builds on both hosts.
  Read: T004's results in research.md, pipeline.hpp, command_list.hpp, engine/rhi/vulkan/src/vulkan_pipeline.cpp, samples/triangle_demo.
  Acceptance: triangle_demo shows red at the top, as on Windows. The orientation, front face, depth, blend, scissor and indirect cases are on. Both hosts build the sample from one source.
  Validation: M, MG, the sample in a real window with its log. W builds and runs the sample.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1, SDK 27.3. `ctest`: 1478 of 1478 in macos-debug and in macos-asan. With API and shader validation, in both builds: `aurore_gpu_tests [gpu]` 284 assertions in 12 cases, `aurore_tests [gpu]` 16,580 in 14; `aurore_tests [gui]` 34 in macos-debug. The only validation message is the one a case causes on purpose. `triangle_demo` in a real window of 2560x1440 pixels: red at the top in a capture of the window, no message, exit code 0. Tidy clean on the changed units; scope fixtures 144.
  Evidence: `test_gpu_drawing.cpp` and `test_gpu_ui_draws.cpp` are on, with five new cases (plan.md). The indirect case now uploads its arguments; the record a shader writes moved to `test_gpu_render_graph.cpp` (T009) and the refusals of a compute job to `test_gpu_uploads.cpp` (T008), because both need compute. Of 22 faults planted in the backend, 21 were caught; keeping the addresses of the last recording in the argument tables changes nothing visible.
  Evidence: Not run on Windows: the sample and the new or moved GPU cases, which CI only compiles there. T011 runs them; the inline shaders of `test_gpu_drawing.cpp` compile to SPIR-V with the `Shader` capability alone. Correction to T006: its runs had a second validation message, from a test that simulated the end of a submission while an upload was pending. The test is fixed, and the resource cases now read the log after the device closes.
  PR: https://github.com/etherhum/aurore-engine/pull/31

- [x] T008 — Bind parameter blocks and the bindless table, and run compute jobs.
  Weight: heavy
  Host: mac
  Depends on: T007
  Requirements: spec.md R4, R5
  Scope: Argument buffers from reflection, both static samplers, the table and its repeat sampler, compute pipelines with their thread-group size, `run_compute_job`, `fill_buffer` for any 32-bit value, hot reload of a Metal library.
  Read: bind_group.hpp, shaders/bindless.slang, engine/rhi/vulkan/src/vulkan_bind_groups.cpp and vulkan_bindless_table.cpp, ADR-0043 amendment of 2026-12-22.
  Acceptance: Every bind-group, bindless, compute, 3D and cube case is on. Every built library of the renderer creates its pipeline. A destroyed texture leaves the table and the residency set only when the GPU has finished.
  Validation: M, MG, macos-asan, -Label shader_system.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1, SDK 27.3. `ctest`: 1478 of 1478 in macos-debug and in macos-asan, which include the shader_system tests. With API and shader validation, in both builds: `aurore_gpu_tests [gpu]` 647 assertions in 27 cases, `aurore_tests [gpu]` 16,637 in 16; `aurore_tests [gui]` 34 in macos-debug. The only validation message is the one a case causes on purpose. Tidy clean on the changed units; scope fixtures 144.
  Evidence: `test_gpu_bind_group.cpp`, `test_gpu_textures.cpp` and `test_gpu_uploads.cpp` are on: blocks, table, compute, 3D and cube. `test_gpu_shaders.cpp` creates a pipeline from each of the renderer's 54 built libraries, six of which no frame uses, and runs a shader that the hot-reload watcher recompiled with another group size. A destroyed texture keeps its table entry, views and residency until the GPU's value is reached. Of 24 faults planted in the backend, 23 were caught at once; the last, a table sampler that clamps, is caught since the table case has a distinct unseen column.
  Evidence: The barriers inside a compute encoder wait for all earlier work until T009. The editor's UI library is left to T010. Not run on Windows: the new shared cases, which CI only compiles there; the inline shaders of the block and upload cases compile to SPIR-V with the `Shader` capability alone. T011 runs them.
  PR: https://github.com/etherhum/aurore-engine/pull/33

- [x] T009 — Run the render graph on Metal with barriers, aliasing and pass timings.
  Weight: heavy
  Host: mac
  Depends on: T008
  Requirements: spec.md R6; D4
  Scope: Image, buffer, aliasing and global barriers, load and store actions, labels and timestamps.
  Read: sync.hpp, engine/render_graph/src/render_graph.cpp (execute), engine/rhi/vulkan/src/vulkan_barriers.cpp and vulkan_timings.cpp, ADR-0044 Decision 1.
  Acceptance: The render graph case is on in pooled, aliased and clobbered modes. Removing one barrier in a scratch build makes a case fail or validation report it; if neither happens, the evidence says so. Timings are positive or absent.
  Validation: M, MG, 20 runs of the graph case without a difference, a GPU capture of one frame reviewed.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1, SDK 27.3. `ctest`: 1480 of 1480 in macos-debug and in macos-asan. With API and shader validation, in both builds: `aurore_gpu_tests [gpu]` 1,143 assertions in 36 cases, `aurore_tests [gpu]` 16,637 in 16; `aurore_tests [gui]` 34 in macos-debug. The only validation message is the one a case causes on purpose. Tidy clean on the changed units; scope fixtures 144.
  Evidence: `test_gpu_render_graph.cpp` is on in its three modes. It ran 20 times with the barrier and timing cases, without a difference. Of 23 faults planted in the backend, 21 make a GPU case fail, among them every barrier left out. Two are neither caught nor reported by validation: no alias visibility on the barriers, and debug groups left open after a recording that throws. Labels inside a rendering have no duration; the others are zero or more.
  Evidence: A GPU capture of the graph's fourth frame, read with `gpudebug`, showed barriers that waited for more and more stages: a pass that only clears or loads did not count as work. Fixed, then captured again: an ordinary pass waits for the fragment stage only. The two compute passes of this graph dispatch nothing, so what follows them still names the stages they waited for. Not run on Windows: the new shared cases, whose shaders compile to SPIR-V; T011 runs them.
  PR: https://github.com/etherhum/aurore-engine/pull/34

- [x] T010 — Draw the editor's UI renderer on Metal.
  Weight: light
  Host: mac
  Depends on: T009
  Requirements: spec.md R2, R5
  Scope: The hidden GPU case of `aurore_ui_tests` on the Mac. No editor application.
  Read: tests/test_gpu_editor_ui.cpp, editor/ui, tests/CMakeLists.txt.
  Acceptance: The case passes on both backends with the same expected pixels. The complete suite is on: its list equals the one of Windows, apart from reasons recorded in platform_cases.json.
  Validation: M, MG for both executables, P with both inventories.
  Evidence: 2026-12-23 on the task branch, Apple M2 Pro, macOS 27.3.1, SDK 27.3. The case is the one Windows passed in T003: only its first comment and the build rules change. With API and shader validation, in macos-debug and macos-asan: `aurore_ui_tests [gpu]` 44 assertions, `aurore_gpu_tests [gpu]` 1,143 in 36 cases, `aurore_tests [gpu]` 16,637 in 16. The only validation message is the one a case causes on purpose. `ctest`: 1480 of 1480 in both. Tidy clean on the case.
  Evidence: Four faults planted in the Metal backend make the case fail: blending off, additive blending, scissor ignored, first index ignored. A frame slot that is always 0 does not, because the GPU ends each small frame before the next; `test_gpu_ui_draws.cpp` checks the slots themselves and catches it.
  Evidence: Every source of `aurore_gpu_tests` and `aurore_ui_tests` is now common to both hosts. `platform_cases.json` keeps ten Windows entries, none of which waits for the Metal backend. The inventory fixtures pass (14); the comparison of the two real lists is the `test-inventory` check of the PR, required to merge.
  PR: https://github.com/etherhum/aurore-engine/pull/35

- [x] T011 — Converge M47 and show the triangle on both hosts.
  Weight: heavy
  Host: any
  Depends on: T001, T010
  Requirements: spec.md R1-R7
  Scope: Code versus spec, plan, ADR and tasks. Update the architecture page, code map, macos.md, features, known issues and debt. State what M48 needs, the image metric included. Run the demo.
  Read: All task evidence, ADR-0051, plan.md Human demo, docs/architecture/overview.md.
  Acceptance: R1 to R7 have evidence on their hosts. The demo is seen by the human. No claim of image parity.
  Validation: W, G, M, MG and P on the final code; the full matrix of both hosts on the final head.
  Evidence: Mac, 2026-12-23, `685318c2`, Apple M2 Pro, macOS 27.3.1, SDK 27.3, API and shader validation on. In macos-debug and macos-asan: `ctest` 1480 of 1480; `aurore_gpu_tests [gpu]` 1,143 assertions in 36 cases, `aurore_tests [gpu]` 16,637 in 16, `aurore_ui_tests [gpu]` 44 in 1. The only validation message is the one a case causes on purpose. `aurore_tests [gui]` 34 in macos-debug. Formatting 700 files, scope fixtures 144, inventory fixtures 14.
  Evidence: Review of R1 to R7 on the Mac side: no Metal, metal-cpp or Objective-C type outside `engine/rhi/metal/src`, apart from the T004 probe tool and the platform layer's AppKit dialogs; no operation of the RHI left unimplemented; the renderer, the render graph and the editor unchanged, apart from the shader records of D6. The accepted differences, five planted faults that nothing shows on this GPU, and what M48 needs are in plan.md "Convergence (T011)". Architecture page, README, macos.md and KI-0001 corrected.
  Evidence: Mac demo, 2026-12-23: the human opened `triangle_demo` on the M2 Pro (macos-debug, validation on), resized its window and closed it. Asked whether the triangle was right, red at the top, during the resize too: "Oui, tout est correct". The log ends cleanly without a validation message. A change of display scale was not reported; `aurore_tests [gui]` covers it.
  Evidence: Windows 11, 2026-12-23, `b1a68ba`, RX 7900 XTX (driver 2.0.416), msvc-debug, validation on. The first run of the T009 cases on Vulkan failed one: "a pass that starts over" named `Undefined` for an image just drawn, and validation reported a write after write. The case now uses a discarding barrier from the last use, as sync.hpp asks; no engine code changed. Then `aurore_gpu_tests [gpu]` 1,151 assertions in 36 cases, `aurore_tests [gpu]` 21 in 2, `aurore_ui_tests [gpu]` 44 in 1, no validation message. `dev.ps1 test` 1467 of 1467, run before that fix, which only touches a hidden case. Formatting 700 files.
  Evidence: `aurore golden compare` on the same build, one process per scene and three at a time: nine cases, 0 changed pixels, maximum error 0. Each log: validation=true, no Vulkan message through teardown, only the known glTF extension warnings.
  Evidence: Windows demo, 2026-12-23: the human watched `triangle_demo` on the RX 7900 XTX and resized its window. Asked whether the triangle was right, red at the top, during the resize too: "All correct". One new swapchain, no validation message, clean teardown; the window was closed by a close request, not by Escape.
  Evidence: Mac rerun, 2026-12-23, `0e181ea4`, macos-debug and macos-asan with API and shader validation: the corrected case and every other `[gpu]` case pass, with the counts of the first Mac run; `ctest` 1480 of 1480 in both. A backend that does not wait for what a pass drew fails the corrected case. The wait from `Undefined`, which it no longer uses, is checked by `test_metal_barriers.cpp`: a planted fault fails there. The full matrix of both hosts runs on the final head before delivery and is linked in the PR.
  PR: https://github.com/etherhum/aurore-engine/pull/36
