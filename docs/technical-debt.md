# Technical Debt Registry

Each entry: ID, problem, impact, severity, affected systems, proposed
solution, reason deferred.

---

### TD-0001 — Render Graph vs RHI synchronization ownership undecided

**Status: RESOLVED (2026-08-18) — see ADR-0006.**

- **Problem:** ADR-0003 intentionally deferred the exact split of
  responsibility for Vulkan synchronization (barriers, semaphores) between
  the future Render Graph and the RHI layer.
- **Resolution:** ADR-0006 decided the Render Graph (Phase 3) owns all
  synchronization scheduling; the RHI (Phase 2/M2) exposes only raw
  Synchronization2 primitives with no automatic behavior. See ADR-0006
  for full rationale and research backing.

---

### TD-0002 — Bindless descriptor slot reuse vs. in-flight command buffers

**Status: RESOLVED (2026-08-26) — see spec 0004
(`.specify/specs/0004-resource-lifetime-correctness/`).**

- **Problem:** `VulkanBindlessDescriptors::destroy_texture` (M3,
  `engine/rhi/vulkan/src/vulkan_descriptors.cpp`) froze a bindless slot
  index back to the allocator and destroyed the underlying image
  immediately, with no guarantee a previously-recorded, still in-flight
  command buffer wasn't still referencing it (GPU-level use-after-free
  risk). The same immediate-destroy hazard existed for
  `Device::destroy_buffer`/`destroy_image`/`destroy_pipeline`.
- **Resolution (M4):** a generic, Vulkan-free
  `DeferredDeletionQueue` (`engine/rhi/vulkan/src/
  vulkan_deletion_queue.hpp`) now gates all four destroy paths.
  Destroying a resource schedules its actual Vulkan destruction (and,
  for textures, its bindless slot free) instead of running it
  immediately; the queue is flushed once per frame at the existing
  per-frame in-flight-fence "safe point," and unconditionally at
  `Device::wait_idle()`. A resource becomes eligible for real
  destruction only after the frame slot that could have last
  referenced it has cycled back around (`kMaxFramesInFlight = 2`
  frame-advances), per the fence-gated per-frame-slot deferred-deletion
  pattern documented in spec 0004's research.md (grounded in official
  Vulkan documentation and a matching production fix in RetroArch).
  Verified empirically: `samples/textured_mesh_demo` extended to
  destroy+reload its texture on a fixed cadence while the render loop
  keeps running (not just at shutdown) — bindless slots correctly
  alternate/reuse, zero Vulkan validation warnings across many
  destroy/recreate cycles.
