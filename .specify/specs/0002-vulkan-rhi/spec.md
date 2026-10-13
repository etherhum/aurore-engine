# Spec: 0002 — Vulkan RHI (M2)

Status: APPROVED (2026-08-25, Q1/Q2 per tasks.md T001); COMPLETE — milestone closed 2026-08-25; reconciled 2026-10-06.

## Summary

Implement the first Vulkan backend behind an RHI (Render Hardware
Interface) abstraction, culminating in the project's first vertical
slice: **Window -> Vulkan -> Triangle** (ROADMAP.md, vertical slice 1).
No engine/gameplay code may reference Vulkan types directly (ADR-0003).

## Motivation

Per ROADMAP.md's dependency spine, Vulkan Context/Device is required
before any further rendering work (resource system, shaders, materials,
...). M1 (Platform Layer) is DONE and provides the window this backend
renders into.

## Requirements

- R1: Define the RHI's public interface (`engine/rhi/`) — API-agnostic
  types for: device, queue, buffer, image, command list/buffer,
  synchronization primitives (fence, binary semaphore, timeline
  semaphore, barrier description), and swapchain. No Vulkan headers/types
  in this public interface.
- R2: Implement a Vulkan backend (`engine/rhi/vulkan/`) satisfying R1:
  instance creation (with validation layers in Debug), physical device
  selection (prefer discrete GPU, must support graphics+compute+transfer
  on one queue family per research.md), logical device + queue creation,
  swapchain creation/recreation (including on window resize).
- R3: Command submission: per-frame command buffers, per-frame fences
  (CPU waits on previous frame's fence before reusing its resources),
  acquire/present binary semaphore pair. Frames-in-flight count: 2
  (double buffering) unless research reveals a reason to differ.
- R4: A thin Synchronization2-based barrier API on the RHI (raw
  primitives only — see ADR-0006; no automatic scheduling in M2).
- R5: GPU resource creation for buffers and images, backed by VMA (see
  research.md, Q1 approved 2026-08-25). Scope limited to what R6
  needs: a single vertex buffer upload path (staging buffer -> device-local
  vertex buffer via transfer).
- R6: Render a single hardcoded triangle using dynamic rendering
  (`vkCmdBeginRendering`/`vkCmdEndRendering`), a minimal
  vertex+fragment pipeline, and the vertex buffer from R5, into the
  swapchain image, presented every frame via the M1 `Application` loop.
- R7: Validation layers (including synchronization validation) enabled
  unconditionally in Debug builds. Zero unexplained validation warnings
  at the end of this milestone (AGENTS.md Section 9).
- R8: Clean shutdown: all Vulkan objects destroyed in dependency order,
  with the Debug validation layers confirming no leaked objects on exit.

## Non-goals (explicitly out of scope for this spec)

- Render Graph / Frame Graph (Phase 3 — see ADR-0006 for why the RHI is
  intentionally kept thin so Phase 3 can build directly on it).
- Bindless/descriptor indexing (nothing to index yet — no materials).
- Multi-queue / async compute (research.md: no workload justifies it yet).
- Shader compilation pipeline, reflection, caching, hot reload (Phase 5).
- Texture loading/sampling (no textured mesh yet — vertical slice 2).
- Any DirectX 12 or other backend (Vulkan only, per ADR-0003).

## Open questions (require human decision before/while implementing)

- Q1 (CRITICAL — new major dependency): RESOLVED (2026-08-25, human
  decision). Adopt **VMA** for GPU memory allocation. Implementation
  had already been written before this decision was formally confirmed
  by the human; confirmed after review of the working code (build,
  unit tests, and manual GPU run all verified clean).
- Q2 (IMPORTANT — scope): RESOLVED (2026-08-25, human decision, following
  the recommendation). Swapchain recreation/resize handling **is in
  scope** for M2. Same confirmation circumstances as Q1.

## Acceptance criteria

- The `platform_demo`-equivalent M2 sample opens a window and renders a
  single triangle via Vulkan, at a stable frame rate, using the M1
  `Application` loop.
- Resizing the window does not crash and continues rendering correctly
  (pending Q2 decision).
- Closing the window (any of the three M1-verified methods) shuts down
  cleanly with zero Vulkan validation errors/warnings and zero leaked
  objects reported.
- RenderDoc can successfully capture a frame of this sample. Captured
  2026-08-25: `docs/performance/renderdoc/triangle_demo_frame1257.rdc`.
- Unit/integration tests cover what is reasonably testable without a GPU
  in CI (e.g. RHI type construction, barrier description logic); actual
  Vulkan device/swapchain code is validated manually + via the sample,
  since GitHub Actions Windows runners have no real GPU (documented
  limitation, see Known Issues once confirmed).
