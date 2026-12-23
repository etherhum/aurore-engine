# Plan: 0048 - Native Metal backend

Status: APPROVED (2026-12-23) — [decision batch](spec.md#decisions), [ADR-0051](../../../docs/decisions/ADR-0051-metal-backend.md)

## Boundary

- New private code in `engine/rhi/metal/src/` (`metal_*.cpp`, `metal_*.hpp` and one `.mm` for the window's layer), target `aurore_rhi_metal`, built on
  Apple only and linked privately to metal-cpp, Metal, QuartzCore, Foundation and AppKit. The umbrella `aurore_engine` links it on the Mac as it links Vulkan on Windows.
- Shared code changes only in T001 to T003: Slang records, reflection, `rhi/bind_group.hpp`, `rhi/shader.hpp` and the GPU tests.
- The renderer, the render graph and the editor do not change. If a Metal task needs that, it stops (ADR-0051).

## Design

- **Ownership.** `NS::SharedPtr` for every owned object, one autorelease pool per frame. The metal-cpp implementation macros live in one source file, as VMA's do.
  Our port patches `NS::SharedPtr` to skip null objects: calling a member of one is undefined in C++, and clang-tidy blocks it (T005).
- **Frames.** One `MTL4CommandQueue`, one allocator and one ring per frame slot, one shared event as the timeline. It replaces fences for frame reuse,
  uploads and deferred destruction.
- **Binding.** An argument table per stage. A parameter block is written into the frame's ring as 8-byte handles and addresses, in the order reflection
  gives. Push constants go through the same ring. Vertex bindings take the top of the 31 buffer slots.
- **Drawing (T007).** Vertex binding `n` takes buffer slot `30 - n`. The memory of push constants grows by blocks of 64 KiB per frame slot, and a push copies
  the whole range of the pipeline. A pipeline, its buffers and its constants stay bound from one rendering to the next, as in a Vulkan command buffer;
  the encoder gets the pipeline at the first draw, because the attachments may be others. Metal has no `PolygonMode::Point`: pipeline creation refuses it.
- **Blocks (T008).** A block is written when it is bound, at the places reflection gives, and its address goes to the slot each stage has for it.
  A view of some levels, or of another shape, is made when a block first names it and kept until its image is freed.
- **Bindless table (T008).** One shared buffer: the repeat sampler, then a handle per slot. A slot is written when a texture takes it and emptied
  when the GPU has finished with the texture. Binding a pipeline binds the table.
- **Compute (T008).** Dispatches and fills between two renderings share one encoder, in which they run side by side unless a barrier
  separates them. The group size comes from reflection, because a Metal library lacks it.
  Metal fills with a repeated byte only, so `fill_buffer` is a small kernel that the backend compiles from source at its first use.
- **Barriers (T009).** Each state stands for the stages that use it: vertex, fragment, or dispatch and blit. A barrier is kept until the next command that needs
  an encoder, then encoded twice: for that encoder and for those after it. Unlike Vulkan's, two Metal barriers do not chain when nothing ran in the stage
  between them, so the second one also names what the first one waited for. What a frame leaves holds for the next one.
  Metal has no image layout, so a transition only orders stages. Nothing tracks resources: the graph's order is trusted.
- **Timings (T009).** A label outside a rendering writes a timestamp once all work before it has ended, and one once its own has: durations are never negative
  or counted twice. Inside a rendering a label is only a debug group, without a duration, because the GPU shades tile by tile.
- **Residency.** One set for the device, attached to the queue and updated when resources are created and really destroyed.
  A heap stands for what is placed in it. A removal is committed before the object is released (T006).
- **Uploads (T006).** Copies go through four shared blocks of 8 MiB, each reused once the GPU has passed its timeline value; a larger upload gets a
  buffer of its own, one at a time. The copies are recorded at once into a batch, which is submitted on its own before the next submission or when the
  blocks are full. `GpuOnly` buffers that take uploads use shared memory, so a buffer no submission can use yet is written in place.
- **Destruction (T006).** What is destroyed waits for the end of the next frame or job. An upload batch does not count: a frame still being recorded
  comes after it and may name the resource. A texture's slot is freed with its memory.
- **Command buffers (T006).** Reused, except under shader validation. Its checks keep an unowned pointer to every heap resident at a command buffer's
  last submission and read it at the next one, after the heap is gone: a crash, reproduced without the engine on macOS 27.3.1.
- **Clip space.** A viewport of negative height, set in one place in the backend. The front face keeps its name
  ([T004](research.md#measured-on-the-m2-pro-t004-2026-12-23)).
- **Errors.** Validation messages reach the engine log under one backend-neutral category that the tests can read. A wrong API call stops
  the process instead: Metal has no callback for it. Shader reports come from the process's stderr stream, which the backend copies (T005).

## Order

1. T001 to T003 on Windows: the shared contract and the portable suite, proven on Vulkan first.
2. T004 on the Mac: the unknowns, measured before any design rests on them.
3. T005 to T010 on the Mac: device, resources, pipelines, binding, synchronization, then the UI renderer. Each one turns more of the suite on.
   T005 already brings plain buffers and images, uploads and the RGBA8 readback, which the frame-recovery case needs. T006 brings the rest.
   Only one case of T006 needs no pipeline. The others of `test_gpu_textures.cpp` and `test_gpu_uploads.cpp` read results back in a compute job and came
   with T008. `test_metal_resources.cpp` covers the same content with native copies.
4. T011: convergence on both hosts.

T001, T002 and T003 can all run before the Mac is available. T004 needs none of them.

## Validation

- **W.** `./scripts/dev.ps1 configure`, `build` and the affected `test -Label`; the hidden `[gpu]` cases on the RX 7900 XTX.
- **G.** The nine golden cases on Windows, zero changed pixels, logs read through teardown ([live-editor-check](../../../.agents/procedures/live-editor-check.md)).
- **M.** `scripts/dev.sh configure`, `build`, `test` and `tidy` with `macos-debug`, and `macos-asan` for lifetime work.
- **MG.** The hidden `[gpu]` cases of the three executables on the M2 Pro with `MTL_DEBUG_LAYER=1`, `MTL_SHADER_VALIDATION=1` and
  `MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1`: all pass, no message. Without the last one, shader errors go to the system log only.
- **P.** State checks, and the scope and inventory fixtures when paths or cases move.

## Conformance cases (T003)

`aurore_gpu_tests` holds the cases of the public RHI. `gpu_bench.hpp` compiles their shaders for the device's format, and compares two
buffers on the GPU or the pixels of a target. The last column names faults planted in the Vulkan backend: each made the case fail.

| Case before | Case now | Planted fault |
|---|---|---|
| Bind groups, however many a job takes | The same, in `test_gpu_bind_group.cpp`. Unwritten words are compared too | Every buffer range starts at 0 |
| Uploads of every size, in call order (64 KiB ring) | Stays in `aurore_tests` for the private ring. `test_gpu_uploads.cpp`: a 40 MiB buffer through `Device` | The last word is not copied |
| A new buffer is written in place | Stays in `aurore_tests`: only the private service shows the path | - |
| A job whose recording throws keeps the uploads | `test_gpu_uploads.cpp`, with `run_compute_job` | The last word is not copied |
| Resources destroyed with a pending upload | `test_gpu_lifetime.cpp`, apart since T006 because it needs no pipeline | - |
| Uploaded textures and sampled images | `test_gpu_textures.cpp`: textures with their level count, and cubes with every level and face | Swapped faces |
| A texture uploaded in parts | `test_gpu_textures.cpp`: every level equals that of the whole texture | Later rows land one row too high |
| A frame whose recording throws | The same, in `test_gpu_frame_recovery.cpp` | The failed work is submitted |
| The render graph in three memory modes, async on and off | The same, in `test_gpu_render_graph.cpp`. A load that clears now shows | Load clears; image barriers left out |
| UI draws: blending, scissors, frame slots | The same, in `test_gpu_ui_draws.cpp`. The refusals of a compute job moved to `test_gpu_uploads.cpp` (T007) | Additive blending; scissor ignored; one slot |
| The editor's UI renderer | Stays in `aurore_ui_tests`, which links ImGui. On for the Mac since T010, unchanged | On Metal: blending off or additive; scissor or first index ignored |
| New | Orientation, fragment position and depth value | Flipped viewport |
| New | Front face and culling, six combinations | Exchanged windings |
| New | Four depth comparisons, with and without depth writes | LessOrEqual as Less; no depth write |
| New | Indirect draws with a stride, an offset and an empty record. Since T007 their arguments are uploaded, in `test_gpu_drawing.cpp`; a record that a shader writes has its own case in `test_gpu_render_graph.cpp` | Stride ignored |
| New (T007, faults planted in the Metal backend) | Push constants of 1,024 draws, a shorter push, and of frames in flight | One block only; the rest lost; one memory for both slots |
| New (T007) | Vertex streams per vertex and per instance, first index, first instance, five refusals | Offsets, first index or first instance ignored; wrong step |
| New (T007) | Depth-only passes into the layers of an array, then loaded and compared | Layer ignored; load clears |
| New (T007) | The unsigned attachment: clear, write, load | Clear value lost; load clears |
| New (T008) | The shadow sampler: two layers, an equal depth, outside the map | Black border; LessOrEqual; samplers exchanged |
| New (T008) | A fill between two dispatches, a block bound before its pipeline | The pipeline is lost after the fill |
| New (T008) | Every built shader of the renderer creates its pipeline | - |
| New (T008) | A shader the watcher recompiled, with another group size | The group size is always 1 |
| New (T009) | One barrier before two passes, across encoders and frames, with changing values | Barrier of the encoder, of those after it or of the last frame left out |
| New (T009) | Two barriers with nothing, labels or a clear between them | No chain |
| New (T009) | Vertices, indices and arguments a slow dispatch wrote; a dispatch that reads what a pass drew; a pass that starts over | Each state without its stage |
| New (T009) | An image and a buffer that take turns in the same memory | Aliasing barriers left out |
| New (T009) | Names and durations of the passes of six frames | Start and end exchanged; no end; an older frame |
| New | Fill of three ranges, and five refusals | Only the low byte of the value |
| New | Mip values, 3D texels, 3D storage writes and filtering, cube directions | Shifted mip source; last slice left out; swapped faces |
| New | Bindless table: four slots in one draw, both formats, a reused slot. Since T008 the unseen column has its own color | Neighbouring slots exchanged; the sampler clamps |

## Convergence (T011)

Differences between the plan and the code, accepted:

- `device.hpp` gained the name of the validation log category in T003, and `triangle_demo` a neutral title in T007. The renderer, the render graph and
  the editor did not change, apart from the shader records of D6.
- Five faults planted in the Metal backend change nothing visible on the M2 Pro, and validation does not report them: no color space on the layer, no barrier
  between two uploads, stale addresses in an argument table, no alias visibility, debug groups left open. The code follows Apple's documentation there.

What M48 needs:

- **The image metric** for two backends (FLIP, [ADR-0040](../../../docs/decisions/ADR-0040-agent-tooling.md)), decided with the first scene.
- **The scene renderer's first run on Metal.** Its 54 built libraries create their pipelines (T008), but no frame of it has run. Metal has no draw of several
  records, so each indirect draw is its own call: measure vegetation. Labels inside a rendering have no duration.
- **The editor application on macOS.** `editor/main.cpp` and `imgui_platform_win32.cpp` are Windows code, `user_settings.cpp` and `view_png.cpp` have
  Windows parts. SDL's hook for ImGui, the dialogs, the automation socket and the UI renderer are ready.
- **The samples** `lighting_demo`, `volume_demo` and `atmosphere_check`, which build on Windows only.

M49 keeps the second queue, the quality profile of the Mac and golden parity.

## Human demo

1. On the M2 Pro, `scripts/dev.sh build`, then `build/macos-debug/samples/triangle_demo/triangle_demo`: a window with a red, green and blue
   triangle, red at the top as on Windows. Resize it, change its display scale, press Escape. The log names the Metal device and shows no validation message.
2. The same machine: the hidden `[gpu]` cases, with their count beside the one of Windows.
3. On Windows, `aurore golden compare`: nine cases, zero changed pixels.

Caveats: a real Mac and a user session are needed. No scene, editor or image parity on the Mac before M48 and M49.
