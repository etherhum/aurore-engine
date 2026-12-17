# Spec: 0044 - Backend-neutral RHI (M43 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Purpose and ownership

M43 makes `engine/rhi` backend-neutral so that a native Metal backend (M47-M49) implements generic primitives only. Renderer features leave `rhi::Device`, shaders become per-format blobs resolved by name, GPU layouts have one source, and uploads go through one service. The Vulkan editor renders byte-identically at every step.

[FEATURES](../../../FEATURES.md) owns F4401; this spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state; [ADR-0043](../../../docs/decisions/ADR-0043-backend-neutral-rhi.md) owns the design; [research.md](research.md) holds the re-verified findings.

## Requirements

- **R1, capabilities:** `Device::capabilities()`, `frames_in_flight()` and `memory_budget()`; the compute alignment comes from the device; callers stop relying on private constants (RHI-7, RHI-11 budget, RHI-12 frames).
- **R2, upload safety:** `CpuToGpu` writes are bounds-checked and flushed (RHI-12, KI-0018).
- **R3, per-pipeline push constants and safe frames:** graphics pipelines declare their push-constant size, checked against capabilities (RHI-4, KI-0004); an exception during recording no longer hangs the next frame; device loss is a typed error (RHI-9, KI-0018).
- **R4, shader artifacts:** `ShaderBlob{format, bytes, entry}`, a build manifest and a `ShaderLibrary`; no caller names a `.spv` file; one `ShaderStage` enum; every shader is also compiled to Metal source as a probe whose failure list may only shrink (RHI-3, RND-2, RHI-17).
- **R5, one source for GPU layouts:** shared Slang modules and C++ generated from reflection replace the hand-kept layouts, push-constant structs and duplicated constants; changing a Slang field without the C++ side fails the build (RHI-15, RND-3, KI-0017's class).
- **R6, upload service:** one staging ring with a timeline semaphore and an in-place path replaces the five blocking upload, compute and readback paths' pools and fences (RHI-8).
- **R7, binding model:** an RHI-owned bindless table that tracks its members and is bounded by capabilities; typed parameter blocks built from reflection and bound per pipeline; compute jobs use them (a mip chain in one job) (RHI-2, RHI-10, RHI-13).
- **R8, feature state out of `Device`:** lights, clusters, cascades, the shadow map, environment, atmosphere, fog, terrain, vegetation and materials are renderer-owned; the feature calls, the 19-binding set and `[[vk::binding]]` in shaders are gone; the descriptor code is table-driven (RHI-1, RHI-2, RHI-14).
- **R9, byte-identical rendering:** the eight golden cases pass at zero tolerance after every task.

## Architecture approval boundary

- **Approved when D2 is answered:** ADR-0043 (public RHI changes, shader artifact format, build-generated headers, Vulkan feature requirements).
- **Needs the human:** a new dependency (for example `libslang` at runtime), a change of golden references, a Vulkan requirement beyond ADR-0043, or a Metal-probe finding that changes the binding model.

## Bounded non-goals

- No Metal backend, no macOS build (M46-M49); no render-graph change (M44); no transfer queue (M45); no indirect-count, dispatch-indirect or pipeline cache until a caller exists.

## Feature exit criteria

- R1-R9 delivered with tests, live editor checks with clean validation, the golden suite unchanged, and the [M43 demo](plan.md#human-demo).
