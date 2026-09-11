# Spec: 0011 - Scene System (Phase 10: serialization, scene graph, save/load)

Status: APPROVED (2026-09-11). All three architecture decisions below
confirmed by the human. See tasks.md for implementation.

## Summary

Give the engine a **scene**: a hierarchy of entities (parent/child
relationships built on M10's `engine/ecs/`) with correct world-space
transform propagation, plus the ability to **save and load** a scene
to/from a JSON file on disk. This is the milestone `ROADMAP.md`'s
dependency spine names as the prerequisite for Phase 11 (Editor) -
"Editor branches off once ECS + Scene + basic rendering exist" - and
the third item in the project's own vertical-slice list ("ECS -> Scene
-> Serialization," end of Phase 10).

## Motivation

M10 (ECS) gave the engine entity/component storage and querying, but
deliberately deferred two things as out of scope: hierarchy (a
`Parent`/scene-graph relationship) and any form of persistence. Without
both, every scene is still transient, hand-built C++ in a sample's
`main()` (as it has been since M3) - there is no way to construct a
scene once, save it, and load it back, which is a hard prerequisite for
Phase 11's editor ("create/edit/save a scene," `ROADMAP.md`'s vertical
slice #4) and for any future content pipeline. This spec closes that
gap: entities can be nested under a parent with correctly-propagated
world transforms, and a `Scene` can be written to and read back from a
JSON file.

## Requirements

- R1: A `Parent(Entity)` component and a `Children(std::vector<Entity>)`
  component together represent the scene graph (research.md Question
  1). Both are always kept mutually consistent by a single
  `Scene::set_parent(Entity child, Entity parent)` function (attach) and
  `Scene::clear_parent(Entity child)` function (detach to become a root)
  - callers never mutate `Parent`/`Children` directly.
- R2: `Transform` (M10, position/rotation/scale) is reinterpreted as a
  **local**, parent-relative transform. A new `WorldTransform`
  (`core::Mat4`) component is computed once per frame by a **transform
  propagation system** (an ordinary function, not a new engine
  abstraction) that walks the hierarchy from every root entity (an
  entity with no `Parent`) down through `Children`, composing
  `parent_world * child_local` at each step (research.md Question 2). No
  dirty-flag/change-detection optimization in this first cut - every
  entity's `WorldTransform` is recomputed unconditionally each frame.
- R3: A `Scene` type owns exactly one `ecs::Registry` (research.md
  Question 6) and exposes `save(path)`/`load(path)`, both operating on a
  hand-written JSON schema (research.md Question 3) via the existing
  `nlohmann-json` dependency (no new dependency added).
- R4: Component (de)serialization is via hand-written, per-component
  `to_json`/`from_json` free functions (nlohmann-json's ADL
  customization-point convention) registered in a small, explicit
  component-type registry that `Scene::save`/`Scene::load` iterate over
  (research.md Question 4) - not a generic reflection/introspection
  system.
- R5: Entities are persisted as file-local sequential IDs, not raw
  `Entity::index`/`generation` values (research.md Question 5).
  `Parent` references in the saved file use this file-local ID; on
  load, `Scene::load` creates fresh `Entity` handles via
  `Registry::create()` and remaps every file-local `Parent` reference to
  the corresponding newly-created `Entity` before calling
  `set_parent()`.
- R6: A save-then-load round-trip of a scene containing at least
  `Transform`, `MeshRenderer`, and a `Parent`/`Children` hierarchy
  (at least 2 levels deep) reproduces an equivalent entity/component
  graph - verified by a dedicated unit test (compare component data and
  hierarchy shape before/after round-trip, not just "it doesn't crash").
- R7: At least one existing sample is modified to construct its scene
  via `Scene`/hierarchy (entities with `Parent`/`Children`, `Transform`
  driving a `WorldTransform` actually used as a per-object model matrix
  in a push constant/uniform) and to exercise save+load at least once
  (e.g. save on a keypress, load on another) - a concrete, runnable
  proof mirroring M10 R7's precedent, not just unit-tested storage in
  isolation. This is also the first ECS-backed sample to actually *use*
  a per-object world transform as a model matrix (M10's `pbr_demo`
  migration bakes sphere positions into vertex data and does not use
  `WorldTransform` as a model matrix at all).
- R8: Unit tests cover: `set_parent`/`clear_parent` keeping `Parent`/
  `Children` consistent (R1), world-transform propagation correctness
  for at least a 2-level hierarchy with non-identity parent and child
  local transforms (R2), and the save/load round-trip property (R6) -
  all pure, GPU-independent, CI-runnable (mirrors M10 R8's precedent).
- R9: No performance target/benchmark is required (no measured scene
  size exists yet - mirrors M10 R9's identical framing).

## Architecture decisions requiring human approval

Three decisions in this spec are gated per AGENTS.md Section 7 /
Constitution Section 7 and must be explicitly confirmed by the human
before any implementation task begins:

1. **Serialization format: JSON via the already-present `nlohmann-json`
   dependency**, hand-written schema (no new dependency). This is the
   engine's **first asset/serialization format** - explicitly named in
   AGENTS.md Section 7 as requiring approval regardless of how
   uncontroversial the specific choice is. See research.md Question 3
   for the full tradeoff analysis (binary format and YAML were both
   considered and are the recommended-against alternatives).
2. **Hierarchy representation: `Parent(Entity)` + `Children(std::vector
   <Entity>)` component pair**, both centrally maintained by
   `Scene::set_parent`/`clear_parent`. This is a foundational data-model
   decision for a system Editor (Phase 11) will build its hierarchy
   panel directly on top of - see research.md Question 1 for the
   `Parent`-only alternative that was considered and is recommended
   against (O(n) child enumeration, a real cost given Editor's imminent
   need for fast child enumeration).
3. **Component serialization mechanism: hand-written per-component
   `to_json`/`from_json` functions + an explicit component-type
   registry, not a reflection/introspection system.** See research.md
   Question 4 - this was explicitly flagged as an open question by
   M10's spec.md non-goals section, deferred here on purpose.

None of these three change the RHI, render graph, ECS's own internal
storage model (`SparseSet<T>`/`Registry` are unmodified - `Parent`/
`Children`/`WorldTransform` are ordinary components built on top,
exactly like M10's `Transform`/`MeshRenderer`), memory model, or
threading model - this spec adds no new public API to any already-
gated system (`engine/rhi`, `engine/render_graph`). The gate here is
specifically "adding a major new dependency"-adjacent (nlohmann-json is
already present, but *using* it as the engine's canonical scene-file
format is still the asset/serialization-format decision AGENTS.md
Section 7 names) plus the two foundational-architecture-for-future-
systems decisions (hierarchy shape, serialization-mechanism shape) that
Phase 11 (Editor) will be built directly on top of, mirroring the
"foundational, hard-to-cheaply-reverse choice" framing M10's own
spec.md used for its two gated decisions.

## Non-goals (explicitly out of scope for this spec)

- **Editor UI (hierarchy panel, save/load menu, drag-to-reparent
  interaction)** - Phase 11; this spec provides the underlying
  `Scene`/hierarchy/serialization mechanism the editor will eventually
  call into, not the UI itself.
- **Asset reference resolution for meshes/textures referenced by a
  scene file** (e.g. resolving a serialized mesh/texture *path* into an
  actual loaded GPU resource, asset UUIDs, dependency graphs, a cook
  step) - Phase 12 (Asset Pipeline). This spec's `MeshRenderer`
  serialization stores whatever raw identifying data is available
  today (this project has no asset-UUID system yet) - see "Open
  questions" for how `MeshRenderer`'s GPU-resource-referencing fields
  are handled given they are not meaningfully re-loadable without an
  asset system yet.
- **Multiple simultaneously-loaded / additive / streamed scenes**
  (research.md Question 6) - a single `Scene` owning a single
  `Registry` is this milestone's scope; revisit once a concrete
  milestone needs more.
- **Scene-file versioning/migration strategy** (what happens when a
  future milestone adds a new component type or changes an existing
  one's fields, and an old save file needs to still load) - a real
  concern for any long-lived serialization format, but with only two
  serializable component types and zero external users of any saved
  file today, there is nothing to migrate yet; this is flagged as a
  known, accepted gap (see "Future reconsideration criteria"), not
  silently ignored.
- **Dirty-flag/change-detection-based transform propagation
  optimization** (research.md Question 2) - unconditional every-frame
  recomputation is this milestone's scope.
- **A generic reflection/introspection system** (research.md Question
  4) - explicit non-goal, same as M10's.
- **Any changes to `engine/rhi`, `engine/render_graph`, `engine/ecs`'s
  own `Entity`/`SparseSet<T>`/`Registry`/`View<Ts...>` public API** -
  this spec builds new components and a new `engine/scene/` module on
  top of M10's existing ECS surface, unmodified.
- **Physics, animation, audio, AI, or gameplay-framework integration**
  - Phases 13-15/21; out of scope here.

## Open questions

- **`MeshRenderer` serialization without an asset system:** M10's
  `MeshRenderer` stores opaque `std::uint64_t` vertex/index-buffer ids
  and a raw `MaterialInstance*` - neither is meaningfully serializable
  today (a buffer id is only valid for the GPU buffers a specific
  sample run happened to create; a raw pointer obviously cannot be
  saved at all). Recommendation (not requiring a human decision to
  proceed, consistent with AGENTS.md's "research before asking" rule):
  **`MeshRenderer` is not serialized in this milestone** - `Scene::save`
  skips it entirely (a documented, known gap, not a silent bug), and
  R7's sample proof exercises save/load on a hierarchy of `Transform`-
  only entities (e.g. an empty "group" node with children), which is
  sufficient to prove R1/R2/R3/R5/R6 end-to-end without requiring
  Phase 12's asset system to exist first. `Transform`/`Parent`/
  `Children` are fully round-trippable today and are the requirements
  this spec is actually scoped to prove.
- **Should `WorldTransform` itself ever be serialized?** No - it is a
  derived/computed value (R2), recomputed every load by the same
  propagation system that recomputes it every frame at runtime; only
  `Transform` (local) is serialized. Not requiring a human decision -
  this follows directly from R2's "computed, not authored" framing.
- Everything else in this spec (hierarchy component shape, transform
  propagation algorithm, JSON schema shape, entity-remapping-on-load
  approach) is a research-backed recommendation the architect is
  comfortable defending without further human input, consistent with
  AGENTS.md Section 8's "research before asking" rule.

## Acceptance criteria

- `Parent`/`Children` components exist, centrally maintained by
  `Scene::set_parent`/`clear_parent` (R1) - unit-tested for consistency
  under interleaved attach/detach (R8).
- `WorldTransform` is computed correctly for at least a 2-level
  hierarchy with non-identity local transforms at each level (R2),
  unit-tested (R8).
- `Scene::save`/`Scene::load` round-trip a scene containing `Transform`
  + a multi-level `Parent`/`Children` hierarchy with no data loss or
  hierarchy-shape change (R6), unit-tested (R8).
- At least one existing sample (or a new, small sample if none fits
  cleanly - see plan.md) is modified/added to build its scene via
  `Scene`, use a real per-object `WorldTransform` as a model matrix, and
  exercise save+load at runtime (R7) - a real-hardware run with zero
  Vulkan validation warnings, no visual regression versus a pre-Scene
  baseline where applicable.
- No new public API added to `engine/rhi`, `engine/render_graph`, or
  M10's `engine/ecs` `Entity`/`SparseSet<T>`/`Registry`/`View<Ts...>`
  surface (a convergence check, not just a design intent).
- `PROJECT_STATUS.md`, `FEATURES.md`, `MILESTONES.md` updated per
  AGENTS.md Section 4 once implementation and convergence are complete
  (not part of this spec-authoring pass).

## Future reconsideration criteria

- **Revisit `Parent`-only vs. `Parent`+`Children`:** if Editor's actual
  usage pattern turns out not to need fast child enumeration after all
  (unlikely, but the honest trigger condition).
- **Revisit unconditional per-frame `WorldTransform` recomputation:** if
  profiling on a real scene (once one exists, post-Editor) shows
  measurable per-frame cost - only then design dirty-flag propagation.
- **Revisit hand-written per-component serialization:** once Phase 11's
  editor inspector has a concrete reflection requirement of its own -
  re-evaluate whether a shared reflection layer should replace the
  hand-written `to_json`/`from_json` registry (a format-preserving
  implementation change, not a breaking one, per research.md Question
  4's note that this stays forward-compatible).
- **Revisit scene-file versioning:** once a second saved-file-producing
  milestone or an external user of saved scene files exists - track as
  known debt (`docs/technical-debt.md`) if it becomes a real blocker
  before then.
- **Revisit `MeshRenderer` serialization exclusion:** once Phase 12
  (Asset Pipeline) gives meshes/materials stable, serializable asset
  identifiers (UUIDs) - at that point `MeshRenderer`'s `to_json`/
  `from_json` can be added to the component registry using those IDs
  instead of the current session-local buffer ids/raw pointer.
