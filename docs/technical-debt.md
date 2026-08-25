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

**Status: OPEN (low severity today, will become real at Phase 6).**

- **Problem:** `VulkanBindlessDescriptors::destroy_texture` (M3,
  `engine/rhi/vulkan/src/vulkan_descriptors.cpp`) frees a bindless slot
  index back to the allocator and destroys the underlying image, but
  does not clear/rewrite the descriptor slot's `VkDescriptorImageInfo`.
  If a slot is freed and then reallocated + rewritten while a
  previously-recorded, still in-flight command buffer references the
  old texture at that same slot index, that command buffer could read
  a destroyed image (use-after-free at the GPU level).
- **Impact today:** none — M3 creates exactly one texture at startup
  and only calls `destroy_texture` at final shutdown, after
  `Device::wait_idle()`, so no in-flight command buffer ever references
  a freed slot. Inert in practice for M3's scope.
- **Severity:** low (currently), will become medium/high once textures
  are created/destroyed at runtime (materials system, Phase 6;
  streaming, Phase 4).
- **Affected systems:** `engine/rhi/vulkan/src/vulkan_descriptors.cpp`,
  any future texture-streaming/material-hot-swap code.
- **Proposed solution:** defer slot reuse until the frame-in-flight
  fence for every frame that could have referenced the slot has
  signaled (mirrors the existing per-frame fence-wait "safe point"
  pattern already used for per-frame descriptor updates, per
  research.md's Descriptor Indexing section) — e.g. a small
  free-after-N-frames queue rather than immediate reuse.
- **Reason deferred:** no code path exercises texture destruction at
  runtime yet (Phase 6/Materials is required before this is a live
  bug); fixing it now would be speculative complexity ahead of an
  actual need.
