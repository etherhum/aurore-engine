# Spec: 0008 — Lighting (M8, Phase 8: multi-light storage + culling)

Status: APPROVED (2026-08-27, compute capability per tasks.md T001); COMPLETE — tasks T001-T015 and closure recorded 2026-08-27; reconciled 2026-10-06.

**Acceptance amendment — 2026-10-12:** The human authorized completion
of pre-M15 milestones on their manual verification: "For the milestones
before M15, which requires a validation with a capture or something, we
can just pass them to completed si I manually checked." For M8, this
accepts human manual attestation and explicitly waives the missing
historical RenderDoc compute-pass/buffer capture. No such capture was
performed; screenshots/heatmap demonstrate visible lighting/count
variation, not GPU pass ordering, barriers or buffer contents. Runtime,
test and Vulkan-validation requirements remain unchanged. This is a
new acceptance on this date, not backdated evidence; receipts are in
tasks.md T014/T015. The COMPLETE header records historical delivery,
not the current index closure owned by `MILESTONES.md`.

## Summary

Replace M7's single hardcoded directional light with a real multi-light
system: a GPU-resident light data buffer (directional + point lights, up
to `kMaxLights = 64`), a clustered forward-shading culling scheme (3D
screen-tile x logarithmic-depth clusters, per research.md), and a new
compute pass that builds per-cluster light index lists consumed by the
existing Cook-Torrance BRDF fragment shader (M7). Proves the result with
a new sample containing dozens of animated point lights and a visible
demonstration (debug heatmap / RenderDoc capture) that culling is
actually rejecting lights per-cluster, not just present in code.

**Shadow mapping of any kind is explicitly out of scope** — that is
Phase 8b/M9, deferred per `ROADMAP.md`'s 2026-08-27 split, and nothing in
this spec should be read as implying shadows are coming as part of M8.

## Motivation

`ROADMAP.md` places Phase 8 immediately after Phase 7 (PBR, closed as
M7), scoped explicitly as "multi-light storage + culling, e.g.
clustered/tiled forward shading" — separate from Phase 8b (shadows).
M7's spec.md/plan.md/MILESTONES.md entry all explicitly documented that
M7's single hardcoded `LightParams` "is deliberately not designed to
scale to Phase 8's needs and is expected to be replaced (not extended)
when Phase 8 starts." This spec is that replacement.

The engine still has no scene system or ECS (Phase 9/10 not started);
M8 continues M7's precedent of hardcoding demo content directly in
sample C++ code rather than inventing scene infrastructure ahead of need.

## Requirements

- R1: A GPU-resident light data buffer stores up to `kMaxLights = 64`
  lights (fixed capacity, mirrors `MaterialParams`' `kMaxMaterials`
  precedent), each with a type (directional or point), position/
  direction, color, intensity, and (for point lights) a range/radius —
  exact layout in plan.md.
- R2: A clustered forward-shading culling scheme partitions the view
  frustum into a 3D grid (2D screen tiles x logarithmic depth slices)
  and, once per frame, builds a per-cluster list of point lights that
  can affect that cluster (directional lights are always-on and are not
  subject to culling — see plan.md rationale).
- R3: The per-cluster light-list build runs as a GPU compute pass (new
  RHI/render-graph capability — see "Architecture decision requiring
  human approval" below), scheduled by the existing render graph with
  correctly derived compute-write -> fragment-read barriers (reusing
  ADR-0006's Synchronization2 barrier machinery, no new synchronization
  model).
- R4: The existing Cook-Torrance BRDF fragment shader (M7) is extended to
  look up its fragment's cluster, iterate only that cluster's culled
  point-light list plus the one always-on directional light, and
  correctly accumulate all contributions (point-light attenuation added
  per a standard windowed inverse-square falloff, cited in plan.md/
  research.md).
- R5: M7's single-instance `LightParams`/its dedicated uniform buffer are
  **removed** (not kept alongside the new system) — mirrors the
  "replace, not extend" framing already recorded in M7's own spec/plan.
- R6: A sample (`samples/lighting_demo`) hardcodes and animates a
  non-trivial number of point lights (targeted: 24-40, within
  `kMaxLights`) moving through a scene of PBR objects, in C++ — no
  scene file, no ECS, no runtime light editing UI.
- R7: A concrete, inspectable demonstration that culling is actually
  rejecting lights per-cluster (not merely present in code but
  trivially referencing all lights everywhere) — e.g. a debug
  heatmap visualization of per-cluster light counts, and/or a RenderDoc
  capture showing the cluster range/light index buffers with
  non-uniform counts across clusters.
- R8: Validation layers remain enabled unconditionally in Debug builds;
  zero unexplained Vulkan validation warnings introduced by this
  milestone's changes, including the new compute pass.
- R9: Unit tests cover GPU-independent scope: `LightData`/
  `ClusterLightRange` struct layout `static_assert`s/`offsetof` tests
  (mirrors `MaterialParams`/`LightParams` precedent), plus a CPU-side
  unit test of the cluster-index/logarithmic-Z-slice math if implemented
  as a shared pure function (see plan.md) — this is simpler,
  deterministic math worth testing directly, unlike the BRDF itself.

## Architecture decision requiring human approval (flag before
implementation)

This milestone requires adding the engine's **first-ever compute
pipeline capability** to the RHI (`create_compute_pipeline`, `dispatch`)
and the render graph (a new compute pass kind) — new public API surface
on `engine/rhi`, one of the systems AGENTS.md Section 7 explicitly names
as requiring human approval before changing. It is purely additive (no
existing graphics-pipeline API is modified) and reuses the existing
Synchronization2 barrier model (ADR-0006) with no new synchronization
primitives — see `research.md` Question 4 and `plan.md`'s "Architecture
approval gate" section for full detail, tradeoffs, and the rejected
CPU-side-culling fallback. **Implementation must not begin until this is
explicitly confirmed by the human** (tracked as tasks.md T001, a
go/no-go checkpoint, not a design task).

## Non-goals (explicitly out of scope for this spec)

- **Shadow mapping (any technique — shadow maps, cascaded shadow maps,
  point-light cube shadow maps, etc.)** — Phase 8b/M9, per `ROADMAP.md`'s
  2026-08-27 split. Nothing in M8 should assume or prepare specific
  shadow-mapping data structures beyond what a generic light array
  naturally provides.
- **Spot lights** — a real, planned future addition (small, additive
  change to the same `LightData` struct — new type + cone-angle/
  falloff fields), but not required to prove clustering/culling (a point
  light's bounding sphere is sufficient) — explicit non-goal per
  research.md Question 3, not a rejection of the feature itself.
- **Area lights, IES light profiles, or any other advanced light type.**
- **Deferred or clustered-deferred shading / any G-buffer** — rejected in
  research.md Question 1 as an unjustified renderer-architecture change
  with no offsetting benefit for this milestone's actual goal (multi-
  light culling, not overdraw/MSAA/material-complexity problems Aurore
  doesn't have yet).
- **Scene system / ECS / any general "list of game objects with
  lights attached"** — Phase 9/10. M8's light population mechanism is
  hardcoded sample C++, mirroring M7's `pbr_demo` precedent.
- **Runtime light editing UI / light create-destroy at runtime beyond a
  fixed per-frame CPU update of existing slots** — no slot allocator is
  built for M8 (see plan.md "Light population"); Phase 11 (Editor)
  territory if/when needed.
- **Configurable/dynamic cluster-grid dimensions (per-quality-tier,
  per-camera-FOV-adaptive, etc.)** — M8 uses fixed compile-time grid
  constants (`kClusterGridX/Y/Z`); making these runtime-configurable is a
  future-reconsideration item, not required to prove the mechanism.
- **Async compute (a dedicated compute queue running concurrently with
  graphics)** — the light-culling compute pass runs on the existing
  universal graphics+compute queue, scheduled in-order by the render
  graph like any other pass; a separate async-compute queue/timeline is
  explicitly out of scope (no concrete performance need has been
  diagnosed to justify it — same anti-speculative-engineering precedent
  as Phase 4b).
- **Any changes to Phase 4b (GPU resource streaming), Phase 9-13 systems,
  or the asset pipeline** — unaffected by this spec.

## Open questions (require human decision before/while implementing)

- **The compute-pipeline RHI/render-graph addition (see "Architecture
  decision requiring human approval" above) is the one point that must
  be explicitly confirmed before implementation starts.** Everything
  else in this spec (clustered-vs-tiled/deferred choice, light count,
  light types, "replace not extend" M7's struct) is a research-backed
  recommendation the architect is comfortable defending, but this one
  changes public API on a Section-7-gated system and must not be
  silently assumed approved.

No other open questions currently outstanding — the technique
(clustered forward), light budget (64), and supported types
(directional + point) are all backed by concrete research.md findings
with rejected alternatives recorded, consistent with this project's
"research before asking" rule (AGENTS.md Section 8).

## Acceptance criteria

- A GPU-resident light data buffer (up to 64 lights, directional +
  point) replaces M7's single-instance `LightParams`; `LightParams` and
  its dedicated descriptor binding are removed, not left dangling.
- A compute pass builds per-cluster light index lists once per frame,
  correctly scheduled (barriers) by the render graph. The originally
  required RenderDoc capture of compute-before-color execution and correct
  buffer contents is explicitly waived by the 2026-10-12 acceptance
  amendment above, not reported as performed.
- The fragment shader correctly accumulates the always-on directional
  light plus only the culled point lights for its cluster, verified by:
  (a) visual correctness (multiple visibly distinct point lights
  correctly lighting/coloring nearby geometry, attenuating with
  distance), and (b) a debug heatmap or logged per-cluster count showing
  non-uniform, non-trivial culling behavior (not every cluster
  referencing all lights).
- `samples/lighting_demo` runs with 24-40 animated point lights among a
  grid of PBR objects, confirmed via a real-hardware run + screenshot/
  RenderDoc capture for the milestone's baseline record, zero Vulkan
  validation warnings.
- `samples/pbr_demo` (M7) and other prior samples continue to build and
  run without regression (they may need updating if they referenced
  `LightParams`/its descriptor binding directly — track as a task, not a
  surprise).
- Unit tests added per R9; `aurore_tests` remains green with no
  regressions.
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete
  (not part of this spec-authoring pass).
