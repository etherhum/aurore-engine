# Plan: 0044 - Backend-neutral RHI (M43 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Authority and starting boundary

- [ADR-0043](../../../docs/decisions/ADR-0043-backend-neutral-rhi.md) owns the design; [research.md](research.md) holds the findings, sources and unverified points.
- Starts after M42 (0043:T008), in particular the shared fake-device base (0043:T007), because every task here changes `Device`.

## Order and slices

1. **T001** capabilities, `frames_in_flight()`, `memory_budget()` (VMA with optional `VK_EXT_memory_budget`), the `CpuToGpu` bounds check and flush, `kInstanceSlots` tied to `frames_in_flight()`.
2. **T002** `GraphicsPipelineDesc::push_constant_size`; the `render_frame` guard (submit a minimal buffer that waits on the acquire semaphore, transitions the image, signals the fence, presents, then rethrows); a typed device-lost error. T001 and T002 are light and may share one PR.
3. **T003** `ShaderBlob`, manifest and `ShaderLibrary`; `.spv` names leave callers; the compiler's target is a parameter; the Metal-source probe runs in the build or a CTest and records an expected-failure list in this folder. Its result can reopen the binding model before T006 (stop and ask).
4. **T004** shared Slang layout modules and a generator (`tools/` or `cmake/`) reading `slangc -reflection-json`, producing headers with structs, offset and size `static_assert`s and constants; the eight records, 15 push-constant structs and cluster constants switch to generated headers.
5. **T005** `UploadService` (staging ring, batched copies at frame start, timeline semaphore, in-place path); texture, sampled-image and buffer uploads, compute jobs and readback share one submit helper. Synchronization validation enabled for the live check.
6. **T006** parameter-block layouts and groups from reflection, `CommandList::bind_group`, the bindless table as an object with membership and a variable count; compute jobs migrate first (environment build, atmosphere, volume demo).
7. **T007** the frame/view block: lights, clusters, cascades, shadow map, environment and atmosphere become renderer-owned; their `Device` calls and binding-state classes go.
8. **T008** fog, terrain, vegetation, grass, materials and pass inputs move; the 19-binding set, its constants and the 680-line constructor go; no `vk::binding` left in shaders. T007 and T008 may split further when their scope is read.
9. **T009** convergence.

## Validation protocols

- V-CPU: `./scripts/dev.ps1 test -Label rhi` plus the labels the task touches (`shader_system`, `lighting`, `shadows`, `scene_renderer`, `assets`, `editor`).
- V-GOLDEN: all eight cases at zero tolerance on every GPU task (shared rendering path). A non-zero result stops the task: compare the SPIR-V disassembly of the arithmetic, then ask the human.
- V-LIVE: [live-editor-check](../../../.agents/procedures/live-editor-check.md) with clean Vulkan validation (synchronization validation for T005).
- V-CI: the per-PR gate; the full matrix at convergence.

## Risks

- SPIR-V changes from declaration moves may shift pixels on some drivers.
- Slang's Metal output for unbounded combined-sampler arrays is unverified (T003 probe).
- The bindless table must track membership, or M47 needs a second redesign.
- M43 is the largest stage; M44 depends on T007-T008.

## Human demo

At M43 convergence (T009), on the RX 7900 XTX:

1. At the repository root, `aurore golden compare`: all eight cases pass with zero changed pixels.
2. `./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json` on a temp Sandbox copy: the scene renders as before; the Renderer tab shows the GPU pass timings; the log prints the device capabilities and memory budget; Vulkan validation is clean.
3. Open the Metal probe report in this folder: the number of shaders that already compile to Metal source.
4. Caveat: no Metal rendering exists until M47.
