# Spec: 0003 — Rendering Foundation (M3)

Status: COMPLETE — historical as-delivered milestone; see dated scope amendment below and tasks.md for evidence (reconciled 2026-10-06).

## As-delivered amendment (2026-10-06)

Authorized documentation reconciliation, not a claim of approval in 2026-08-25:
the original R7 required buffer-device-address vertex pulling. M3 delivered
standard vertex attributes (tasks.md T010; plan.md "As built"), with BDA
vertex pulling deferred. R5's device-feature check is distinct and remains
in scope. R7 below records the delivered boundary; the present-barrier
ownership simplification remains documented in plan.md. No runtime changes.

## Summary

Build the render graph (Phase 3 per ROADMAP.md/ADR-0006) on top of the
M2 RHI, add a minimal GPU resource manager for textures, adopt a
bindless descriptor model, and render the project's first textured
mesh with a basic camera — reaching the midpoint of vertical slice 2
("Camera -> Mesh -> Texture -> PBR", ROADMAP.md).

## Motivation

Per ROADMAP.md's dependency spine, the Render Graph and descriptor/
bindless model are required before materials, PBR, and lighting can be
built. ADR-0006 already decided the RHI/Render-Graph synchronization
split during M2; M3 is where that design is actually implemented and
proven against a real (if still simple) multi-pass frame (color pass +
depth).

## Requirements

- R1: Implement a render graph v0 (`engine/render_graph/` or similar —
  see plan.md for exact module layout) as a DAG compiler on top of the
  M2 RHI, per ADR-0006 Option A: passes declare resource reads/writes,
  the graph topologically sorts passes and derives a full barrier
  schedule at "compile" time, execution is a playback of precomputed
  barriers via the RHI's existing Synchronization2 primitives. No
  Vulkan types in the render graph's public interface (mirrors ADR-0003
  for the RHI itself).
- R2: The render graph manages at least one transient resource (a
  depth-stencil image) with a lifetime scoped to a single frame.
- R3: Extend the M2 GPU resource path (VMA-backed, staging-upload
  pattern) to support 2D texture loading or (single mip, single
  format, no compression).
- R4: Adopt a bindless descriptor model using core Vulkan 1.2
  Descriptor Indexing (see research.md) — a single update-after-bind
  descriptor set holding a variable-count array of combined
  image/samplers, indexed in shaders.
- R5: Verify (not just assume) the Vulkan 1.2/1.3 device features M2
  and M3 rely on (`descriptorIndexing`,
  `shaderSampledImageArrayNonUniformIndexing`,
  `descriptorBindingVariableDescriptorCount`, `runtimeDescriptorArray`,
  `bufferDeviceAddress`, `dynamicRendering`, `synchronization2`) via
  `vkGetPhysicalDeviceFeatures2` before device creation, fixing the gap
  flagged in the M2 audit (previously assumed supported without an
  explicit check).
- R6: Render a single hardcoded textured mesh (a cube or a UV-mapped
  quad — see plan.md) using a basic camera (view + projection matrix,
  static or trivially orbiting — no input-driven camera controller
  required), through the render graph's color + depth passes.
- R7: As delivered (amendment 2026-10-06), mesh vertex access uses
  standard vertex attributes. The originally specified BDA vertex-pulling
  path is deferred, not claimed implemented.
- R8: Validation layers (including synchronization validation) remain
  enabled unconditionally in Debug builds; zero unexplained validation
  warnings at the end of this milestone (same standard as M2).
- R9: Clean shutdown: all new Vulkan objects (descriptor pool/layout/
  sets, texture image, depth image) destroyed in dependency order, no
  leaks reported by validation layers.

## Non-goals (explicitly out of scope for this spec)

- Full PBR/lighting (Phase 7/8) — M3 uses an unlit or minimally-lit
  textured mesh.
- Material system (Phase 6) — the bindless texture array exists, but
  there is no material data model yet, just one hardcoded texture
  binding.
- Mesh loading/import pipeline (glTF, Phase 12) — the mesh is
  hand-authored, hardcoded C++ data, exactly like M2's triangle.
- Resource streaming, async transfer queue, resource
  aliasing/pooling, multi-frame resource lifetime tracking (Phase 4).
- `VK_EXT_descriptor_heap` (see research.md — revisit later, not this
  milestone).
- A full camera/input controller system — a minimal camera struct
  producing a view-projection matrix is sufficient.
- Shader reflection/hot-reload/permutations (Phase 5) — shaders remain
  hand-compiled SPIR-V, checked in, exactly like M2.
- Multi-queue/async compute (still no workload justifies it, per M2's
  research.md, unchanged for M3).

## Open questions (require human decision before/while implementing)

- Q1 (IMPORTANT — new dependency, low risk): RESOLVED (2026-08-25,
  human decision). Adopt **stb_image** for texture loading.
- Q2 (CRITICAL — architecture, descriptor model): RESOLVED (2026-08-25,
  human decision). Use classic **Descriptor Indexing** (Vulkan 1.2
  core), not `VK_EXT_descriptor_heap`.
- Q3 (IMPORTANT — scope): RESOLVED (2026-08-25, human decision). First
  textured mesh is a **cube**.

## Acceptance criteria

- The M3 sample (extends/parallels `samples/triangle_demo`, or a new
  `samples/textured_mesh_demo` — see plan.md) opens a window and
  renders a single textured, hardcoded mesh via the render graph, at a
  stable frame rate, using the M1 `Application` loop.
- The render graph correctly sequences at least two passes (e.g. a
  depth pre-pass or combined depth+color pass, then present) with
  barriers fully derived by the graph's compile step — no manual
  barrier placement in sample/gameplay-level code.
- Closing the window shuts down cleanly with zero Vulkan validation
  errors/warnings and zero leaked objects reported.
- RenderDoc can successfully capture a frame of this sample, and the
  capture shows the bindless descriptor set correctly bound with the
  loaded texture visible in the resource inspector.
- Device feature verification (R5) rejects/logs clearly (rather than
  silently crashing at `vkCreateDevice`) if a required Vulkan 1.2/1.3
  feature is unsupported.
- Unit/integration tests cover what is reasonably testable without a
  GPU in CI (e.g. render graph DAG/topological-sort logic, barrier
  schedule derivation given a hand-constructed pass list); actual
  Vulkan/GPU-dependent code is validated manually + via the sample,
  per the same documented CI limitation as M2 (`docs/known-issues.md`
  KI-0001).
