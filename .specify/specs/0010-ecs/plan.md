# Plan: 0010 - ECS (Phase 9: entity/component architecture)

Status: APPROVED (2026-09-10). Both architecture decisions below
confirmed by the human. Module layout/data layout sections apply as
written (from-scratch, not vendored).

**Read `research.md` and `spec.md` first** - this plan implements
research.md's recommendations, all confirmed: sparse-set-per-component
storage (Question 1), build from scratch rather than vendoring EnTT
(Question 2), no RHI/render-graph changes (Question 3), single-threaded
iteration (Question 4), and no serialization (Question 5).

## Architecture approval gate (resolved)

Two independent confirmations were required before implementation,
both spelled out in spec.md's "Architecture decision requiring human
approval" section - **both confirmed by the human on 2026-09-10:**

1. **Storage model:** **CONFIRMED: sparse-set-per-component** (not
   archetype/table). This is a foundational choice for a brand-new
   engine-wide subsystem that Scene (Phase 10), Editor (Phase 11),
   Physics (Phase 13), and Animation (Phase 14) will all be built
   directly on top of.
2. **Build from scratch vs. vendor an existing ECS library (EnTT or
   similar)** - a new-major-dependency decision (AGENTS.md Section 7).
   **CONFIRMED: build from scratch.** The remainder of this plan
   (module layout, data layout, testing strategy) applies as written.

## Module layout

**New `engine/ecs/` module** (mirrors `engine/shadows/`'s M9 precedent:
a focused module of a handful of headers + a small amount of
implementation, unit-tested, no dependency on `engine/rhi`/
`engine/render_graph` per spec.md R6).

Contents:
- `engine/ecs/include/aurore/ecs/entity.hpp` - `Entity` handle type
  (packed index + generation, mirrors this project's existing
  handle-type conventions such as `ImageHandle`/`GraphImageHandle` in
  `engine/rhi`/`engine/render_graph` - a strongly-typed, small,
  trivially-copyable value, not a raw integer), plus the `kNullEntity`
  sentinel and comparison operators.
- `engine/ecs/include/aurore/ecs/sparse_set.hpp` - the generic
  `SparseSet<T>` pool: a paged sparse array (entity index -> dense-array
  position, paged per research.md's paging discussion to avoid
  allocating an array sized to the largest entity index ever created)
  plus a packed dense array of `T` instances, with `emplace`, `erase`
  (swap-and-pop against the dense array, updating the sparse entry of
  the swapped element), `contains`, `get`, and iteration support.
  This is the one piece of genuinely nontrivial data-structure code in
  this module - budget real implementation/testing time here (mirrors
  M9's own "this is genuinely new, budget real investigation time" risk
  callout for its RHI addition).
- `engine/ecs/include/aurore/ecs/registry.hpp` - `Registry`: owns
  entity creation/destruction/recycling (a free-list of recycled
  indices + generation bump on reuse, per R1) and one `SparseSet<T>`
  per registered component type (type-erased storage keyed by
  `std::type_index`/a compile-time type id, mirrors EnTT's own
  `basic_registry` shape conceptually without vendoring its code).
  Exposes `create()`, `destroy(Entity)`, `emplace<T>(Entity, T&&)`,
  `remove<T>(Entity)`, `has<T>(Entity)`, `get<T>(Entity)`, and
  `view<Ts...>()` (R4).
- `engine/ecs/include/aurore/ecs/view.hpp` - the query/`View<Ts...>`
  type: on construction, picks the smallest of the requested
  component pools (fewest entries) to drive iteration, testing
  membership in the others per entity (research.md Question 1's
  chosen, ungrouped iteration strategy) - `begin()`/`end()` produce an
  iterator yielding `(Entity, T1&, T2&, ...)` tuples.
- `engine/ecs/include/aurore/ecs/components.hpp` - the first real
  component types (R7): `Transform` (`glm::vec3 position`,
  `glm::quat rotation`, `glm::vec3 scale`) and `MeshRenderer` (a mesh
  reference + `aurore::materials::MaterialInstance` handle - reusing
  M6's existing type unmodified, per R6).
- `engine/ecs/src/` - any non-header-only implementation (e.g. the
  paged sparse-array allocation logic), mirrors this project's existing
  modules' `include/`+`src/` split.

## Data layout

```cpp
// engine/ecs/include/aurore/ecs/entity.hpp
struct Entity {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    friend bool operator==(Entity, Entity) = default;
};
inline constexpr Entity kNullEntity{0xFFFFFFFFu, 0};
```

`Registry` internals (conceptual, not final):
```cpp
struct EntityRecord {
    std::uint32_t generation = 0;
    bool alive = false;
};
std::vector<EntityRecord> entities_;       // indexed by Entity::index
std::vector<std::uint32_t> free_indices_;  // recycled indices (LIFO)
```

`SparseSet<T>` internals (conceptual, standard paged-sparse-set shape
per research.md Question 1's cited sources):
```cpp
template <typename T>
class SparseSet {
    std::vector<std::vector<std::uint32_t>> sparse_pages_; // entity index -> dense position, paged
    std::vector<std::uint32_t> dense_entities_;             // dense position -> entity index
    std::vector<T> dense_components_;                       // dense position -> component, aligned with dense_entities_
    // emplace/erase/contains/get, swap-and-pop on erase
};
```

`Transform`/`MeshRenderer` are plain structs (no GPU-layout
`static_assert` requirements - unlike `LightData`/`ShadowCascadeData`,
these are never uploaded to a GPU buffer directly; a system reads them
each frame to populate the existing per-draw push-constant/uniform
data samples already construct).

## System integration (conceptual, no new render-graph capability)

A per-frame "render sync" step (a plain function, not a new engine
abstraction) queries `registry.view<Transform, MeshRenderer>()` and, for
each matching entity, does exactly what the target sample's `main()`
loop already does per hardcoded object today: compute a model matrix
from `Transform`, look up the `MeshRenderer`'s `MaterialInstance`, and
issue the same draw call / push-constant upload the sample already
performs. This is a **replacement of the sample's data source** (an
ECS query instead of a hand-rolled `std::vector<SphereInstance>` or
similar), not a change to the render graph, the draw-call mechanism, or
any RHI type - directly upholds spec.md R6.

## Testing strategy

GPU-independent unit tests (CI-runnable, per KI-0001/M9 R8 precedent):
- **Entity lifecycle (R1, R8):** create N entities, destroy some,
  create more (verifying index recycling with incremented generation),
  assert a handle captured before destruction is detected as stale
  (e.g. a `registry.valid(Entity)` check returns false, or `get<T>`
  asserts/returns an empty optional rather than silently returning
  wrong data) after its index is recycled into a new entity.
- **Component attach/detach (R3, R8):** attach component `A` to
  entities `{1, 2, 3}` and component `B` to `{2, 3, 4}` in an
  interleaved order; verify each pool's dense array only ever contains
  exactly the entities that currently have that component, and that
  detaching one entity's component `A` does not perturb pool `B` at
  all (the "touches only its own pool" property, R3) - inspect pool
  size/contents directly rather than only testing through the public
  `has<T>()` API, to catch an implementation that accidentally
  couples pools.
- **Query/View correctness (R4, R8):** construct entities with several
  overlapping and non-overlapping component combinations
  (`{A}`, `{A, B}`, `{B, C}`, `{A, B, C}`); verify `view<A, B>()`
  yields exactly the entities that have both `A` and `B`
  (`{2, 3}`-shaped assertions against a known fixture), for at least a
  2-component and a 3-component query.
- **Sparse-set paging edge cases:** an entity index far larger than any
  previously seen index (post-recycling or explicit) does not force an
  unreasonably large allocation (paged sparse array behaves correctly
  at page boundaries).

No GPU-dependent/manual-validation step is strictly required for the
storage/query mechanism itself (unlike M7-M9's shader/BRDF work) - R7's
sample migration is the one item needing a real-hardware run +
before/after screenshot comparison (visual regression check against the
pre-ECS baseline), tracked as its own task.

## Risks / open watch-items during implementation

- **The build-vs-vendor and storage-model gates are both unresolved as
  of this plan's authoring** - this is the dominant risk; no
  implementation task should start before both are confirmed (see
  "Architecture approval gate" above).
- **Entity generation-counter width/wraparound:** a `std::uint32_t`
  generation counter is effectively unbounded for any plausible entity
  churn this engine will see in its lifetime, but the wraparound
  behavior (generation overflow silently making a very-long-lived,
  many-times-recycled index's stale-handle detection incorrect) should
  be a documented, accepted limitation (mirrors `kMaxLights`/
  `kCascadeCount`'s "honestly-documented provisional constant"
  precedent from M8/M9), not silently ignored.
- **Type-erased component storage mechanism:** the `Registry`'s
  per-component-type pool lookup (mapping a compile-time type to its
  runtime `SparseSet<T>`) needs a correct, collision-free type-id
  scheme (e.g. `std::type_index`, or an internal auto-incrementing
  per-type id via a template static counter) - a real, well-precedented
  but easy-to-get-subtly-wrong piece of code (every researched ECS
  solves this; do not under-budget it as "trivial").
- **R7's sample migration risk:** modifying an existing sample
  (`pbr_demo` recommended, see spec.md's "Open questions") to source its
  scene content from the ECS must not regress its existing visual
  output or introduce Vulkan validation warnings - budget a real
  before/after screenshot comparison, not just "it compiles."
- **Scope discipline:** this plan must not accidentally grow into scene
  hierarchy, serialization, or job-system-parallel iteration during
  implementation (all explicit non-goals/open questions in spec.md) -
  if any of those seem "easy to just add while I'm in here," stop and
  treat it as a scope-creep signal, not a convenient opportunity
  (AGENTS.md Section 9).

## Task breakdown

See `tasks.md`.

