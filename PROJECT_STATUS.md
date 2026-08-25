# Aurore Engine — Project Status

Last updated: 2026-08-25

## Current milestone

**M3 — Rendering Foundation**: DONE (2026-08-25). Q1 (stb_image), Q2
(Descriptor Indexing, not descriptor heap), Q3 (cube mesh) resolved.
Render graph v0, bindless descriptors, texture loading, and the first
textured mesh all implemented and verified (build clean, 116 unit-test
assertions passing, manual GPU run with zero Vulkan validation
warnings, RenderDoc frame capture confirms correct rendering).

## Current feature

None active — M3 closed. M4 (Phase 4 — GPU Resource System deepening)
not yet planned/specced.

## Current task

None — awaiting M4 planning, or a fast-follow decision on adopting a
proper math library (glm) before camera/transform math grows beyond
`engine/core/include/aurore/core/math.hpp`'s minimal hand-rolled type
(flagged during M3 implementation, requires human approval as a new
dependency per Constitution Section 7).

## Completed milestones

- M0 — Project Foundation (2026-08-18).
- M1 — Platform Layer (2026-08-18). See git history / MILESTONES.md for
  detail.
- M2 — Vulkan RHI (2026-08-25). See `MILESTONES.md` for detail.
- M3 — Rendering Foundation (2026-08-25). See `MILESTONES.md` for
  detail.

## Blockers

None.

## Known bugs

None currently open. See `docs/known-issues.md`.

## Technical debt

See `docs/technical-debt.md`. TD-0001 RESOLVED via ADR-0006
(2026-08-18). TD-0002 OPEN (bindless descriptor slot reuse vs
in-flight command buffers — inert today, revisit before Phase 6).

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow),
ADR-0006 (Render Graph owns synchronization, now implemented by M3's
render graph v0). Plus M1's two decisions (job system v0 = thread pool;
logging = spdlog), M2's two decisions (VMA for GPU memory allocation;
swapchain recreation in scope for M2), and M3's three decisions
(stb_image for texture loading; classic Descriptor Indexing over
`VK_EXT_descriptor_heap`; cube as first textured mesh).

## Performance baseline

- `docs/performance/job-system-baseline.json` — job system array-sum
  benchmark (M1), ~3.4x speedup vs single-threaded on the dev machine.
- `docs/performance/renderdoc/triangle_demo_frame1257.rdc` — M2
  RenderDoc frame capture of `samples/triangle_demo`.
- `docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc` — M3
  RenderDoc frame capture of `samples/textured_mesh_demo`.

## Next allowed tasks

1. Propose and (pending human approval, Constitution Section 7) adopt
   a proper math library (e.g. glm) to replace M3's minimal hand-rolled
   `engine/core/include/aurore/core/math.hpp` before camera/transform
   math needs grow further.
2. Write the M4 (Phase 4 — GPU Resource System deepening) spec:
   streaming, resource lifetime, staging uploads, async transfer queue
   (see `ROADMAP.md`), addressing TD-0002 as part of its scope if
   materials (Phase 6) work hasn't already forced the issue.
3. Update `MILESTONES.md` with full M4 detail once the spec exists, per
   the roadmap's "detail only the current milestone" rule.
