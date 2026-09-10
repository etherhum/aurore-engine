# Aurore Engine — Project Status

Last updated: 2026-09-10

## Roadmap change (2026-09-10)

M9 (Phase 8b — Shadows) closed (DONE). Convergence (T017) reconfirms
both decisions from the 2026-08-28 entry below now that implementation
is complete: (1) the depth-only offscreen render target RHI/render-
graph addition was implemented exactly as approved, purely additively;
(2) point-light and spot-light shadow casting remain deferred to a
future fast-follow milestone — not yet numbered/scheduled, no ADR or
roadmap phase assigned yet, tracked only as a known gap (`MILESTONES.md`
M9 entry's "Known risks"). `ROADMAP.md`'s Phase 8b entry updated to
reflect M9's actual (not just planned) scope. See `MILESTONES.md`'s M9
entry for the full as-built summary, including two real bugs found and
fixed along the way (a pre-existing M8 clustered-light-culling Y-flip
bug, and a zero-sized-window crash unrelated to shadows).

## Roadmap change (2026-08-28)

M9 (Phase 8b — Shadows) spec/plan/research/tasks written and
human-approved. Two decisions confirmed: (1) the engine's first
depth-only offscreen render target capability is added to the RHI and
render graph (`ImageDesc::array_layers`, depth-only
`GraphicsPipelineDesc`/`begin_rendering` mode, render-graph layer-write/
array-read resource access) — purely additive, no existing
graphics-pipeline API used by prior samples changes, larger surface
than M8's compute-pipeline addition but following the same "flag for
human approval before implementation" precedent (AGENTS.md Section 7);
(2) point-light and spot-light shadow casting is deferred to a future
fast-follow milestone (not yet numbered/scheduled) — M9 implements
cascaded shadow maps for the directional light only. See
`.specify/specs/0009-shadows/` for full spec/plan/research and
tasks.md's T001 for the approval record. Human-approved 2026-08-28.

## Roadmap change (2026-08-27)

Phase 8 ("Lighting") split into **Phase 8** (multi-light storage +
culling, e.g. clustered/tiled forward shading) and **Phase 8b**
(Shadows — shadow mapping techniques), with Phase 8b deferred until
after Phase 8's multi-light model exists. Rationale: same as the
Phase 4/4b split precedent below — multi-light storage/culling and
shadow mapping are each substantial enough to warrant their own
scoped milestone (M8, M9) rather than one giant "Lighting" milestone
mixing two different, individually-reviewable bodies of work. Neither is
speculative — both are real, already-planned work from the original
Phase 8 scope; this is a sequencing/scoping split, not a deferral of
uncertain-need work (unlike Phase 4b). Human-approved 2026-08-27.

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

None active. M9 — Shadows (Phase 8b) closed DONE (2026-09-10, see
`MILESTONES.md`). The next milestone (per `ROADMAP.md`'s phase order:
Phase 9 — ECS, or a not-yet-scheduled point/spot-light-shadow fast-
follow — see M9's "Known risks") has not been planned/spec'd yet.

## Current feature

None. Awaiting the next milestone's spec (spec-driven workflow:
ROADMAP -> MILESTONE -> FEATURE -> SPEC -> PLAN -> TASKS, AGENTS.md
Section 1).

## Current task

Plan the next milestone: read `ROADMAP.md`'s phase list and
`MILESTONES.md`'s M9 entry (in particular its "Known risks" — the
still-deferred point/spot-light shadow fast-follow), decide with the
human which phase/milestone comes next, then write its spec/plan/
research/tasks under `.specify/specs/<NNNN>-<slug>/` before any
implementation begins (mirrors every prior milestone's own start).

## Note on demos (human guidance, 2026-09-09)

Per-task self-demos are not warranted mid-milestone — visual/RenderDoc
demonstration is reserved for milestone completion (AGENTS.md Section
3bis's intent), not individual tasks. Verification for in-progress
tasks is build/test/real-hardware-run based (rebuild success, `ctest`
pass count, zero Vulkan validation errors on a real-hardware run).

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
- M8 — Lighting (2026-08-27). Replaced M7's single-instance
  `LightParams` with a GPU-resident `LightData` storage buffer
  (directional + point, `kMaxLights = 64`) and clustered forward-shading
  culling: engine's first compute pipeline (human-approved new RHI
  public API) plus `light_culling.comp.slang` (16x9x24 screen-tile x
  logarithmic-depth grid). `textured_mesh.frag.slang` extended with
  real per-cluster lookup/multi-light BRDF accumulation and a
  `DEBUG_HEATMAP` debug permutation. New `samples/lighting_demo`
  (32 animated point lights). Two real bugs found and fixed
  (`push_constants()`'s hardcoded graphics-stage flags never exercised
  with a compute pipeline; cluster/light-index buffers needed to be
  host-visible/zero-initialized for samples that never dispatch
  culling). Explicit Phase 8b boundary — no shadow mapping. See
  `MILESTONES.md` for detail.
- M9 — Shadows (2026-09-10). Cascaded shadow maps (4 cascades) for the
  directional light: new `engine/shadows/` module (pure, unit-tested
  cascade split/view-projection math), the engine's first depth-only
  offscreen render target capability (human-approved new RHI public
  API — `ImageDesc::array_layers`, `GraphicsPipelineDesc::depth_only`,
  `CommandList::begin_shadow_rendering()`), a device-owned shadow map
  image array + `ShadowCascadeData` buffer, and
  `textured_mesh.frag.slang` extended with per-fragment cascade
  selection + 3x3 hardware PCF + slope-scaled bias/normal offset,
  gated behind a new `ENABLE_SHADOWS` shader permutation (`Key::G`
  toggle in `samples/lighting_demo`, which also gained a ground
  plane). Point/spot-light shadows explicitly deferred (non-goal,
  research-backed). Three real bugs found and fixed during manual
  verification: a pre-existing M8 clustered-light-culling Y-flip bug
  (cluster AABBs built with an unflipped view-space Y axis, causing
  wrong-cluster light-list reads — present since M8, only exposed by
  M9's ground plane), a ground-plane texture-tiling issue initially
  mistaken for the same bug, and an unrelated zero-sized-window crash.
  See `MILESTONES.md` for detail.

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
`DeferredDeletionQueue`. No open technical debt items currently. Note
(not yet a tracked debt item): the shared push-constant struct used by
`textured_mesh.vert/frag.slang` and its samples is now at Vulkan's
128-byte guaranteed-minimum ceiling (M8) — the next feature needing a
new per-draw field must use a uniform/storage buffer instead.

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow),
ADR-0006 (Render Graph owns synchronization, now implemented by M3's
render graph v0). ADR-0007 (shading language: Slang, 2026-08-26, for
M5's shader system). Plus M1's two decisions (job system v0 = thread pool;
logging = spdlog), M2's two decisions (VMA for GPU memory allocation;
swapchain recreation in scope for M2), M3's three decisions
(stb_image for texture loading; classic Descriptor Indexing over
`VK_EXT_descriptor_heap`; cube as first textured mesh), a post-M3
fast-follow decision (2026-08-26): adopt **glm** to replace M3's
hand-rolled `engine/core/include/aurore/core/math.hpp`, with
`Vec3`/`Mat4` kept as thin aliases so call sites were unaffected, and
M8's human-approved architecture change (2026-08-27): add the engine's
first compute pipeline capability to the RHI/render graph (purely
additive, no existing graphics-pipeline API changed) — see
`.specify/specs/0008-lighting/spec.md`'s "Architecture decision
requiring human approval" section and `MILESTONES.md`'s M8 entry.
M9's human-approved architecture change (2026-08-28): add the engine's
first depth-only offscreen render target capability to the RHI/render
graph (`ImageDesc::array_layers`, `GraphicsPipelineDesc::depth_only`,
`CommandList::begin_shadow_rendering()`, render-graph `Usage::
DepthAttachmentLayer`/`SampledArray`) — purely additive, no existing
graphics-pipeline API changed, larger surface than M8's compute-
pipeline addition but following the same precedent — see
`.specify/specs/0009-shadows/spec.md`'s "Architecture decision
requiring human approval" section and `MILESTONES.md`'s M9 entry.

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
- `docs/performance/renderdoc/lighting_demo_clustered_culling_screenshot.png`
  — M8 manual-verification screenshots (two captures ~2s apart) of
  `samples/lighting_demo`, proving live, non-uniform, animated
  per-cluster light culling.
- `docs/performance/renderdoc/lighting_demo_cluster_heatmap_screenshot.png`
  — M8 per-cluster light-count heatmap (`H` key toggle in
  `samples/lighting_demo`), showing real per-cluster count variation.
- `docs/performance/renderdoc/lighting_demo_shadows_on_screenshot.png` /
  `lighting_demo_shadows_off_screenshot.png` — M9 manual-verification
  screenshots of `samples/lighting_demo` with cascaded shadow mapping
  toggled via `Key::G` (T013/T016), confirming clean rendering (zero
  Vulkan validation errors) and the T014 fixes (ground plane texture
  tiling, M8 cluster Y-flip bug) hold.

## Next allowed tasks

1. Plan the next milestone with the human: read `ROADMAP.md`'s phase
   list (Phase 9 — ECS is next in sequence) and `MILESTONES.md`'s M9
   entry's "Known risks" (the still-deferred, unscheduled point/spot-
   light shadow fast-follow) to decide which comes first, then write
   its spec/plan/research/tasks under `.specify/specs/<NNNN>-<slug>/`
   before any implementation begins.
