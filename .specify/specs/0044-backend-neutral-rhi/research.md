# Research: 0044 - Backend-neutral RHI (M43)

Planner research slice for the `/objective` "architecture and cleanup (M42-M45)", 2026-12-17, at `9faa7d1` (branch `feature/0043-architecture-objective`). Inputs: [audit](../../../docs/audit/2026-12-codebase-audit.md) sections 4.1, 4.2, 5 and 7; [ADR-0038](../../../docs/decisions/ADR-0038-agentic-foundation-program.md) Decisions 1 and 4 and its 2026-12-11 amendment; [code map](../../../docs/architecture/code-map.md). Nothing here is approved: every choice below is a proposal for the human's single decision batch.

Goal: make `engine/rhi` backend-neutral so a native Metal backend (M47-M49, Apple M2 Pro: Apple8 family, argument buffers Tier 2, unified memory, tile-based, no hardware ray tracing) can be added without re-implementing renderer features, while the editor renders identically at every step (the eight golden cases in `tests/golden/suite.json` use `max_changed: 0`, `max_error: 0`).

## Re-verified findings

The audit was taken at `d8593ef`. M40-M41 added GPU timestamps, debug labels (`rhi::ScopedLabel`, `vulkan_timings.cpp`) and colour readback. Each finding was re-checked by grep and line ranges on `9faa7d1`.

| ID | Status | Current evidence | Size |
|---|---|---|---|
| RHI-1 | Present | `Device` still carries 18 feature virtuals: materials, lights, shadow map array and image, cascades, environment (3), atmosphere (2), fog (2), terrain, vegetation (`device.hpp:131-303`). Backend state classes `EnvironmentBindingState`, `AtmosphereBindingState`, `FogBindingState` (`vulkan_descriptors.hpp:152-300`) and three "dirty then wait for all fences" blocks in `render_frame` (`vulkan_device.cpp:884-896`). 23 call sites in `scene_renderer.cpp` and `environment_builder.cpp`. | L |
| RHI-2 | Present | Public set-0 "god set" of 19 bindings (`descriptor.hpp:30-233`). 87 `[[vk::binding]]` uses in 31 of 52 shaders, for example `lit_common.slang:184-232`; zero `ParameterBlock` uses. Slang ignores Vulkan set/space numbers on Metal (see External research). | L |
| RHI-3 | Present | `ShaderModuleDesc::spirv` (`pipeline.hpp:21`); `vkCreateShaderModule` from it (`vulkan_pipeline.cpp:146-176,422`); runtime compiler hard-wired to `-target spirv -profile spirv_1_6` and `CreateProcessW` (`shader_compiler.cpp:19-31,110-121,153-163`; hot reload `hot_reload_watcher.cpp:55`); build rule `AuroreShaders.cmake:182-202`; `CompiledShader::spirv` (`compiled_shader.hpp:34`). | M |
| RHI-4 | Present | One hard-coded 128 B vertex+fragment push range for every graphics pipeline (`vulkan_pipeline.cpp:322-359`); compute already uses `push_constant_size` (`pipeline.hpp:135`, `vulkan_pipeline.cpp:434-454`). KI-0004 open. | S |
| RHI-7 | Present | No public capability query. `multi_draw_indirect` is private (`vulkan_device_selection.cpp:217,265`, `vulkan_resources.hpp:91-97`); limits are cached privately (`vulkan_resources.cpp:173-177`); `kComputeJobBufferOffsetAlignment = 256` is a fixed constant (`descriptor.hpp:454-457`). | S |
| RHI-8 | Present, grown | Blocking submit-and-wait paths: texture upload (`vulkan_resources.cpp:617-704`), sampled-image upload (`:881-944`), buffer upload (`:997-1047`), compute jobs (`vulkan_compute_job.cpp:356-358`) and, new in M40, colour/ID readback (`vulkan_device.cpp:608-655`). Each creates its own pool, staging buffer and fence. One graphics queue; no timeline semaphore enabled. | M/L |
| RHI-9 | Present | `render_frame` resets the in-flight fence (`vulkan_device.cpp:921`) before `record_commands` runs (`:970`); an exception there leaves the fence unsignalled and the acquired image's semaphore pending, so the next frame waits forever. `VK_CHECK` throws on `VK_ERROR_DEVICE_LOST` with no typed error (`vulkan_common.hpp:19-27`). KI-0018 open. | S |
| RHI-10 | Present | Caps fixed in the backend: 1,024 textures, 256 materials, 64 lights, 16x9x24 clusters, 32 lights per cluster, 4 cascades, 2,048 shadow map (`vulkan_descriptors.hpp:317-363`); the textures binding uses a fixed count, not a variable one (`vulkan_descriptors.cpp:25-37`). | M |
| RHI-11 | Partly fixed | Timestamps and debug labels landed in M40 (`vulkan_timings.cpp`, `device.hpp:44`). Still missing: memory budget (no `VK_EXT_memory_budget`, no `vmaGetHeapBudgets`), indirect-count draws, dispatch-indirect, pipeline cache. | S/M |
| RHI-12 | Present | `CpuToGpu` upload maps, copies, unmaps with no flush and no `offset + size` check (`vulkan_resources.cpp:969-975`); `SceneRenderer::kInstanceSlots = 2` is not tied to the private `kMaxFramesInFlight = 2` (`scene_renderer.hpp:491`, `vulkan_frame_context.hpp:19`). | S |
| RHI-13 | Present | Compute binding is one fixed set 1 with six fixed slots and 32 binds per frame (`descriptor.hpp:446-461`); a mip chain needs one job per level. | M |
| RHI-14 | Present | Descriptors constructor `vulkan_descriptors.cpp:16-694` (about 680 lines); `create_graphics_pipeline` `vulkan_pipeline.cpp:157-419` (about 263 lines). | M |
| RHI-15 | Present | Eight hand-kept layouts (KI-0004 lists `MaterialParams`, `EnvironmentParams`, `AtmosphereParams`, `FogParams`, plus `LightData`, `ShadowCascadeData`, `TerrainParams`, `VegetationParams`), checked by reflection-offset tests. KI-0017 was a real bug of this class. | M |
| RND-2 | Present | Shaders loaded by file name with `.spv` in 61 places across 14 files: renderer (`scene_renderer.cpp:381-408` and later), `environment_builder.cpp:182-194`, 7 samples, 4 tests. | M |
| RND-3 | Present | 15 push-constant structs in `scene_renderer.cpp:27-220`, only size-checked; `LightData` defined 5 times (C++ plus `lit_common`, `light_culling`, `fog_inject`, `post_process`), `ShadowCascadeData` 3 times; cluster grid constants in C++ and three shaders (`lit_common.slang:86-88`, `light_culling.comp.slang:30-33`, `fog_common.slang:132-134`). | M |

Related, owned elsewhere: RHI-16 (shared fake-device base; 4 `Device` implementations today: Vulkan, `CountingDevice`, `NullDevice`, a test `FakeDevice`) and RHI-17 are in M42; M43 should start after them because every task here changes `Device`. RHI-5 (render-graph resource state, load/store ops) and RND-7 (feature modules) are M44. RHI-6 (ImGui on the RHI, native window) is M46.

## External research

### Slang and Metal

- Slang translates `ParameterBlock` values into Metal argument buffers "potentially containing nested resources"; buffers map to `[[buffer(N)]]` from `register(bN/tN/uN)`, and `spaceN` is ignored on Metal ([Slang Metal target](https://shader-slang.org/slang/user-guide/metal-target-specific.html)).
- Consequence for Aurore: a binding model built on Vulkan set numbers (`[[vk::binding(b, s)]]`) does not carry to Metal; one built on `ParameterBlock`s does.
- Slang emits Metal Shading Language source and lists `metallib_2_3` to `metallib_4_0` capability atoms; Apple's compiler turns MSL into binaries ([Slang targets](https://shader-slanggithubio-aidanfnv-wip.readthedocs.io/en/latest/external/slang/docs/user-guide/09-targets.html), [capability atoms](https://shader-slanggithubio-aidanfnv-wip.readthedocs.io/en/latest/_sources/external/slang/docs/user-guide/a3-02-reference-capability-atoms.md.txt); both are a mirror of the official docs).
- Whether `slangc` on Windows emits MSL for every Aurore shader is measured below (Metal probe). Whether a `.metallib` needs Apple's `metal` tool is still not verified.

### Metal probe (T003, 2026-12-18, slangc 2026.13.1 on Windows)

**Result at M43 convergence (T009, 2026-12-19):** all 61 permutations of the 37 shaders produce Metal source, and the failure list is empty. T006 removed the last 25 failures with its table of separate textures and samplers. The limit below still holds: Apple's compiler has not seen these sources, and nothing has been rendered with Metal.

The rest of this section is the first measurement, by T003:

`tests/test_metal_probe.cpp` compiles every permutation of every `shaders/*.{vert,frag,comp}.slang` with `slangc -target metal`. The expected failures are listed in [metal-probe-failures.txt](metal-probe-failures.txt), which may only shrink: a new failure and a listed shader that compiles both fail the test.

- **Result:** 36 of 61 permutations (34 of 37 shaders) produce Metal source. All vertex and compute shaders pass. The 25 failures are `shadow_alpha.frag`, `terrain.frag` and `textured_mesh.frag`.
- **Limit:** the probe proves that `slangc` emits a source, not that Apple's compiler accepts it or that it renders. That needs the Mac (M46-M47).
- **Reported cause:** `NonUniformResourceIndex` is not available in a Metal fragment stage (E36107), also with `metallib_2_4`, `3_1` and `4_0`.
- **Hidden cause:** with that call removed in a scratch copy, the three shaders compile, but the source is wrong. The global `Sampler2D textures[]` becomes unbounded arrays passed as entry-point parameters without a `[[texture]]` or `[[sampler]]` index, and `GetDimensions` writes the width into a sampler.
- **Table shapes tried** (scratch shaders, a `ParameterBlock` with the table next to a typed block):

| Table element | slangc to Metal |
| --- | --- |
| `Sampler2D textures[]` (unbounded, combined, today's shape) | slangc crashes (access violation) |
| `Sampler2D textures[1024]` (sized, combined) | compiles, array of texture and sampler pairs |
| `Texture2D textures[]` plus separate `SamplerState` | compiles to `texture2d<float> textures[]` in an argument buffer, `GetDimensions` correct; the same source with `NonUniformResourceIndex` also passes `spirv-val` for Vulkan 1.3 |
| `DescriptorHandle<Texture2D>` in a material record | compiles |

- **Consequence for T006:** the hybrid model of ADR-0043 maps (parameter blocks, push constants and an unbounded texture table all compile), but the table cannot keep today's unbounded combined image samplers. Recommended: separate sampled images plus a small set of samplers, with a macro that drops `NonUniformResourceIndex` on Metal. The choice changes the bindless descriptor type, so it needed the human (spec.md, approval boundary).
- **Decision (human, 2026-12-18):** "Use separate samplers": an unbounded table of separate textures plus a small set of samplers. Rejected: a fixed-size table of texture and sampler pairs, which caps the number of textures.

### Slang's binding guidance

- Slang recommends grouping parameters into `ParameterBlock`s ordered from least to most frequently changing. On Vulkan each block becomes a descriptor set with an automatic uniform buffer at binding 0 for ordinary data, on D3D12 a descriptor table, on Metal an argument buffer, which alone may mix ordinary and opaque data ([Using Slang parameter blocks](https://shader-slang.org/docs/parameter-blocks/)).
- The shader-cursor article describes an engine model: one shader object per block built from reflection, a cursor that writes fields by name, and stable struct layouts so a filled block is reusable across programs. It calls manual binding a global register-allocation problem that "does not scale well" across platforms ([shader cursors](https://shader-slanggithubio-aidanfnv-wip.readthedocs.io/en/latest/shader-cursors.html)).
- Slang's own RHI, [slang-rhi](https://github.com/shader-slang/slang-rhi) (Vulkan, D3D12, Metal, CUDA, WebGPU; Apache-2.0 with LLVM exception), states the API "is free to change" with no ABI guarantee: a reference to read, not a dependency to adopt.

### WebGPU and Unreal

- WebGPU: a pipeline layout holds up to `maxBindGroups` (default 4) bind-group layouts of up to 1,000 bindings each, plus a 64 B immediate-data range ([WebGPU](https://www.w3.org/TR/webgpu/)). It is the lowest common denominator: four groups and small push data are a safe budget for a portable design.
- Unreal: shader parameters are C++ structs (`BEGIN_SHADER_PARAMETER_STRUCT`, global uniform buffers) whose metadata (`FShaderParametersMetadata`: type name, size, members) drives the shader side and the RHI uniform-buffer layout ([FShaderParametersMetadata](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/RenderCore/FShaderParametersMetadata), [FRHIUniformBufferLayout](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/RHI/FRHIUniformBufferLayout)).
- Unreal 5 adds bindless as a configuration (`Disabled`, `RayTracing`, `Minimal`, `All`) on top of that model, not as a replacement ([ERHIBindlessConfiguration](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/RHI/ERHIBindlessConfiguration)). The state-of-the-art shape is therefore a hybrid: typed blocks by frequency plus a bindless heap.

### Vulkan descriptors

- Descriptor indexing (Vulkan 1.2 core, used today) is universal on desktop GPUs ([sample](https://docs.vulkan.org/samples/latest/samples/extensions/descriptor_indexing/README.html)).
- `VK_EXT_descriptor_buffer` kept the set-based model. The newer `VK_EXT_descriptor_heap` proposal calls itself "a full replacement for that extension in newer hardware", drops set and pipeline layouts, supports direct heap indexing like Shader Model 6.6, and maps existing set/binding shaders ([proposal](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_descriptor_heap.html)).
- NVIDIA ships it from driver 610 ([NVIDIA blog, 2026-06-25](https://developer.nvidia.com/blog/streamlining-resource-binding-with-end-to-end-support-for-vulkan-descriptor-heaps/)). AMD support for the human's RX 7900 XTX is not verified; the extension is still EXT, with Khronos seeking feedback before KHR.

### Metal bindless and residency

- Bindless needs argument buffers Tier 2 (Apple6 and Mac2 families and later, so the M2 Pro qualifies) ([WWDC21 10286](https://developer.apple.com/videos/play/wwdc2021/10286/), [Tier 2](https://developer.apple.com/documentation/metal/mtlargumentbufferstier/tier2)). Metal 3 writes argument buffers directly with GPU addresses and `MTLResourceID`s, without an encoder ([WWDC22 10101](https://developer.apple.com/videos/play/wwdc2022/10101/)).
- Every resource reached through an argument buffer must be resident: per encoder with `useResource`/`useHeap`, or since macOS 15 with `MTLResidencySet`s attached to a command queue, up to 32 per queue ([residency sets](https://developer.apple.com/documentation/metal/simplifying-gpu-resource-management-with-residency-sets), [addResidencySet](https://developer.apple.com/documentation/metal/mtlcommandqueue/addresidencyset(_:))).
- Consequence: the RHI's bindless table must be an object that knows its members, so a Metal backend can keep a residency set in step.
- Small per-draw data uses `setVertexBytes`/`setFragmentBytes` below 4 KB ([setVertexBytes](https://developer.apple.com/documentation/metal/mtlrendercommandencoder/setvertexbytes(_:length:index:))), so 128 B push constants map cleanly.

### Uploads and memory budget

- The Vulkan tutorial's non-blocking upload pattern records copies, signals a timeline semaphore with increasing values and reclaims staging memory once the timeline passes a value; a dedicated transfer queue then needs queue-family ownership transfers ([non-blocking uploads](https://docs.vulkan.org/tutorial/latest/Synchronization/Transfer_Queues_Streaming/02_non_blocking_uploads.html), [timeline semaphore sample](https://docs.vulkan.org/samples/latest/samples/extensions/timeline_semaphore/README.html)).
- VMA reads `VK_EXT_memory_budget` with `VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT`; `vmaGetHeapBudgets` is cheap enough per frame; `VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT` suits optional resources, not render targets ([VMA budget](https://gpuopen-librariesandsdks.github.io/VulkanMemoryAllocator/html/staying_within_budget.html)).
- On Apple unified memory, shared-storage resources are written directly, so an upload service needs a "write in place" path.

### Dependencies

- None needed. Slang is the `slangc` 2026.13.1 bundled with the Vulkan SDK (`docs/setup/toolchain.md:19`), not a vcpkg port. `vcpkg.json` already has VMA and nlohmann-json, enough for a reflection-to-C++ generator.
- Linking `libslang` for runtime compilation would be a new dependency (decision C, option 2).

## Decisions for the human

Recommendations put the state-of-the-art option first.

**A. Binding model.**
1. *Hybrid (recommended):* one RHI-owned bindless resource table (textures, samplers and storage buffers addressed by index; Vulkan: a descriptor-indexing set with a variable count bounded by capabilities; Metal: one Tier 2 argument buffer plus a residency set) and at most three typed `ParameterBlock`s per pipeline by update frequency (frame/view, pass, material or draw), plus push constants up to 128 B for per-draw data. Matches Unreal 5 (uniform buffers plus bindless) and Slang's guidance; fits WebGPU's four groups. Cost: every shader changes its declarations; bindless materials stay as they are.
2. *Bind groups only:* every resource goes through `ParameterBlock`s, no bindless. Closest to WebGPU, simplest Metal mapping, but the material texture array must be rebuilt per draw or per material and future GPU-driven work (M44 culling) gets harder. A regression from today.
3. *Bindless plus global blocks by slot:* keep set 0 as a generic slot table (`bind_global(slot, resource)`) and move only the feature code out of `Device`. Least churn, but slot numbers stay a hand-kept contract and Metal needs its own slot mapping because Slang ignores `vk::binding` there.

**B. Single source for GPU layouts.**
1. *Slang is the source, C++ generated at build time (recommended):* shared Slang modules declare the structs and constants; a small build tool reads `slangc -reflection-json` (already produced by `AuroreShaders.cmake`) and writes C++ headers with the structs, `static_assert`s on every offset and size, and constants (cluster grid, caps). It can compare the SPIR-V and Metal layouts once the MSL probe exists. Retires the eight layouts, 15 push-constant structs and the duplicated constants.
2. *Hand-kept C++ and Slang, generated checks:* the generator emits only `static_assert`s against hand-written C++. Less churn, but two copies remain.
3. *C++ is the source, Slang generated (Unreal style):* natural for C++ callers, but needs a macro-based description or a C++ parser, and shader authors lose ownership of their types.

**C. Shader artifacts.**
1. *Build-time per backend, with a manifest (recommended):* `rhi::ShaderBlob{format, bytes, entry}` replaces `ShaderModuleDesc::spirv`; the build writes a manifest (logical name, permutation, stage, per-format file, reflection); a `shader_system::ShaderLibrary` resolves names to blobs. Windows builds SPIR-V and, as a portability check, MSL source; the Mac build (M46) adds `.metallib`. Hot reload keeps the external `slangc`, with its target taken from the device's format.
2. *Runtime compilation through `libslang`:* one code path for hot reload and loading, but a new link dependency, slower startup and shipping the compiler.
3. *Naming convention only* (`.spv` or `.metallib` chosen by file suffix, no manifest): least work; keeps RND-2's string lookups.

**D. Renderer feature state out of `rhi::Device`.**
1. *Renderer-owned resources through the generic model (recommended):* lights, clusters, cascades, the shadow map, environment, atmosphere, fog, terrain, vegetation and the material table become renderer-owned buffers and images, written through per-frame ring buffers or the upload service and bound through the frame/view block and the bindless table. `Device` keeps only generic primitives; the 18 feature virtuals, three binding-state classes and the 19-binding set are deleted. M44's feature modules then take ownership piece by piece.
2. *A generic global slot table in `Device`:* feature names leave the interface but the god set stays as numbered slots. Faster, but it keeps the Vulkan-shaped contract this milestone exists to remove.

**E. Upload service scope now.**
1. *Staging ring plus timeline semaphore on the graphics queue now; transfer queue later (recommended):* one `UploadService` replaces the three upload copies, batches copies at frame start, signals a timeline value, reclaims staging memory per value, and allows in-place writes on host-visible device-local memory (unified memory, resizable BAR). Compute jobs and readback reuse its submit-and-wait helper. A dedicated transfer queue comes with asset streaming (M45 residency), behind the same interface. Metal needs no separate transfer queue.
2. *Transfer queue now:* real overlap for large imports, but queue-family ownership barriers on every uploaded resource and more validation risk with no streaming caller yet.
3. *Only merge the copies and fix flush and bounds:* smallest; leaves every upload blocking.

**F. Vulkan backend minimum.**
1. *Keep Vulkan 1.3 with descriptor indexing; enable timeline semaphores and optional `VK_EXT_memory_budget` (recommended):* universal on Windows GPUs; the RHI binding API (decision A) hides the mechanism, so descriptor heaps can replace it later.
2. *`VK_EXT_descriptor_heap` now:* closest to D3D12 and Metal heaps, but young, still EXT, AMD support unverified, and Slang support via `SPV_EXT_descriptor_heap` untested here. Revisit when it is KHR and the RX 7900 XTX driver exposes it.
3. *`VK_EXT_descriptor_buffer`:* superseded by descriptor heaps according to the proposal; not recommended.

Settled by research, not a decision: a `DeviceCapabilities` contract (ADR-0038 Decision 4) listing backend and shader format, push-constant size, uniform/storage alignments, bindless limits, multi-draw-indirect, indirect count, timestamps, unified memory, memory budget and hardware ray tracing (false on the M2 Pro). Indirect-count draws, dispatch-indirect and a pipeline cache wait for their first caller (M44 GPU culling or later) instead of landing as unused API.

## Draft task breakdown

Each task keeps the golden suite at zero changed pixels; a non-zero result stops the task for analysis, never a silent reference update. GPU tasks run the full golden suite (shared rendering path) and a live editor check with Vulkan validation clean ([live-editor-check](../../../.agents/procedures/live-editor-check.md)). Every task depends on M42's shared fake-device base (RHI-16).

- **T001 Capabilities and upload hazards** (light; depends on M42 convergence). `rhi::DeviceCapabilities` and `Device::capabilities()`, `frames_in_flight()`, `memory_budget()` (VMA plus optional `VK_EXT_memory_budget`), `CpuToGpu` bounds check and flush, `kInstanceSlots` tied to `frames_in_flight()`, the compute alignment from the device limit. Covers RHI-7, RHI-12, RHI-11 (budget). Acceptance: capabilities reported in the log and the editor's session probe; out-of-range upload rejected with an error; KI-0018 items closed. Validation: `ctest --preset msvc-debug -L rhi`, `-L scene_renderer`; live editor; full golden.
- **T002 Per-pipeline push constants and an exception-safe frame** (light; T001). `GraphicsPipelineDesc::push_constant_size` checked against capabilities; the renderer states its sizes; a guard in `render_frame` that, on an exception after the fence reset, submits a minimal buffer (image transitions, semaphore wait, fence signal), presents and rethrows; a typed device-lost error. Covers RHI-4, RHI-9. Acceptance: KI-0004's backend table gone; a GPU test throws inside the callback and the next frame completes. Validation: `-L rhi`, `-L scene_renderer`, GPU test, live editor, full golden.
- **T003 Shader blobs, library and Metal probe** (heavy; T001). `rhi::ShaderBlob`, build manifest, `shader_system::ShaderLibrary`; renderer, environment builder, samples and tests stop naming `.spv`; compiler target parameterized; a build or CTest step compiles every shader to MSL with `slangc` and records the failures (an expected list that may only shrink). Covers RHI-3, RND-2. Acceptance: no `.spv` literal outside `shader_system` and the build; SPIR-V bytes unchanged; MSL probe result recorded in research. Validation: `-L shader_system`, `-L scene_renderer`, hot reload in the live editor, full golden.
- **T004 Generated GPU layouts** (heavy; T003). Shared Slang layout modules (per decision B), the reflection-to-C++ generator, generated headers replacing the eight records, the 15 push-constant structs and the cluster/cap constants; duplicate shader definitions replaced by imports. Covers RHI-15, RND-3. Acceptance: grep shows one definition per layout; a mutation (changing a Slang field) fails the build; KI-0004's hand-kept list closed. Validation: `-L shader_system`, `-L lighting`, `-L scene_renderer`, full golden.
- **T005 Upload service** (heavy; T001). Per decision E: staging ring, timeline semaphore, batched frame-start copies, in-place path; the three upload copies, compute jobs and readback share one submit helper. Covers RHI-8. Acceptance: no per-call pool or fence remains in `vulkan_resources.cpp`; texture import in the editor still works; validation clean with synchronization validation enabled. Validation: `-L rhi`, `-L assets`, live editor import and capture, full golden.
- **T006 Binding objects and the bindless table** (heavy; T002, T004). RHI parameter-block layouts and groups built from reflection, `CommandList::bind_group`, the bindless table as an RHI object with membership tracking and a capability-bounded variable count; compute jobs (environment build, atmosphere, volume demo) migrate first, a mip chain in one job. Covers RHI-2 (foundation), RHI-10, RHI-13. Acceptance: compute set-1 fixed slots deleted; the environment build dispatch count drops; fakes implement the new calls. Validation: `-L rhi`, `-L scene_renderer`, `samples/atmosphere_check` CPU-versus-GPU comparison, live editor, full golden.
- **T007 Frame and view block for the lit path** (heavy; T005, T006). Lights, clusters, cascades, shadow map, environment and atmosphere move to renderer-owned resources in a frame/view `ParameterBlock`; the matching `Device` virtuals and binding-state classes are deleted. Covers RHI-1 (part), RHI-2. Acceptance: the "dirty then wait all fences" blocks for environment and atmosphere are gone; golden noon, sunset, courtyard and clusters unchanged. Validation: `-L rhi`, `-L lighting`, `-L shadows`, `-L scene_renderer`, live editor sun drag, full golden.
- **T008 Remaining features and the end of the god set** (heavy; T007). Fog, terrain, vegetation, grass, materials and pass inputs move; the 19-binding set, its constants and the 680-line constructor go; shaders carry no `vk::binding`. Covers RHI-1, RHI-2, RHI-14. Acceptance: `grep vk::binding shaders` is empty; `Device` has no feature names; the descriptors code is table-driven and under 300 lines. Validation: `-L rhi`, `-L scene_renderer`, `-L editor`, live editor terrain and vegetation scenes, full golden.
- **T009 Convergence** (heavy; T001-T008). Code versus spec, plan and tasks; full local suite (five presets per the milestone rule), full golden, live editor, MSL probe report, code map contract traps and KI-0004/KI-0018 updated. Human demo: run `aurore golden compare` at the repository root on the RX 7900 XTX (all eight cases pass with zero changed pixels), open `./scripts/dev.ps1 editor -Scene` on the vegetation scene and read the GPU timing table, and read the MSL probe report showing how many shaders already compile for Metal. Caveat: no Metal rendering exists until M47.

## Risks

- **Bit-exact goldens.** Moving data from push constants or set-0 buffers into parameter blocks changes SPIR-V; a driver may schedule arithmetic differently and change a few pixels. Mitigation: move declarations without changing arithmetic, compare SPIR-V disassembly of the math, and stop for the human if any case changes rather than updating references.
- **Slang Metal coverage:** measured by T003 (Metal probe above). Unbounded combined-sampler arrays do not map; `[[vk::push_constant]]` does.
- **Residency on Metal.** If the bindless table does not track membership, M47 will need a second redesign; T006 must keep that information.
- **Size.** M43 is the largest stage of the program (nine tasks, seven heavy). T007 and T008 may split further when their scope is read; M44 depends on the result.
- **Slang toolchain pinning.** The Mac build must use the same Slang version as Windows for identical layouts; a version check belongs in M46.
- **Descriptor heaps.** If AMD ships `VK_EXT_descriptor_heap` soon, decision F may be reopened; the RHI binding API is designed so only the Vulkan backend changes.
- **Not verified here:** the AMD descriptor-heap status, `slangc` MSL output on Windows, `metallib` generation requirements, and the exact count of `Device` call sites in samples (only engine sites were counted).
