# Aurore Engine — Project Status

Last updated: 2026-08-27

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

None active — M7 closed (2026-08-27). Phase 8 (Lighting) not yet
planned/specced.

## Current feature

None active — 0007 (PBR) closed.

## Current task

None — awaiting Phase 8 (Lighting) planning.

## Completed milestones

- M0 — Project Foundation (2026-08-18).
- M1 — Platform Layer (2026-08-18). See git history / MILESTONES.md for
  detail.
- M2 — Vulkan RHI (2026-08-25). See `MILESTONES.md` for detail.
- M3 — Rendering Foundation (2026-08-25). See `MILESTONES.md` for
  detail.
- M4 — Resource Lifetime Correctness (2026-08-26). See `MILESTONES.md`
  for detail.
- M5 — Shader System (2026-08-27). Adopted Slang (ADR-0007) for
  build-time Slang-to-SPIR-V compilation, reflection-driven
  descriptor-layout validation, permutations, caching, and Debug-only
  hot reload. Two real Slang-specific bugs found and fixed during
  manual validation (matrix `mul()` operand order; hot-reload
  thread-affinity/TDR risk) — see `MILESTONES.md` for detail.
- M6 — Materials (2026-08-27). New `engine/materials/` module
  (`MaterialInstance`, `MaterialParams`, `MaterialSlotAllocator`)
  backed by a single fixed-capacity GPU storage buffer indexed by a
  `material_index` push constant field. Runtime create/destroy reuses
  M4's `DeferredDeletionQueue` unmodified; any new Vulkan descriptor
  binding stays hand-maintained, validated against shader reflection
  (mirrors M5 T015). Two real Vulkan validation issues found and fixed
  while adding the second descriptor binding — see `MILESTONES.md` for
  detail.
- M7 — PBR (2026-08-27). Cook-Torrance BRDF (GGX/Smith/Schlick +
  Lambertian diffuse) implemented in `textured_mesh.frag.slang`,
  finally consuming M6's `MaterialParams::roughness`/`::metallic`. One
  hardcoded directional light + constant ambient via a new `LightParams`
  uniform buffer (`Device::update_light`) — explicit Phase 8 boundary
  (no multi-light/clustered/shadows). Approximated ACES tone mapping.
  New `samples/pbr_demo` (6-sphere roughness x metallic grid) confirms
  physically correct BRDF behavior on real hardware — see
  `MILESTONES.md` for detail.

## Blockers

None currently open. Resolved (2026-08-27): GitHub-hosted Actions
runners (`windows-latest`) became unusable on this account ("recent
account payments have failed or your spending limit needs to be
increased" — GitHub Actions billing error, unrelated to code).
Resolved by registering a self-hosted Windows runner on the primary
dev machine and pointing `.github/workflows/ci.yml` at it instead —
see `docs/setup/self-hosted-runner.md` for the full setup/
troubleshooting record. All 5 CI checks (clang/msvc x debug/release,
clang-format) verified green on the self-hosted runner (PR #22).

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
render graph v0). ADR-0007 (shading language: Slang, 2026-08-26, for
M5's shader system). Plus M1's two decisions (job system v0 = thread pool;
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
- `docs/performance/renderdoc/materials_demo_two_materials_screenshot.png`
  — M6 manual-verification screenshot of `samples/textured_mesh_demo`
  extended with two distinct materials sharing one pipeline.
- `docs/performance/renderdoc/pbr_demo_roughness_metallic_grid_screenshot.png`
  — M7 manual-verification screenshot of `samples/pbr_demo` (6-sphere
  roughness x metallic grid), confirming physically correct BRDF
  behavior.

## Next allowed tasks

1. Plan Phase 8 (Lighting — clustered/tiled, shadows, per
   `ROADMAP.md`): write `.specify/specs/0008-lighting/{spec,plan,
   research,tasks}.md`. Will need to decide a real multi-light storage
   model (array + culling, e.g. clustered/tiled) to replace M7's
   single hardcoded `LightParams`, and a shadow-mapping technique.
2. Update `MILESTONES.md`'s "Future milestones" section once Phase 8
   planning starts, per the roadmap's "detail only the current
   milestone" rule.
