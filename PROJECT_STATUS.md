# Aurore Engine — Project Status

Last updated: 2026-08-26

## Roadmap change (2026-08-26)

Phase 4 ("GPU Resource System deepening") split into **Phase 4**
(Resource Lifetime Correctness — safe bindless slot reuse under
in-flight command buffers, resolves TD-0002) and **Phase 4b** (GPU
Resource Streaming — staging at scale, async transfer queue), with
Phase 4b deferred to after Phase 7 (PBR). Rationale: TD-0002 and
`MILESTONES.md` (M3 entry) already documented that Phase 6 (Materials)
cannot safely create/destroy textures at runtime without this fix — it
is a real, diagnosed dependency, not a nice-to-have. Streaming/async
transfer, however, have no concrete use case yet (engine has exactly
one static texture and one static mesh) and would be speculative,
unvalidatable engineering built ahead of need — same rationale
previously applied to job-system v0 (simple thread pool) and to
rejecting `VK_EXT_descriptor_heap` in M3. The original Phase 4 wording
conflated these two very different kinds of work; splitting them
resolves this without skipping either. See architect review
(2026-08-26; no ADR filed — recorded here per `ROADMAP.md`'s "minor
reorderings via git blame + PROJECT_STATUS note" rule; this does not
reverse ADR-0006 territory — no synchronization-ownership change, only
resource create/destroy lifetime scope). Human-approved 2026-08-26.

## Current milestone

**M4 — Resource Lifetime Correctness**: DONE (2026-08-26). Fixed
TD-0002 via a generic, fence-gated `DeferredDeletionQueue` gating
texture/buffer/image/pipeline destruction. Verified: build clean, 131
unit-test assertions passing (up from 116), manual GPU test (repeated
texture destroy/recreate while rendering) shows zero Vulkan validation
warnings across multiple cycles, no regression on M2/M3 samples.

## Current feature

None active — M4 closed. M5 (Phase 5 — Shader System) not yet
planned/specced.

## Current task

None — awaiting M5 planning.

## Completed milestones

- M0 — Project Foundation (2026-08-18).
- M1 — Platform Layer (2026-08-18). See git history / MILESTONES.md for
  detail.
- M2 — Vulkan RHI (2026-08-25). See `MILESTONES.md` for detail.
- M3 — Rendering Foundation (2026-08-25). See `MILESTONES.md` for
  detail.
- M4 — Resource Lifetime Correctness (2026-08-26). See `MILESTONES.md`
  for detail.

## Blockers

None.

## Known bugs

None currently open. See `docs/known-issues.md`.

## Technical debt

See `docs/technical-debt.md`. TD-0001 RESOLVED via ADR-0006
(2026-08-18). TD-0002 RESOLVED (2026-08-26) via spec 0004's
`DeferredDeletionQueue`. No open technical debt items currently.

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow),
ADR-0006 (Render Graph owns synchronization, now implemented by M3's
render graph v0). Plus M1's two decisions (job system v0 = thread pool;
logging = spdlog), M2's two decisions (VMA for GPU memory allocation;
swapchain recreation in scope for M2), M3's three decisions
(stb_image for texture loading; classic Descriptor Indexing over
`VK_EXT_descriptor_heap`; cube as first textured mesh), and a
post-M3 fast-follow decision (2026-08-26): adopt **glm** to replace
M3's hand-rolled `engine/core/include/aurore/core/math.hpp`, with
`Vec3`/`Mat4` kept as thin aliases so call sites were unaffected.

## Performance baseline

- `docs/performance/job-system-baseline.json` — job system array-sum
  benchmark (M1), ~3.4x speedup vs single-threaded on the dev machine.
- `docs/performance/renderdoc/triangle_demo_frame1257.rdc` — M2
  RenderDoc frame capture of `samples/triangle_demo`.
- `docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc` — M3
  RenderDoc frame capture of `samples/textured_mesh_demo`.

## Next allowed tasks

1. Write the M5 (Phase 5 — Shader System) spec: shader compilation
   pipeline, reflection, permutations, caching, hot reload (research
   shading language choice for 2026 before committing — see
   `ROADMAP.md`).
2. Update `MILESTONES.md` with full M5 detail once implementation
   completes, per the roadmap's "detail only the current milestone"
   rule.
