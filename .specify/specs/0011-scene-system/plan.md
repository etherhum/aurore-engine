# Plan: 0011 - Scene System (Phase 10: serialization, scene graph, save/load)

Status: APPROVED (2026-09-11). All three architecture decisions
confirmed by the human. Module layout/data layout apply as written.

**Read `research.md` and `spec.md` first** - this plan implements
research.md's recommendations: `Parent`+`Children` hierarchy (Question
1), local `Transform`/computed `WorldTransform` split with unconditional
per-frame recomputation (Question 2), JSON via the existing
`nlohmann-json` dependency (Question 3), hand-written per-component
`to_json`/`from_json` + an explicit registry (Question 4), file-local
sequential entity IDs with remap-on-load (Question 5), and a single
`Scene` owning a single `Registry` (Question 6).

## Architecture approval gate (pending)

Three independent confirmations are required before implementation
begins, all spelled out in spec.md's "Architecture decisions requiring
human approval" section:

1. **Serialization format:** JSON via the already-present
   `nlohmann-json` dependency, hand-written schema, no new dependency.
2. **Hierarchy representation:** `Parent(Entity)` + `Children
   (std::vector<Entity>)` component pair, centrally maintained by
   `Scene::set_parent`/`clear_parent`.
3. **Component serialization mechanism:** hand-written per-component
   `to_json`/`from_json` functions + an explicit component-type
   registry, not a reflection/introspection system.

Until all three are confirmed, only spec/plan/research authoring may
proceed - no code.

## Module layout

**New `engine/scene/` module** (mirrors `engine/ecs/`'s M10 module-
layout precedent: a focused module of a handful of headers + a small
amount of implementation, unit-tested). Depends on `aurore_ecs` (for
`Entity`/`Registry`/`View`) and `aurore_core` (for `Mat4`/`Vec3`), plus
`nlohmann_json` (already a vcpkg dependency, see M5's
`engine/shader_system` for the existing `target_link_libraries`
precedent). **No dependency on `engine/rhi`/`engine/render_graph`**,
mirroring M10's R6 exactly - `engine/scene` is pure CPU-side logic plus
file I/O.

Contents:
- `engine/scene/include/aurore/scene/hierarchy_components.hpp` -
  `Parent` (`ecs::Entity parent`) and `Children`
  (`std::vector<ecs::Entity> children`) component structs. Plain data,
  no behavior - `Scene` owns the invariant-maintenance logic (below),
  not the components themselves (mirrors M10's `Transform`/
  `MeshRenderer` being plain data with no self-contained logic).
- `engine/scene/include/aurore/scene/world_transform.hpp` -
  `WorldTransform` component (`core::Mat4 matrix`) and a free function
  `propagate_world_transforms(ecs::Registry&)` (the transform-
  propagation system, R2): finds root entities (those with a
  `Transform` but no `Parent` - via `registry.view<Transform>()` filtered
  by `!registry.has<Parent>(e)`), then depth-first walks each root's
  `Children`, composing `parent_world * child_local` (`glm`'s `mat4`
  multiplication, matching this project's existing `core::Mat4`
  column-major/GLSL-compatible convention) and writing/overwriting each
  visited entity's `WorldTransform` via `registry.emplace<WorldTransform>`
  (overwrite semantics, matching `SparseSet<T>::emplace`'s existing
  "re-emplace overwrites in place" behavior from M10 T004).
- `engine/scene/include/aurore/scene/scene.hpp` +
  `engine/scene/src/scene.cpp` - the `Scene` class: owns one
  `ecs::Registry`; `set_parent(Entity child, Entity parent)` (removes
  `child` from its old parent's `Children` if any, appends to the new
  parent's `Children`, emplaces/overwrites `child`'s `Parent`) and
  `clear_parent(Entity child)` (the inverse - removes from the current
  parent's `Children`, removes `child`'s `Parent` component, making it a
  root); `save(const std::filesystem::path&)` and
  `load(const std::filesystem::path&)`.
- `engine/scene/include/aurore/scene/component_serialization.hpp` +
  `.cpp` - hand-written `to_json`/`from_json` free functions for
  `Transform` (position/rotation-quaternion/scale as JSON number
  arrays), and the explicit component-type registry `save`/`load`
  iterate over (a `std::vector` of `{name, save_fn, load_fn}` entries -
  `save_fn`/`load_fn` are small `std::function`-typed adapters closing
  over `nlohmann::json`, not a template-metaprogramming reflection
  layer). `Parent`/`Children`/`WorldTransform` are **not** independently
  registered here - the scene file's hierarchy is expressed structurally
  (see "Data layout" below), not as a serialized `Parent`/`Children`
  component pair, since a file-local parent *reference* (an integer
  index into the file's own entity array) is a cleaner on-disk
  representation than serializing `ecs::Entity` handles directly
  (research.md Question 5 - `ecs::Entity` values are not stable across
  a save/load round-trip and must never appear literally in the file).

## Data layout

```cpp
// engine/scene/include/aurore/scene/hierarchy_components.hpp
struct Parent {
    ecs::Entity parent;
};
struct Children {
    std::vector<ecs::Entity> children;
};

// engine/scene/include/aurore/scene/world_transform.hpp
struct WorldTransform {
    core::Mat4 matrix{1.0F}; // identity by default
};
void propagate_world_transforms(ecs::Registry& registry);
```

JSON schema (hand-written, versioned via a top-level `"version"` field
for forward honesty even though no migration logic exists yet - R9/
spec.md's "known, accepted gap" framing):

```json
{
  "version": 1,
  "entities": [
    {
      "id": 0,
      "parent_ref": null,
      "components": {
        "Transform": {
          "position": [0.0, 0.0, 0.0],
          "rotation": [1.0, 0.0, 0.0, 0.0],
          "scale": [1.0, 1.0, 1.0]
        }
      }
    },
    {
      "id": 1,
      "parent_ref": 0,
      "components": {
        "Transform": { "...": "..." }
      }
    }
  ]
}
```

`"id"` is the file-local sequential ID (research.md Question 5) -
assigned in save order (0, 1, 2, ...), used only within this file.
`"parent_ref"` is either `null` (root entity) or another entity's
file-local `"id"` in the same file. `"components"` is an object keyed
by component-type name (matching the component-type registry's `name`
field), one entry per component this entity has *that is registered
for serialization* (`MeshRenderer` is deliberately absent from the
registry per spec.md's "Open questions" - an entity having a
`MeshRenderer` at save time simply produces no `"MeshRenderer"` key on
load-back, a known, documented gap, not a crash/data-loss surprise).

`Scene::save` algorithm: assign file-local IDs to every entity in the
registry (a single pass building an `Entity -> uint32_t` map, in
whatever order `Registry`'s internal iteration happens to visit them -
order is not semantically meaningful, only referenced-by-id ever
matters); for each entity, look up its `Parent` (if any) and translate
it to the parent's file-local ID; for each registered component type,
if the entity `has<T>()`, call that type's `save_fn` and insert the
result under `"components"`.

`Scene::load` algorithm: parse the JSON, first pass creates one fresh
`Entity` via `registry.create()` per array entry, building a
`std::vector<Entity>` indexed by file-local ID (position in the JSON
array's `"id"` field, not assumed contiguous but validated to be so -
a malformed/non-contiguous `"id"` sequence is a load error, not silently
tolerated); second pass re-walks the array, for each entity calling
each present component's `load_fn` to `emplace<T>` it, and if
`"parent_ref"` is non-null, calling `scene.set_parent(child, parents
[parent_ref])` (looked up via the same file-local-ID vector) - this
two-pass structure is required because a child's `parent_ref` may point
to an entity later in the array (this schema does not require parents
to be written before children, keeping `save`'s entity-ordering
unconstrained).

## System integration (conceptual)

Per-frame usage (a sample's render loop): call
`propagate_world_transforms(scene.registry())` once at the start of the
frame (before the render-sync step queries `WorldTransform` alongside
`MeshRenderer` to build each draw's model matrix) - mirrors M10's
"ordinary function, not a new engine abstraction" framing for its own
render-sync step exactly. No render-graph pass, no RHI type, no new
engine-wide "systems" scheduling abstraction is introduced - this is a
single explicit function call in the sample's existing per-frame
lambda, the same shape M10's `pbr_demo` migration already established
for its render-sync loop.

## Testing strategy

GPU-independent unit tests (CI-runnable, per M9/M10 R8 precedent):
- **Hierarchy consistency (R1, R8):** `set_parent`/`clear_parent`
  interleaved across several entities; assert `Parent`/`Children` stay
  mutually consistent (a child in a parent's `Children` list always has
  that `Parent`, and vice versa) after each operation, including
  re-parenting (moving a child from one parent to another) and
  clearing a parent (child becomes root, removed from the old parent's
  `Children`).
- **World-transform propagation correctness (R2, R8):** construct a
  2-3 level hierarchy with distinct, non-identity local `Transform`
  values at each level (e.g. root translated, child additionally
  rotated, grandchild additionally scaled); call
  `propagate_world_transforms`; assert each level's `WorldTransform`
  equals the expected composed matrix (computed independently via plain
  `glm` calls in the test, not by re-deriving the same code path under
  test).
- **Save/load round-trip (R6, R8):** build a small scene (a handful of
  entities, at least one 2-level parent/child relationship, `Transform`
  values that are not all-default/all-identity so a bug that silently
  drops or zeroes data would be caught), `save()` to a temp file
  (`std::filesystem::temp_directory_path()`, mirrors M5's
  `test_hot_reload_watcher.cpp`'s existing temp-file test precedent),
  `load()` into a *fresh* `Scene`/`Registry`, and assert the loaded
  scene's entity count, each entity's `Transform` values, and the
  hierarchy shape (which loaded entity is whose parent, by comparing
  local structure - not raw `Entity` values, which are expected to
  differ between the two `Registry` instances per research.md Question
  5) match the original.
- **Malformed-file handling:** a `"parent_ref"` pointing to a
  non-existent file-local ID, or non-contiguous `"id"` values, produce a
  clear load error (an exception or a documented error return - mirrors
  this project's existing `AURORE_LOG_FATAL` + `throw` pattern used by
  every sample's file-loading helpers), not undefined behavior/a silent
  partial load.

## System integration risk / open watch-items during implementation

- **Do not let `engine/scene` grow a dependency on `engine/rhi`/
  `engine/render_graph`** - mirrors M10's R6 exactly; `WorldTransform`
  is a plain `core::Mat4`, consumed by a sample's own render-sync step
  exactly the way M10's `MeshRenderer` fields are, not by anything
  inside `engine/scene` itself.
- **Do not let R7's sample proof quietly turn into a `MeshRenderer`-
  serialization feature** - spec.md's "Open questions" already settled
  this (deliberately out of scope); if implementation finds itself
  needing to serialize `MeshRenderer` to make the sample "feel
  complete," stop and treat that as a scope-creep signal (AGENTS.md
  Section 9), not a convenient opportunity - the sample proof only needs
  a `Transform`-only hierarchy to satisfy R6/R7.
- **Scope discipline:** no editor UI, no asset-UUID system, no
  scene-file versioning/migration, no dirty-flag transform propagation,
  no reflection system - all explicit non-goals in spec.md; treat any
  of these feeling "easy to just add while I'm in here" as a
  scope-creep signal, not an opportunity (AGENTS.md Section 9).

## Task breakdown

See `tasks.md`.
