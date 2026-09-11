# Spec: 0010 - ECS (Phase 9: entity/component architecture)

Status: APPROVED (2026-09-10). Both architecture decisions below
confirmed by the human: sparse-set-per-component storage, and
build-from-scratch (not vendoring EnTT). The Parent/hierarchy open
question is resolved: deferred to Phase 10. See tasks.md for
implementation.

## Summary

Add the engine's first entity/component storage and query system: a
**sparse-set-per-component** model (research-backed, see `research.md`
Question 1), scoped as a small, from-scratch (recommended, pending
human approval - see below) `engine/ecs/` module providing entity
handles (index + generation), typed component pools, and a simple
query/`View`-equivalent for iterating entities matching a component
combination. This is a **CPU-side-only, GPU-agnostic** system: it
introduces no new RHI or render-graph public API (unlike M8's compute
pipeline or M9's depth-only render target additions) and requires no
architecture change to rendering. Serialization, scene graphs, and
save/load are explicit non-goals (Phase 10, see research.md Question 5).
ECS iteration is single-threaded in this milestone (research.md
Question 4) - no job-system integration required.

## Motivation

Every sample from M3 through M9 hardcodes its scene content directly in
sample C++ (a fixed cube, a fixed sphere grid, 32 point lights
constructed and animated by hand in `main()`). `ROADMAP.md`'s dependency
spine explicitly identifies this as the next branch point: "ECS,
Physics, Animation, Audio, AI branch off once there is a working render
loop + scene representation" - the render loop has existed since M2/M3;
Aurore has never had a scene representation. Phase 9 is the first step
toward one: a way to create/destroy/compose game objects out of
independent, reusable data components, replacing ad hoc per-sample
struct arrays with a real, general storage/query mechanism that Scene
(Phase 10), Editor (Phase 11), Physics (Phase 13), and Animation
(Phase 14) will all be built on top of.

## Requirements

- R1: An **entity** is a lightweight, copyable, opaque handle (index +
  generation counter, per research.md Question 1/3's stale-handle
  precedent) with no data of its own. Entity creation/destruction is
  O(1) amortized; a destroyed entity's index is recycled with an
  incremented generation, and any stale handle referencing the old
  generation is detectably invalid (not undefined behavior) when used.
- R2: **Components** are plain data structs with no required base class,
  virtual functions, or registration boilerplate (mirrors this project's
  existing POD-struct conventions in `engine/lighting`/`engine/shadows`/
  `engine/materials`). Each component type is stored in its own
  **sparse-set-backed pool**: a dense, contiguous, cache-friendly packed
  array of component instances plus a sparse indirection array keyed by
  entity index (research.md Question 1's chosen model).
- R3: Attaching/detaching a component to/from an entity is O(1) and
  touches only that component type's own pool (no reshuffling of other
  component types' storage) - this is a required, tested property, not
  an implementation detail (directly serves the anticipated Editor
  add/remove-component-in-inspector workflow, research.md Question 1).
- R4: A **query/View mechanism** allows iterating all entities that have
  a given combination of component types (e.g. "all entities with
  `Transform` and `MeshRenderer`"), producing direct references to each
  matching entity's component instances without requiring the caller to
  manually re-check existence per component. Construction of a query
  is cheap (no required setup/registration step, consistent with
  EnTT-style `view` semantics per research.md).
- R5: Component pools use a **deferred destruction** discipline for any
  component that references GPU-owned resources (e.g. a future
  `MeshRenderer` component holding a `MaterialInstance` handle) -
  reusing M4's existing `DeferredDeletionQueue` pattern, not inventing a
  new lifetime mechanism (research.md Question 3).
- R6: The ECS module has **no dependency on `engine/rhi` or
  `engine/render_graph`** - it is pure CPU-side storage; anything
  render-related (a `MeshRenderer` component's mesh/material reference)
  stores a handle/reference only, never owns or creates GPU resources
  itself (mirrors M6's `MaterialInstance` reference pattern).
- R7: At least one of `Transform` (position/rotation/scale, `glm`-backed)
  and a minimal render-facing component (e.g. `MeshRenderer` referencing
  an existing mesh + `MaterialInstance`) are implemented as the first
  real components, sufficient to demonstrate the mechanism end-to-end
  by replacing at least one existing sample's hand-rolled per-object
  struct array (e.g. `pbr_demo`'s sphere grid, or `lighting_demo`'s
  point-light array) with an ECS-backed equivalent - a concrete,
  runnable proof, not just unit-tested storage in isolation.
- R8: Unit tests cover: entity creation/destruction/recycling and
  stale-handle detection (R1), component attach/detach O(1)-touches-only-
  its-own-pool property (R3), and query correctness (a query over N
  component types returns exactly the entities that have all N,
  verified against multiple overlapping/non-overlapping component
  combinations) - all pure, GPU-independent, CI-runnable (mirrors
  M9 R8's precedent).
- R9: No performance target/benchmark is required for this milestone
  (no measured entity count exists yet to benchmark against - see
  research.md Question 4's "measure before optimizing" rationale);
  correctness and API ergonomics are the bar, not throughput.

## Architecture decision requiring human approval (resolved)

Two decisions in this spec were human-approval-gated per AGENTS.md
Section 7 / Constitution Section 7 - **both confirmed by the human on
2026-09-10:**

1. **Storage model (architecture change - new engine-wide subsystem):**
   **CONFIRMED: sparse-set-per-component storage** over archetype/table
   storage, based on a fit assessment against this project's concrete
   near-term needs (editor-driven component add/remove churn favored
   over massive-entity-count dense-iteration throughput) - not a claim
   that archetypes are inferior in general. See research.md Question 1
   for the full tradeoff analysis. This is a foundational,
   hard-to-cheaply-reverse choice (Scene/Editor/Physics/Animation all
   build directly on top of it).
2. **Build from scratch vs. vendor an existing ECS library (e.g. EnTT)
   - a new major dependency question, explicitly named in AGENTS.md
   Section 7 ("adding a major new dependency"). CONFIRMED: build from
   scratch** - a minimal, scoped, EnTT-inspired sparse-set ECS, sized
   comparably to (not larger than) M9's shadow-mapping RHI addition, not
   vendoring EnTT. research.md Question 2 laid out real, legitimate
   arguments on both sides; the human confirmed the research architect's
   leaning.

Neither decision changes the RHI, render graph, memory model, or
threading model - this spec's architecture-approval-gate scope is
narrower than M8/M9's (no new public API on an existing gated system;
this is a wholly new, additive subsystem), but "adding a major new
dependency" and "engine-wide architecture for a system everything else
will be built on" both independently triggered Section 7 regardless.

## Non-goals (explicitly out of scope for this spec)

- **Serialization, save/load, scene-file format** - Phase 10 (Scene
  System), confirmed by research.md Question 5 as the correct existing
  boundary, not a new decision. The ECS's in-memory component data must
  not be designed in a way that *precludes* future serialization (e.g.
  plain data, no unserializable state baked into component types by
  necessity), but no serialization mechanism is built in Phase 9.
- **Scene graph / parent-child hierarchy component** - **CONFIRMED
  deferred to Phase 10** (2026-09-10), alongside serialization. Not
  included in Phase 9's initial component set.
- **Job-system-parallel query iteration** - research.md Question 4;
  ECS iteration is single-threaded in this milestone, revisit only once
  a real, measured workload justifies it (see "Future reconsideration
  criteria").
- **Archetype/table storage, or any hybrid "groups"-style
  archetype-alignment optimization on top of sparse sets** - explicitly
  deferred; research.md Question 1's chosen model is plain sparse-set
  pools + a simple query, no EnTT-style "group" optimization in this
  first cut.
- **Reflection / runtime type introspection system** - not needed for
  Phase 9's storage/query mechanism (component types are known at
  compile time via C++ templates, per every researched sparse-set
  implementation); may become relevant for Phase 10's serialization or
  Phase 11's editor inspector, out of scope here.
- **Any changes to `engine/rhi`, `engine/render_graph`, `engine/
  materials`, `engine/lighting`, `engine/shadows`' public APIs** -
  R6 makes this an explicit non-goal; components only reference
  existing handles/types from these modules, they do not modify them.
- **Physics, animation, audio, AI, or gameplay-framework integration**
  - Phases 13-15/21; this spec provides the storage/query mechanism
  those systems will eventually build components on top of, not the
  systems themselves.
- **Editor UI (inspector panels, hierarchy view, gizmos)** - Phase 11;
  entirely out of scope here.

## Open questions (resolved 2026-09-10)

- **Storage model confirmation (sparse-set vs. archetype)** -
  **CONFIRMED: sparse-set.** See "Architecture decision" above.
- **Build-from-scratch vs. vendor EnTT (or similar)** - **CONFIRMED:
  build from scratch.** See "Architecture decision" above.
- **Scene-graph / parent-child relationship component:** **CONFIRMED:
  deferred to Phase 10**, alongside serialization.
- **Which existing sample gets ECS-ified first for R7's demo** (a
  recommendation, not something requiring a human decision to proceed):
  `pbr_demo`'s static sphere grid is the simplest candidate (fixed
  component set, no per-frame animation logic to port); `lighting_demo`'s
  animated point lights would more strongly exercise the query mechanism
  (per-frame `Transform` updates) but carries more risk of scope creep
  interacting with M8/M9's clustered-culling/shadow machinery.
  Recommendation: `pbr_demo`'s sphere grid, deferring `lighting_demo`
  migration to a later, optional task.
- Everything else in this spec (entity handle shape, sparse-set pool
  design, query semantics, deferred-destruction reuse of M4's queue) is
  a research-backed recommendation the architect is comfortable
  defending without further human input, consistent with this project's
  "research before asking" rule (AGENTS.md Section 8).

## Acceptance criteria

- `engine/ecs/` module exists with entity creation/destruction (R1),
  templated component pools (R2), attach/detach (R3), and a query/View
  mechanism (R4) - all unit-tested per R8, `aurore_tests` green.
- Stale entity handles are detectably invalid (not UB) when used after
  destruction/recycling - verified by a dedicated unit test.
- At least one existing sample is modified to construct its scene
  content via the ECS (entities + components) instead of a hand-rolled
  C++ struct array, and continues to render identically (a real-hardware
  run + screenshot comparison against the pre-ECS baseline, zero Vulkan
  validation warnings, no visual regression) - R7's concrete proof.
- No new public API added to `engine/rhi` or `engine/render_graph`
  (R6) - a convergence check, not just a design intent.
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete
  (not part of this spec-authoring pass).

## Future reconsideration criteria

(Mirrors ADR-style "future reconsideration" framing since this spec
carries two ADR-caliber decisions.)

- **Revisit sparse-set-vs-archetype** if: a future milestone's profiling
  shows query iteration (not add/remove) is a measured bottleneck at a
  realistic entity count for this engine's target game(s), or if entity
  counts grow far beyond what a portfolio-scale game plausibly needs
  (thousands-to-tens-of-thousands with many distinct, stable component
  combinations - the profile where archetypes' dense-iteration
  advantage would actually matter).
- **Revisit single-threaded iteration** if: profiling shows system
  iteration cost (not rendering, not physics) is a measured per-frame
  bottleneck - only then should job-system-parallel query iteration be
  designed (mirrors the job-system-v0/Phase-4b precedent exactly).
- **Revisit build-vs-vendor** if: the from-scratch implementation (once
  built) turns out to require materially more ongoing maintenance than
  anticipated (e.g. repeated correctness bugs in entity recycling/
  generation handling), or if a future milestone needs ECS features
  this project has no interest in re-implementing (e.g. a full
  reflection-driven serialization layer, at which point re-evaluating
  against a mature library's equivalent, already-solved facility
  becomes a fair comparison).
