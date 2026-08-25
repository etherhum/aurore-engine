# Aurore Engine — Project Status

Last updated: 2026-08-25

## Current milestone

**M2 — Vulkan RHI**: DONE (2026-08-25). Q1 (VMA) and Q2 (swapchain
recreation in scope) resolved. ADR-0006 accepted, resolving TD-0001
(Render Graph owns synchronization; RHI stays a thin primitive layer).
Verified: build clean (MSVC/Clang), unit tests passing
(`test_rhi_types.cpp`, 42 assertions), manual GPU run (AMD RX 7900 XTX)
with zero Vulkan validation warnings and clean shutdown, RenderDoc frame
capture successful (`docs/performance/renderdoc/triangle_demo_frame1257.rdc`).

## Current feature

None active — M2 closed. M3 (Phase 3 — Rendering Foundation) not yet
planned/specced.

## Current task

None — awaiting M3 planning (spec for Phase 3: GPU resource manager,
descriptor/bindless model, render graph v0, first textured mesh).

## Completed milestones

- M0 — Project Foundation (2026-08-18).
- M1 — Platform Layer (2026-08-18). See git history / MILESTONES.md for
  detail.
- M2 — Vulkan RHI (2026-08-25). See `MILESTONES.md` for detail.

## Blockers

None.

## Known bugs

None currently open. See `docs/known-issues.md`.

## Technical debt

See `docs/technical-debt.md`. TD-0001 RESOLVED via ADR-0006
(2026-08-18). No open technical debt items currently.

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow),
ADR-0006 (Render Graph owns synchronization). Plus M1's two decisions
(job system v0 = thread pool; logging = spdlog) and M2's two decisions
(VMA for GPU memory allocation; swapchain recreation in scope for M2).

## Performance baseline

- `docs/performance/job-system-baseline.json` — job system array-sum
  benchmark (M1), ~3.4x speedup vs single-threaded on the dev machine.
- `docs/performance/renderdoc/triangle_demo_frame1257.rdc` — M2
  RenderDoc frame capture of `samples/triangle_demo`.

## Next allowed tasks

1. Write the M3 (Phase 3 — Rendering Foundation) spec: GPU resource
   manager (buffers/textures), descriptor/bindless model, render graph
   v0, first textured mesh on screen (see `ROADMAP.md`).
2. Update `MILESTONES.md` with full M3 detail once the spec exists, per
   the roadmap's "detail only the current milestone" rule.
