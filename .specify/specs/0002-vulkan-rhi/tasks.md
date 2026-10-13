# Tasks: 0002 — Vulkan RHI (M2)

Status: APPROVED (2026-08-25, Q1/Q2 per tasks.md T001); COMPLETE — milestone closed 2026-08-25; reconciled 2026-10-06.

- [x] T001 — Human decision (2026-08-25): Q1 -> adopt VMA. Q2 ->
      swapchain recreation/resize is in scope for M2. `vcpkg.json`
      updated accordingly.
- [x] T002 — `engine/rhi`: define public interface headers (Device,
      Buffer, Image, CommandList, Sync types, Swapchain) per plan.md.
      Vulkan-free. Verified Vulkan-free by review.
- [x] T003 — `engine/rhi/vulkan`: instance creation with validation
      layers (Debug) + synchronization validation preset.
- [x] T004 — `engine/rhi/vulkan`: physical device selection (single
      universal queue family, prefer discrete GPU) + logical device +
      queue.
- [x] T005 — `engine/rhi/vulkan`: swapchain creation (+ recreation, per
      Q2 decision).
- [x] T006 — `engine/rhi/vulkan`: per-frame command buffers, fences,
      acquire/present semaphores (frames-in-flight = 2).
- [x] T007 — `engine/rhi/vulkan`: Synchronization2 barrier API (R4).
- [x] T008 — `engine/rhi/vulkan`: buffer/image creation backed by VMA
      (per Q1 decision) — staging buffer + device-local vertex buffer
      upload path.
- [x] T009 — `shaders/`: hand-write + compile `triangle.vert`/
      `triangle.frag` to SPIR-V via `glslc`; check in source + `.spv`.
- [x] T010 — Minimal graphics pipeline (dynamic rendering, no render
      pass objects) + hardcoded triangle draw using the T008 vertex
      buffer.
- [x] T011 — Wire into a sample app (extends/parallels
      `samples/platform_demo`, or a new `samples/triangle_demo`) using
      the M1 `Application` loop.
- [x] T012 — Unit tests for anything GPU-independent (barrier
      translation logic, handle/desc types). 42 assertions passing in
      `test_rhi_types.cpp`.
- [x] T013 — Manual validation: run the sample, confirm zero Vulkan
      validation warnings, capture one frame in RenderDoc successfully,
      verify clean shutdown (no leaked objects reported by validation
      layers). Verified 2026-08-25 on real GPU hardware (AMD RX 7900
      XTX): zero validation warnings, clean shutdown. RenderDoc capture
      succeeded: `docs/performance/renderdoc/triangle_demo_frame1257.rdc`.
- [x] T014 — Document the CI limitation (no real GPU on GitHub Actions
      Windows runners) in `docs/known-issues.md` (KI-0001), with a note
      on what IS covered by CI (build + unit tests) vs what requires
      manual verification (actual rendering).
- [x] T015 — Convergence pass: code vs spec.md/plan.md. Updated
      `PROJECT_STATUS.md`, `FEATURES.md` (F0201-F0208 marked done),
      `MILESTONES.md` (M2 exit criteria all met). M2 closed.

Tasks are intentionally small and dependency-ordered per AGENTS.md
Section 2. Do not start T002+ until T001 is resolved.
