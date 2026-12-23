# Research: 0048 - Native Metal backend (M47)

Status: APPROVED (2026-12-23), at e5ec62e. The [decision batch](spec.md#decisions) holds the answers.

Goal: a Metal device behind `rhi::Device` that passes the same GPU conformance cases as Vulkan and draws the first
triangle on the M2 Pro. The scene renderer, the Mac editor and image parity follow in M48 and M49.

## What the repository already gives

- `rhi::Device` and `rhi::CommandList` name no renderer feature ([ADR-0043](../../../docs/decisions/ADR-0043-backend-neutral-rhi.md)).
  The Vulkan backend is 6,586 lines in 37 files. It is the measure of the work.
- The Mac build already makes a `.metallib` for each shader variant, resolved by `ShaderLibrary` ([0047:T007](../0047-cross-platform/tasks.md)).
- `platform::NativeWindow` already lends an `NSWindow*` (`Cocoa`). No Metal device, layer or queue exists.
- `BindlessMembers` tracks the images of the bindless table, so a residency set can follow it.
- The hidden `[gpu]` cases are the natural conformance suite, but they are not portable: `test_gpu_bind_group.cpp`,
  `test_upload_service.cpp` and `gpu_bench.hpp` build private Vulkan classes, and every case asks slangc for SPIR-V and reads the
  `VulkanValidation` log.

## Measured on the shaders (slangc 2026.13.1, Windows, `-target metal`)

| Finding | Evidence | Consequence |
|---|---|---|
| Push constants have no fixed slot | `pc` is `[[buffer(0)]]` in `textured_mesh.frag`, `[[buffer(1)]]` in `post_process.frag` and `atmosphere_aerial_perspective.comp` | The slot must come from reflection. `ShaderBindings` does not carry it |
| Slots are per stage | `ui.vert` has `pc` at buffer 0 and `ui.frag` has `ui_image` at buffer 0 | `add_stage_bindings` assumes one numbering for both stages. It is right for Vulkan sets and wrong for Metal |
| Slots can pass 3 | A stage may hold 3 blocks, the bindless table and the push constants | `kMaxBoundSets` (4) cannot limit Metal slots |
| Vertex buffers share the same table | The vertex functions take `[[stage_in]]`, so the vertex descriptor names buffer indices beside those of slangc | The backend puts vertex bindings at the top of the 31 slots, away from slangc's |
| Kernels carry no thread-group size | No attribute in the Metal source. Reflection has `"threadGroupSize"` | Metal needs it at pipeline creation or dispatch. The RHI must carry it |
| `float3` push constants differ (KI-0026) | SPIR-V: aligned to 16, size 12. Metal: size 16. `LitPushConstants::screen_width` is at 108 and 112 | See the next table |

Four forms were tried for KI-0026:

| Form | Metal offsets equal SPIR-V? | Note |
|---|---|---|
| `ConstantBuffer<T, ScalarDataLayout>` | No | slangc ignores it for Metal |
| `ConstantBuffer<T, CDataLayout>` | - | Refused for Metal (E36107) |
| `StructuredBuffer<T>` under `AURORE_METAL` | Yes | The Windows SPIR-V would not change, but each shader gets two declarations and Metal reads `device` memory instead of `constant` |
| A three-float struct with an accessor, and explicit pads | Yes | One declaration. On `textured_mesh.frag` the two reflections agree on every field and the C++ offsets stay (80, 96, 108). `spirv-val` passes. No arithmetic instruction changes; loads and composites do |

An implicit conversion from the struct to `float3` does not resolve for generic functions such as `normalize`, so the accessor is written at each use.

## Metal 4 or Metal 3

- Metal 4's command API needs macOS 26 ([MTL4CommandQueue](https://developer.apple.com/documentation/metal/mtl4commandqueue)),
  which is already the engine's minimum ([macos.md](../../../docs/setup/macos.md)). Apple's
  [feature tables](https://developer.apple.com/metal/capabilities/) (2026-10-23) list command allocators, argument tables and counter
  heaps from the Apple7 family. The M2 Pro is Apple8.
- Metal 4 considers all resources untracked and the app synchronizes them
  ([core API](https://developer.apple.com/documentation/metal/understanding-the-metal-4-core-api)). The render graph already
  derives every barrier with a state before and after, which maps to
  [queue barriers](https://developer.apple.com/documentation/metal/synchronizing-passes-with-consumer-barriers).
- Command allocators are reset once the GPU has finished their frame (same page), like the frame slots of the RHI.
- Encoders bind through an [argument table](https://developer.apple.com/documentation/metal/mtl4argumenttable) of addresses.
  Apple's pages show no `setBytes` there, so push constants go through a per-frame ring.
- Events work with any mix of `MTLCommandQueue` and `MTL4CommandQueue` (core API page), so a later Metal 3 part stays possible.
- Metal 3 tracks hazards by default and binds per encoder. It is older and better documented by examples, and it would hide a
  missing barrier of the render graph.

## Other facts that shape the backend

- **Residency.** [`MTLResidencySet`](https://developer.apple.com/documentation/metal/mtlresidencyset) attaches to a queue or a command buffer,
  up to 32 per queue (feature tables). One set for the device's resources is enough.
- **Placed resources.** Placement heaps exist from Apple2, which `create_memory` and `create_placed_*` need.
- **Fill.** `MTL4ComputeCommandEncoder` fills with one byte
  ([reference](https://developer.apple.com/documentation/metal/mtl4computecommandencoder)); `fill_buffer` takes 32 bits. Its only
  engine caller writes `0xFFFFFFFF`. Other values need a small internal kernel.
- **Indirect draws.** `draw_indexed_indirect` becomes one call per record.
- **Timestamps.** `writeTimestamp` takes a granularity hint; the relaxed one may sample only at encoder boundaries, the precise one may split encoders
  ([reference](https://developer.apple.com/documentation/metal/mtl4timestampgranularity)). A developer reports that an encoder without
  work leaves zero ([forum](https://developer.apple.com/forums/thread/835743)), so a zero must read as "unavailable".
- **Border colour** exists from Apple7, which `StaticSampler::ShadowCompare` needs.

## Not known yet, measured first on the Mac

Answered [below](#measured-on-the-m2-pro-t004-2026-12-23). What the sources left open before T004:

- **Y direction and winding.** The engine writes Vulkan clip space (y down, positive viewport). Metal's y points up. MoltenVK's
  maintainer reports that a negative `MTLViewport` height flips the image
  ([2017](https://moltengl.com/forums/topic/negative-viewport/)). [Apple's page](https://developer.apple.com/documentation/metal/mtlviewport)
  does not say it, nor what happens to the front face.
- **A GPU in hosted CI.** The hosted Mac is a virtual M1. No source found says whether it offers a Metal 4 device. Using it
  as a gate would be a later decision ([KI-0001](../../../docs/known-issues.md)).

## Measured on the M2 Pro (T004, 2026-12-23)

Apple M2 Pro (`applegpu_g14s`, Apple8), macOS 27.3.1 (26C91), SDK 27.3, Xcode 27.3 (27C47), metal-cpp 27.0.1, by `aurore_metal_probe`
([how to run it](../../../docs/setup/macos.md#check-and-probe)). The results below were the same in 308 runs, a quarter of them with API and
shader validation and no message. Nothing contradicts ADR-0051.

| Question | Result | Consequence |
|---|---|---|
| Clip space | With a viewport `{0, height, width, -height}` the quad covers the rows it has on Vulkan. Fragment positions and depth are right, `dfdy` has Vulkan's sign and the scissor still counts from the top. A positive height mirrors the picture | **Chosen: the negative height**, set where the backend begins rendering. No shader changes. Negating y in the vertex shader gives the same result and stays the fallback |
| Front face | Metal decides it from the winding on the screen, after the viewport. Both windings and three cull modes agree, for the negative height, the shader flip and the mirrored picture | `rhi::FrontFace` maps to `MTL::Winding` by name, with no exchange |
| Parameter blocks | 8 bytes for each member, in order of declaration: a GPU address, or a `gpuResourceID` for a texture or a sampler. Exact on the libraries of `light_culling.comp`, `environment_cube_downsample.comp` and `shadow_alpha`. An unused member may be 0 | No argument encoder |
| Bindless table | The sampler, then 16,384 textures: slots 0, 7 and 16,383 are read. Empty slots may be 0 | As `bindless.slang` declares it |
| Vertex slots | Slots 28 to 30 hold three vertex buffers while `pc` is at 0 | Vertex bindings go down from 30 |
| Argument table | A table changed between two draws gives each draw its own values | One table per stage for a whole encoder |
| Thread-group size | Accepted as the pipeline's required size and repeated at dispatch | From `ShaderBindings::thread_group_size` |
| Placement heap | A buffer, then a render target, then the buffer in the same memory, with a barrier that has `ResourceAlias` visibility. The buffer beside them does not change. The heap is untracked. The heap in the residency set is enough: without it, validation reports each placed resource | Add heaps to the set, not what they hold |
| Alignment | A 64x64 RGBA8 image needs 16,512 bytes aligned to 128, a 16 KiB buffer is aligned to 256 | Ask the device, assume nothing |

**Timestamps** (24 MHz, 8 bytes an entry). `B` is `writeTimestampIntoHeap` between two encoders, `E` is `writeTimestamp` in an encoder.

| Case | Relaxed `E` | Precise `E` | `B` |
|---|---|---|---|
| Two dispatches in one encoder | The start and the end of the encoder only | Each dispatch has its time | - |
| Encoder without work | 0 | 0 | A value |
| Pass that only clears | Vertex: a value. Fragment: 0 | The same | A value |
| Pass that draws | Four values. From the vertex entry at the start to the fragment entry at the end: 933 us, as between the two `B` | The same. The fragment entry at the start may come 0.9 ms late, once the shading has begun | A value |

- An entry of 0 means "not written": T009 reports it as absent.
- Entries are not in order. A vertex stage starts before the pass before it ends, and an encoder's first entry may precede the `B`
  before it. A difference can be negative, so subtract as signed numbers.
- A duration counts the time the GPU waits. In one run of 384 the shorter dispatch took longer than the one with four times its work.

**Validation.** Five faults were planted in copies of the probe.

- `MTL_DEBUG_LAYER=1` stops the process at a wrong slot (`SIGABRT`).
- `MTL_SHADER_VALIDATION=1` finds a store outside a buffer and a texture or heap that is not resident. It writes them to the system log only,
  and drops the access. `MTL_SHADER_VALIDATION_REPORT_TO_STDERR=1` also sends them to stderr: **set it for MG**, or a run with errors looks clean.
- Without validation, the missing residency and the store outside the buffer changed nothing visible.
- Two addresses exchanged in a block give no message. Only the values show it, so the suite must compare values.

**Hosted Mac.** The `xcode-27` image (macOS 27.0.1, 26A434, [run](https://github.com/etherhum/aurore-engine/actions/runs/51391103676)) offers an
"Apple Paravirtual device" of family Apple5, without Metal 4. The probe builds there and stops with exit code 2. CI cannot run the GPU suite on Metal,
as ADR-0051 Decision 5 assumes.

## Language binding

- Objective-C++ with ARC is already enabled on Mac and used by the platform layer. It needs nothing new.
- [metal-cpp](https://github.com/apple/metal-cpp) is Apple's header-only C++ interface, Apache-2.0. Its changelog covers Metal 4 (macOS 26) and
  macOS 27.0.1. It has the `MTL4*` headers and `CA::MetalLayer`. Apple claims no measurable overhead over the Objective-C headers.
- Ownership is manual and follows Cocoa's rules. `NS::SharedPtr` helps, and temporaries need an autorelease pool per frame and per thread.
- Epic adopted it in Unreal Engine 5.4
  ([Epic](https://www.unrealengine.com/en-US/tech-blog/bringing-unreal-engine-on-macos-up-to-feature-parity-with-windowsprogress-report)).
- The pinned vcpkg baseline has no port, so it needs an overlay like tinygltf. Release to pin: `release/metal-cpp_macOS27.0.1_iOS27.0.1`,
  commit `8cdde68ae36a636c84cbb48ebcbc8f3b60251ea0`.
- Attaching the layer to the window's `NSView` is AppKit work, so one small Objective-C++ file stays.

## Risks

- **Conformance is not image parity.** Small cases prove the primitives. The first scene arrives in M48.
- **Shared shader change.** T001 changes the SPIR-V of the lit and post passes. The nine golden cases must stay at zero changed pixels, or the task stops.
- **Two hosts.** Every Metal task needs the real Mac. Three tasks can run on Windows first.
- **Manual ownership.** A missed release leaks and an extra one crashes. macos-asan and the memory check of T006 watch it.
- **Metal 4 is young.** If a needed operation fails, the mix of queue types allows a Metal 3 path, which would need a new approval.
