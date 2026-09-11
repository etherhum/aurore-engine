# Research: 0011 - Scene System (Phase 10: serialization, scene graph, save/load)

Scope reminder: `ROADMAP.md` lists Phase 10 as "Scene System
(serialization, scene graph, save/load)," explicitly separate from
Phase 9 (ECS, M10, closed 2026-09-11). M10's spec.md deferred exactly
two things here: the `Parent`/hierarchy component, and all
serialization/save-load concerns. This research covers both, plus the
scene-ownership/entity-identity questions a save/load format forces.

## Question 1 - Scene-graph / hierarchy representation

Priority-ordered sources: this project's own M10 `engine/ecs/`
implementation (the only storage model in scope - sparse-set-per-
component, no archetype); Unity's `Transform` hierarchy design (a
`Transform` component that is simultaneously the hierarchy node and the
spatial transform - the dominant, most widely shipped pattern);
Godot's `Node` tree (hierarchy as the primary object model, not an ECS
add-on - included for contrast, not adopted, since Aurore already
committed to ECS-as-primary-model in M10); EnTT's own documented
"relationship" pattern (`docs/md/entity.md`'s "hierarchies" section -
EnTT deliberately ships no built-in hierarchy component, leaving it to
application code as "just another component," consistent with its
"pay only for what you use" philosophy already cited in M10's
research.md); Bevy's `Parent`/`Children` component pair (an explicit,
maintained-bidirectional-pointer pattern in a sparse-set/archetype
hybrid ECS, closest prior art to Aurore's own storage model).

**Finding:**
- **Single `Parent(Entity)` component only** (child -> parent pointer,
  no reverse `Children` list maintained): the simplest possible
  representation - attaching/detaching a parent is a single component
  emplace/remove on the child, touching only the `Parent` sparse set
  (consistent with M10 R3's "touches only its own pool" property).
  Enumerating a parent's children, however, requires a linear scan of
  the entire `Parent` pool (O(n) in total entity count with a `Parent`
  component) - acceptable at this project's near-term entity counts
  (same "no diagnosed need to optimize" judgment M10's research.md
  Question 1 already applied to entity counts generally), but a real,
  named cost.
- **`Parent(Entity)` + `Children(std::vector<Entity>)` pair** (Bevy's
  model): O(1) child enumeration, at the cost of two components that
  must always be kept consistent by every mutation path (attach/detach
  parent must update both the child's `Parent` and the old/new
  parent's `Children` list) - a real invariant to maintain and test,
  not free. Bevy's own docs note this exact tradeoff and accept it
  because child enumeration is common in their target workloads
  (UI trees, editor hierarchy panels).
- **Tree/graph object as a side structure outside the ECS** (Godot-style
  `Node` tree, or a separate adjacency structure the ECS knows nothing
  about): rejected outright - this would create a second, parallel
  "is this entity's data here" bookkeeping structure alongside the ECS
  Registry, duplicating exactly the kind of ad hoc per-system state
  Phase 9 was built to replace with one canonical entity/component
  model. Every researched ECS-first engine (Bevy; EnTT's own
  hierarchy write-up) keeps hierarchy *as components*, not as a parallel
  structure.

**Aurore's actual near-term profile:** Phase 11 (Editor) is the
concrete, already-roadmapped consumer of hierarchy data (a hierarchy
panel showing parent/child nesting, drag-to-reparent). An editor
hierarchy panel needs to *enumerate a parent's children* interactively
and frequently (every frame while the panel is visible/being
scrolled), which is exactly the operation the `Parent`-only model makes
O(n)-in-total-entities. Given Editor is the very next milestone after
this one and is explicitly named as the reason this project has an ECS
at all (M10's spec.md motivation section), this is not a hypothetical
future need - it is the next milestone's concrete requirement, which
distinguishes this decision from the class of "revisit only once
profiling shows a need" deferrals this project usually applies
(Phase 4b streaming, M8 async compute, M10's job-system-parallel
iteration). **Decision: `Parent(Entity)` + `Children(std::vector
<Entity>)` pair, both maintained by a single `set_parent(Entity child,
Entity parent)` Scene-level function** (not left to callers to keep in
sync by hand) - centralizing the invariant-maintenance in one place is
the standard mitigation for the "two components, must stay consistent"
cost identified above, and matches this project's existing "one
correct implementation, not scattered call-site responsibility" style
(e.g. M4's `DeferredDeletionQueue` centralizing deferred-destruction
rather than leaving it to each call site).

**Rejected alternatives:**
- `Parent`-only (no `Children`): rejected given Editor's imminent,
  concrete need for fast child enumeration - revisit only if Editor's
  actual usage pattern turns out not to need it (unlikely given every
  editor hierarchy-panel precedent researched).
- Parallel non-ECS tree structure: rejected outright, contradicts the
  ECS-as-canonical-model decision Phase 9 already made.

## Question 2 - Local vs. world transform, and propagation order

Priority-ordered sources: Unity's documented `Transform.position`
(world) vs `Transform.localPosition` (parent-relative) split, and its
"transform is dirty, recompute on read" caching model; Bevy's
`Transform` (local) / `GlobalTransform` (computed, ECS-managed) split -
closest prior art given Aurore's own sparse-set ECS; Godot's
`Node3D` local/global transform caching with an explicit dirty-flag
propagation system.

**Finding:** every researched engine with a scene graph splits "the
transform a user/designer edits" (parent-relative, i.e. **local**) from
"the transform the renderer actually needs" (world-space, i.e.
**global** - computed by walking the hierarchy from each root down,
composing each ancestor's local transform). None store only a world
transform when a hierarchy exists (a moved parent would then require
rewriting every descendant's stored value immediately rather than
lazily) or only a local transform (the renderer would have to walk the
hierarchy on every single draw call, every frame, which is exactly the
per-frame recomputation this project already does once, not per-draw).

**Decision:** Aurore's existing `Transform` component (M10, position/
rotation/scale) becomes the **local** transform (parent-relative,
root-entities' local transform equals their effective world transform
since they have no `Parent`). A new component, `WorldTransform`
(a single `glm::mat4`, matching this project's existing `core::Mat4`
convention and directly usable as a model matrix - see M7-M10's
samples' existing "vertex position IS the world position, no per-object
model matrix" note in `pbr_demo`, which this system will finally make
obsolete for future ECS-backed samples that need real per-object
transforms), is computed once per frame by a dedicated **transform
propagation system** (an ordinary function per M10's plan.md "System
integration" convention, not a new engine abstraction): walk root
entities (those without a `Parent`) depth-first via each entity's
`Children` list, composing `parent_world * child_local` at each step,
writing the result into each entity's `WorldTransform`. This requires
processing parents strictly before children (a topological-order
constraint) - satisfied trivially by depth-first traversal starting
from roots, no separate sort step needed given `Children` already gives
correct traversal order (Question 1's decision to maintain `Children`
pays for itself again here).

**No dirty-flag/change-detection optimization in this first cut:**
recompute every entity's `WorldTransform` every frame unconditionally,
mirroring M10's own "no archetype/groups optimization in the first cut,
measure before optimizing" precedent (research.md Question 1) and M8's
identical reasoning for rejecting async compute ahead of a measured
need. Revisit only if profiling on a real scene shows this recomputation
cost is measurable (see "Future reconsideration criteria").

**Rejected alternatives:**
- Storing only world transforms with no local/parent-relative
  representation: rejected - breaks the basic "move a parent, children
  move with it" scene-graph guarantee every source treats as the entire
  point of a scene graph.
- Dirty-flag-based incremental propagation (Unity's model): rejected for
  this first cut - real, well-precedented optimization, but adds real
  complexity (a dirty-bit per entity, correct dirty-propagation to all
  descendants when an ancestor changes) with no current measured need;
  Aurore has zero scenes with a measured entity count to justify it yet
  (identical framing to M10 Question 4's job-system-parallel-iteration
  deferral).

## Question 3 - Serialization format

Priority-ordered sources: this project's own `vcpkg.json` (nlohmann-json
is **already a project dependency**, added for M5's shader-reflection
JSON parsing - `engine/shader_system/src/reflection_json.cpp` already
depends on and uses `nlohmann::json` in production code); nlohmann-json's
own official documentation (`json.hpp`, header-only, MIT-licensed,
already vcpkg-ported per ADR-0002's stated dependency strategy);
Godot's `.tscn` (human-readable, its own custom text format) and Unity's
`.unity`/`.prefab` (YAML) scene formats - both editor-facing engines
that deliberately chose *text*, not binary, for scene files
specifically so they diff/merge cleanly in version control (a
documented, explicit design goal in both engines' own docs/blog posts);
this project's own ADR-0002 (vcpkg manifest-mode dependency strategy -
already satisfied by nlohmann-json, no `FetchContent`/new dependency
needed either way).

**Finding:** Aurore already depends on and links `nlohmann-json` in
production code (M5). Adding a *second* serialization dependency (e.g. a
binary format library, or YAML) for scene files - when a fully capable,
already-vetted, already-linked JSON library sits one `#include` away -
would be exactly the kind of "adding a dependency where an existing one
already solves the problem" this project has consistently avoided (e.g.
M6/M9 reusing M4's `DeferredDeletionQueue` rather than inventing a new
lifetime mechanism per feature). JSON is also human-readable/diffable in
version control, matching Godot/Unity's explicit rationale for choosing
text-based scene formats over binary - directly useful for a project
whose own workflow (AGENTS.md Section 11) is Git-based with PR review.

**Decision: JSON via the already-present `nlohmann-json` dependency**,
no new dependency added. A hand-written schema (entities as a JSON
array, each with an array of `{"type": "...", "data": {...}}` component
entries) - not a generic reflection-driven auto-serializer (see Question
4). This is nonetheless an **asset/serialization format decision**
(AGENTS.md Section 7 explicitly names "changing an asset/serialization
format" as requiring human approval) precisely because it is the
engine's *first* one - there is no existing format to compare against,
but the category of decision is still gated regardless of how
uncontroversial the specific choice is, matching this project's
practice of gating "first of its kind" additions even when the
research strongly favors one answer (e.g. M8's compute-pipeline
addition, M9's depth-only render target addition were both "additive,
not really contested, but still gated because it's a new capability on
a gated system").

**Rejected alternatives:**
- A custom binary format: rejected - no measured performance need for
  scene files specifically (scene load is not a per-frame hot path),
  loses human-readability/diffability with no offsetting benefit at
  this project's current scale, and would require hand-writing a
  binary reader/writer this project doesn't need yet.
- YAML: rejected - would be a genuinely new dependency (no existing
  YAML library in this project's dependency graph) for a format whose
  only advantage over JSON (marginally friendlier hand-editing syntax)
  does not offset introducing an entirely new library when JSON is
  already present and sufficient.
- Vendoring a full serialization framework (e.g. a reflection-based
  library like `cereal` or `rapidjson`+schema-codegen): rejected as
  premature - see Question 4, this project is not yet building a
  reflection layer, so a serialization framework built around one is a
  poor fit and an unnecessary dependency.

## Question 4 - Component serialization mechanism (hand-written vs. reflection)

Priority-ordered sources: M10's spec.md non-goals ("Reflection / runtime
type introspection system - not needed for Phase 9's storage/query
mechanism... may become relevant for Phase 10's serialization or Phase
11's editor inspector" - this project's own prior deferral, explicitly
naming this exact question as the one to revisit here); EnTT's own
`snapshot`/`snapshot_loader` facility (an opt-in add-on requiring the
application to explicitly list which component types + provide
per-type (de)serialization, i.e. still hand-written per component, not
automatic reflection); this project's existing precedent of small,
explicit, hand-written per-type code over generic/generated machinery
(M6's `MaterialParams`/`MaterialInstance` hand-written struct, M8/M9's
`LightData`/`ShadowCascadeData` hand-written GPU-layout structs - no
codegen or reflection used anywhere in this codebase yet).

**Finding:** a full reflection system (compile-time or runtime type
introspection sufficient to auto-generate serialize/deserialize code
for arbitrary component structs) is a substantial, standalone body of
work - real projects that have one (Unreal's UPROPERTY/UHT, Unity's
managed-runtime reflection) either built it as a foundational, very
early architecture decision or generate it via a separate build-time
tool, neither of which fits retrofitting it onto this project's small,
already-shipped `Transform`/`MeshRenderer` components as a side effect
of "just wanting to save a scene file." M10 already explicitly deferred
this exact question here rather than deciding it during ECS work.

**Decision: hand-written per-component `to_json`/`from_json` free
functions** (one pair per component type, following nlohmann-json's own
documented ADL-based `to_json`/`from_json` customization-point
convention - no macro/codegen magic, each function is a small, explicit,
readable piece of code mirroring this project's existing style), plus a
small, explicit **component-type registry** (a compile-time list of
`(type name string, serialize fn, deserialize fn)` triples the `Scene`
save/load code iterates over - not a generic reflection system, just
enough indirection to let `Scene::save`/`Scene::load` iterate "every
registered component type" without a reflection layer). Adding a new
serializable component type in the future means writing its
`to_json`/`from_json` pair and adding one line to this registry -
proportional, explicit cost per component, matching this project's
existing per-type-code style rather than building infrastructure ahead
of a second, third, fourth use case.

**Rejected alternatives:**
- A generic reflection/introspection layer: rejected as premature -
  real future value (Phase 11's editor inspector will likely want *some*
  reflection eventually to auto-generate property-edit widgets), but
  building it now, for two initial component types, ahead of Editor's
  own concrete requirements, would be exactly the "speculative
  infrastructure ahead of a diagnosed need" pattern this project has
  consistently rejected (Phase 4b, M8 async compute, M10 job-system
  iteration). Revisit once Phase 11 has a concrete reflection
  requirement of its own - a serialization-only reflection layer built
  now might not even match what the editor inspector needs later.
- Macro-based semi-reflection (e.g. a `SERIALIZE_MEMBERS(a, b, c)` macro
  generating `to_json`/`from_json`): rejected for this first cut - a
  reasonable lighter-weight middle ground, but still more machinery than
  two initial component types justify; the hand-written-function
  approach can be replaced by such a macro later without changing the
  on-disk JSON schema at all (an implementation-detail change, not a
  format change), so deferring it costs nothing forward-compatibility-
  wise.

## Question 5 - Entity identity across save/load

Priority-ordered sources: EnTT's own `snapshot`/`snapshot_loader`
documentation (explicitly discusses two modes: loading into a *fresh*
registry preserving original entity indices/versions exactly, vs.
loading into an *existing* registry where indices must be remapped to
avoid colliding with already-live entities); this project's own M10
`Registry` design (index recycling means a saved entity index is only
meaningful relative to the specific `Registry` instance that produced
it, not a stable global identifier).

**Finding:** M10's `Entity` (index + generation) is an *in-process*
handle whose index is tied to one `Registry`'s specific recycling
history - it is not designed to be a stable, portable identifier
written to a file and expected to mean the same thing after the engine
restarts (a freshly-constructed `Registry` on load will recycle indices
from zero again, with no guarantee they line up with the indices a
previous run happened to assign). Persisting raw `Entity::index`/
`generation` values and expecting them to remain valid/meaningful after
a full save/reload round-trip would be fragile and is not how any
researched engine's own serialization layer works (EnTT's docs
explicitly warn about exactly this).

**Decision:** scene files persist entities as a **file-local sequential
ID** (a plain `std::uint32_t` counter starting at 0, assigned once per
entity in save order, used only to express `Parent` references *within
that same file* - e.g. `{"parent_ref": 3}` meaning "the entity at index
3 in this file's entity array"). On load, `Scene::load` creates brand
new `Entity` handles via the live `Registry::create()` (whatever
indices/generations that `Registry` happens to assign) and remaps every
`parent_ref` file-local ID to the corresponding newly-created `Entity`
before calling `set_parent`. This is exactly EnTT's own "load into an
existing/fresh registry with remapping" pattern, applied without
vendoring EnTT itself (consistent with M10's build-from-scratch
decision) - the remapping step is a single pass over a `std::vector
<Entity>` indexed by file-local ID, not a design that needs to be
revisited later.

**Rejected alternative:** persisting and attempting to directly reuse
`Entity::index`/`generation` values across a save/load round-trip -
rejected as fragile per the finding above, and unnecessary complexity
compared to the simple remapping approach every researched prior-art
serialization layer already uses.

## Question 6 - Scene ownership model (single scene vs. multiple)

**Finding:** Phase 11 (Editor) is the concrete next consumer, and no
requirement anywhere in this project's roadmap/spec history calls for
multiple simultaneously-loaded scenes, scene streaming, or additive
scene composition (all real features in shipping engines, but none
diagnosed as needed for Aurore's next 2-3 milestones - the same
"measure/need before building" framing this research applies
repeatedly above). A `Scene` object wrapping exactly one `ecs::Registry`
plus `save(path)`/`load(path)` methods is sufficient for Phase 10's
scope and for Phase 11's "create/edit/save a scene" vertical-slice goal
(`ROADMAP.md`'s vertical-slice list, item 4).

**Decision:** `Scene` owns exactly one `ecs::Registry` for this
milestone. Multiple/additive/streamed scenes are an explicit non-goal
(see spec.md), revisitable once a concrete milestone (a future Editor
or Phase-12-Asset-Pipeline requirement) needs it.

## Prior art referenced

- This project's own M10 `.specify/specs/0010-ecs/` spec/plan/research
  - the `Registry`/`SparseSet<T>`/`Entity` design this milestone builds
  directly on top of, and the exact open question ("Parent/hierarchy
  component... deferred to Phase 10") this research resolves.
- skypjack/entt, `docs/md/entity.md` "hierarchies" section and the
  `snapshot`/`snapshot_loader` documentation - hierarchy-as-component
  precedent and entity-remapping-on-load precedent.
- bevyengine/bevy's `Parent`/`Children` component pair documentation -
  closest prior art for a sparse-set-adjacent ECS's hierarchy
  representation.
- Unity's `Transform`/`localPosition` vs. `position` documented split,
  and Godot's `Node3D` local/global transform caching - local-vs-world
  transform precedent.
- Godot's `.tscn` format rationale and Unity's YAML scene-format
  choice (both documented as deliberately text-based for VCS-
  friendliness) - serialization-format-as-text precedent.
- This project's own ADR-0002 (vcpkg manifest-mode dependency strategy)
  and `ROADMAP.md`'s Phase 4/4b, Phase 8/8b splitting precedent, and
  M8's async-compute-rejection/M10's job-system-iteration-deferral
  reasoning - all cited above for the "measure before building
  speculative infrastructure" pattern applied to Questions 2, 4, and 6.
