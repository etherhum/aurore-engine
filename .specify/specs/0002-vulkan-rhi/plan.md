# Plan: 0002 — Vulkan RHI (M2)

Status: APPROVED (2026-08-25, Q1/Q2 per tasks.md T001); COMPLETE — milestone closed 2026-08-25; reconciled 2026-10-06.

**Approval-date reconciliation (2026-10-06):** the original plan said
2026-08-18. The owning spec.md Q1/Q2 and tasks.md T001 record 2026-08-25;
that date governs. No new approval is inferred.

## Module layout (proposed)

```
engine/
  rhi/
    include/aurore/rhi/
      device.hpp        # RHI-level device/queue interface
      buffer.hpp         # RHI-level buffer handle/desc
      image.hpp           # RHI-level image handle/desc
      command_list.hpp   # RHI-level command recording interface
      sync.hpp            # Fence/Semaphore/Barrier description types
      swapchain.hpp       # RHI-level swapchain interface
    vulkan/
      include/aurore/rhi/vulkan/   # (internal; not included by engine code)
      src/
        vulkan_instance.cpp
        vulkan_device.cpp
        vulkan_swapchain.cpp
        vulkan_command_list.cpp
        vulkan_sync.cpp
        vulkan_buffer.cpp   # VMA-backed, Q1 approved 2026-08-25
        vulkan_image.cpp    # VMA-backed, Q1 approved 2026-08-25
      src/vma_impl.cpp       # single TU defining VMA_IMPLEMENTATION
```

Mirrors the `engine/platform` precedent from M1: a small, focused module
with a clean public interface (`aurore/rhi/*.hpp`) and an isolated backend
(`vulkan/`) whose implementation details never leak out (ADR-0003).

## Design notes

- `Device` is created from a `Window`'s native handle (via
  `Window::native_handle()`, already exposed by M1) plus a `WindowDesc`
  or explicit width/height for the initial swapchain.
- Frames-in-flight = 2. Each frame owns: one command buffer, one "in
  flight" fence, one "image available" semaphore. Presentation uses one
  "render finished" semaphore per swapchain image (standard pattern,
  avoids a documented semaphore-reuse hazard when frames-in-flight count
  differs from swapchain image count).
- Barrier API (R4) is a thin struct describing
  src/dst stage+access+layout, translated 1:1 to
  `VkImageMemoryBarrier2`/`VkBufferMemoryBarrier2` — no automatic
  decision-making (ADR-0006).
- Vertex data for the triangle is hardcoded (position + color per
  vertex) — no mesh/asset loading exists yet (Phase 12).
- Shader source: `shaders/triangle.vert` / `shaders/triangle.frag` (GLSL),
  compiled once by hand via `glslc` (from the installed Vulkan SDK) to
  `shaders/triangle.vert.spv` / `shaders/triangle.frag.spv`, checked into
  the repo. No runtime compilation in M2 (see research.md).

## Testing plan

- Unit tests (run in CI, no GPU required): RHI type/struct correctness
  (e.g. barrier description translation logic, handle wrapper semantics)
  wherever logic exists independent of an actual Vulkan device.
- Manual/system test: the M2 sample app, run locally (GitHub Actions
  Windows runners lack a real GPU — Vulkan device creation will fail
  there; this is a known CI limitation to document, not a defect to fix
  in this milestone).
- Validation: Vulkan Validation Layers + Synchronization Validation
  enabled in Debug; zero unexplained warnings is a hard exit criterion.
- RenderDoc: manually capture one frame of the sample and confirm it
  opens correctly, as a smoke test of "GPU debugging tooling actually
  works with our RHI" (this becomes far more valuable as complexity
  grows, so worth establishing the habit now).

## Approved dependencies

- Vulkan Memory Allocator (VMA) — APPROVED (2026-08-25, spec.md Q1 and
  tasks.md T001). `vulkan-memory-allocator` added to `vcpkg.json`.
- The Vulkan SDK itself is a system dependency (not vcpkg-managed);
  `find_package(Vulkan REQUIRED)` via CMake's built-in Vulkan finder,
  using `VULKAN_SDK` (already required/verified by
  `scripts/verify_environment.ps1`).

## Task breakdown

See `tasks.md`.
