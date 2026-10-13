# Tasks: 0004 — Resource Lifetime Correctness (M4)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

- [x] T001 — `engine/rhi/vulkan/src/vulkan_deletion_queue.hpp`: implement
      the generic, Vulkan-free `DeferredDeletionQueue` (schedule /
      advance_frame_and_flush / flush_all), per plan.md's design notes.
- [x] T002 — Unit tests for `DeferredDeletionQueue`'s scheduling logic
      (GPU-independent, no VkDevice): single entry becomes eligible at
      the correct frame advance and not before; multiple entries
      scheduled across different frames each resolve independently;
      `flush_all()` fires every remaining entry unconditionally
      regardless of eligibility. 5 test cases added in
      `tests/test_deletion_queue.cpp` (131 assertions total, up from
      116).
- [x] T003 — `VulkanDevice`: owns one `DeferredDeletionQueue` instance
      (constructed with `frames_to_wait = VulkanFrameContext::
      kMaxFramesInFlight`); calls `advance_frame_and_flush()` once per
      frame at the existing per-frame-fence "safe point" in
      `render_frame()`.
- [x] T004 — `Device::destroy_texture`: rerouted through the deletion
      queue — schedules a single callback that frees the bindless slot
      and destroys the underlying image (R3), instead of doing both
      immediately.
- [x] T005 — `Device::destroy_buffer`: rerouted through the deletion
      queue the same way. `Device::destroy_image` (the generic public
      method, also used for the depth buffer's runtime recreation on
      resize) was rerouted identically, even though not separately
      numbered in this task list — same hazard class, real existing
      call site (see plan.md/spec.md for rationale).
- [x] T006 — `Device::destroy_pipeline`: rerouted through the deletion
      queue the same way.
- [x] T007 — `Device::wait_idle()`: after the existing
      `vkDeviceWaitIdle()` call, invokes `deletion_queue_.flush_all()`
      unconditionally (R5) so no resource is ever leaked at shutdown.
- [x] T008 — Manual validation sample: extended
      `samples/textured_mesh_demo` to destroy and recreate the debug
      texture every 1.5 seconds while the render loop keeps running —
      the direct empirical test of R1/R2/R3 under real GPU load with
      frames actively in flight, not just at shutdown.
- [x] T009 — Manual validation: ran the extended sample with Vulkan
      validation layers enabled (Debug default) for 6+ destroy/recreate
      cycles — bindless slots correctly alternate/reuse (0, 1, 0, 1,
      ...), zero validation errors/warnings, clean shutdown. Re-ran
      `samples/triangle_demo` and confirmed no regression (R6).
- [x] T010 — Updated `docs/technical-debt.md`: TD-0002 marked RESOLVED,
      noting the fence-gated per-frame-slot deferred-deletion mechanism
      used (mirrors how TD-0001 was closed via ADR-0006).
- [x] T011 — Convergence pass: code vs spec.md/plan.md. Updated
      `PROJECT_STATUS.md`, `FEATURES.md` (F0401-F0402),
      `MILESTONES.md` (M4 exit criteria, all met). M4 closed.

Tasks are intentionally small and dependency-ordered per AGENTS.md
Section 2. No human decision gate existed for this spec (unlike M2/M3).
