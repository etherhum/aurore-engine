# Research: 0010 - ECS (M10?, Phase 9: entity/component architecture)

Scope reminder: Phase 9 per `ROADMAP.md` is explicitly "architecture
choice researched & ADR'd before coding." This research therefore covers
storage-model choice, build-vs-vendor, engine integration shape, and
threading - all four are treated as open architectural questions, not
assumed. Per `ROADMAP.md`'s dependency spine, ECS/Scene/Editor "branch
off once there is a working render loop + scene representation" - that
render loop now exists (M2-M9); this is the first Phase-9+ milestone.

## Question 1 - Storage model: archetype/table vs. sparse-set-per-component
vs. naive array-of-structs

Priority-ordered sources consulted: EnTT's own design-decisions
documentation (`docs/md/entity.md`, GitHub wiki "Entity Component
System" page - official docs of the reference sparse-set
implementation, actively maintained, C++20/23, by skypjack); Flecs'
official FAQ (`docs/FAQ.md`) and Sander Mertens' "Building an ECS:
Storage in Pictures" (2024, Medium, Flecs' own author - official-adjacent
engineering write-up on the reference archetype/table implementation);
the community-maintained `SanderMertens/ecs-faq` (cross-checked
terminology reference, cites both camps neutrally); Michele Caini
(EnTT's author)'s "ECS back and forth" blog series (2019, technical
analysis of sparse-set tradeoffs, self-consistent with EnTT's own
implementation - credible community/author analysis, not just marketing);
Olsson & Assarsson-style precedent already accepted in this project
(M8 research.md) for how Aurore treats "which technique dominates for
our concrete near-term needs" questions - the same evaluation shape is
applied here.

**Finding:**
- **Archetype/table storage** (Flecs, Unity DOTS, Bevy, Unreal Mass):
  entities with an identical component set are stored together in one
  table, one contiguous array ("column") per component type. Iterating
  a query touching N tables costs zero per-entity branching once inside
  a table (straight pointer-advance loops) - the best possible
  cache/SIMD behavior for queries whose result set doesn't fragment
  across many small tables. The cost: adding/removing a single
  component moves the entire entity's row to a different table (a
  memcpy of every one of that entity's components), and a table graph
  must be maintained to avoid repeated type-lookup cost on
  add/remove (Flecs' own documented mitigation). Degrades if an
  application creates many small, rarely-reused archetypes ("archetype
  fragmentation" - explicitly named as a known failure mode in the
  `ecs-faq`).
- **Sparse-set-per-component storage** (EnTT, Shipyard): one sparse set
  (dense packed array + sparse indirection array) per component type,
  entity has no single fixed "row" - it is independently present or
  absent in each component's own sparse set. Add/remove of a single
  component is O(1) and touches only that component's own sparse set
  (much cheaper than an archetype move). Multi-component iteration
  either walks the smallest involved sparse set and tests membership in
  the others (EnTT's default `view`, no setup cost, O(1) creation/
  destruction) or, for genuinely hot paths, EnTT's opt-in "groups"
  feature reorders sparse sets so their packed arrays are aligned like
  an archetype table for the specific combination requested (this is
  literally sparse sets converging toward the archetype model on
  demand, per Caini's own write-up, at the cost that a component can
  only belong to one owning group).
- **Naive array-of-structs / "GameObject with virtual components"**:
  the classic OOP-inheritance or `std::vector<GameObject>` model with
  no per-component contiguity guarantee at all. Every source treats
  this as strictly dominated for iteration-heavy workloads (the entire
  motivation for ECS existing as a pattern) - not seriously considered
  by any modern engine cited above. Included here only to confirm it is
  correctly excluded, not out of genuine consideration.

**Aurore's actual near-term profile, assessed honestly against the above
(not a AAA-scale ECS benchmark comparison):** a portfolio engine
targeting one editor and eventually one shippable game. Concretely: no
existing content pipeline generates thousands of wildly heterogeneous
archetypes; M7-M9's samples show a handful of conceptually similar game
object shapes (mesh + transform + material, light + transform, camera).
There is no diagnosed hot path today requiring either model's absolute
best-case iteration throughput - this is, like M8's forward-vs-deferred
question and Phase 4b's streaming deferral, a question to be answered
by what serves the next 2-3 real milestones (Scene System, Editor,
Physics, a first playable slice), not by which technique wins an
unrelated synthetic benchmark.

Archetype storage's single biggest ergonomic win - zero-cost, branch-free
iteration over an arbitrary combination of dense components - matters
most in large, many-tables-but-stable-shape simulations (Unity DOTS'
job-heavy massive-entity-count target). Its single biggest ergonomic
cost - archetype moves on every add/remove-component call - matters most
during interactive editing, exactly the workflow Phase 11 (Editor) will
center on (an artist/designer adding/removing components on a selected
entity via an inspector panel, repeatedly, during a live editing
session). Sparse-set storage's O(1), single-sparse-set-touching
add/remove is a better match for that anticipated editor-driven usage
pattern, and its simpler mental model (no table graph, no archetype
migration code) is also a better match for a from-scratch, "build it
ourselves, understand it" first ECS implementation (mirrors this
project's render graph v0 and job system v0: start with the simpler
model that is easy to reason about end-to-end, revisit only if a
concrete, measured need for archetype-level iteration throughput
appears - same "measure before optimizing" precedent as Phase 4b and
M8's async-compute rejection).

**Decision: sparse-set-per-component storage** (EnTT-shaped model:
one packed, cache-friendly array per component type + a per-entity
existence check via sparse indirection), with no "grouping"/archetype-
alignment optimization in the first cut (a `View`-equivalent that walks
the smallest set and tests membership is sufficient - simple, O(1) to
construct, adequate for the entity counts this engine will plausibly
reach in the next several milestones). This is not a rejection of
archetypes on technical merit generally - it is a fit judgment for this
project's concrete near-term workload (editor-driven add/remove churn
over raw iteration throughput at massive entity counts) that can be
revisited (see "Future reconsideration criteria" in spec.md/ADR).

**Rejected alternatives:**
- Archetype/table storage: rejected for now - real, well-documented
  technique, not rejected on correctness/performance-in-the-abstract
  grounds, but its core strength (zero-branch dense iteration across
  many entities) doesn't address a diagnosed Aurore need yet, while its
  core cost (archetype migration on component add/remove) directly
  conflicts with the anticipated Editor (Phase 11) usage pattern. See
  "Future reconsideration criteria."
- Naive array-of-structs / OOP inheritance model: rejected outright,
  dominated on every axis relevant to this project (cache behavior,
  composition over inheritance, matches neither this project's existing
  data-oriented conventions - RHI/render-graph/lighting/shadows modules
  are all POD-struct/data-oriented already - nor any researched source's
  recommendation).

## Question 2 - Build from scratch vs. vendor an existing ECS library
(e.g. EnTT)

This is explicitly flagged (per the task brief and AGENTS.md Section 7)
as a "major new dependency" decision requiring human approval - this
research presents the tradeoff, it does not decide it unilaterally.

**Case for vendoring EnTT** (or a similarly-shaped library):
- EnTT is a mature, extensively battle-tested (shipped in real games and
  engines), permissively licensed (MIT), single-repository, primarily
  header-based C++20/23 library with no build-system integration cost
  beyond a `vcpkg.json` entry (it is an existing vcpkg port - fits
  ADR-0002's stated dependency strategy exactly, no `FetchContent`
  special-casing needed, and is fully compatible with this project's
  targeted C++ standard, ADR-0001).
- Avoids re-deriving a large amount of subtle, easy-to-get-wrong code:
  correct sparse-set paging, entity versioning/recycling (stale-handle
  detection), iterator invalidation rules under concurrent modification,
  `view`/`group` construction. Every one of these is a real correctness
  hazard this project would otherwise have to design, implement, and
  test from zero.
- EnTT's design docs (Question 1's sources) show it was built exactly
  for the "type-less and bitset-free," "pay only for what you use," "no
  central registration required" philosophy - a good conceptual fit,
  not just a performance-oriented choice.

**Case for building from scratch** (matching this project's stated
ethos - the render graph, RHI, and job system v0 were all built
in-house specifically to understand and control them, per every prior
milestone's spec/plan):
- A hand-rolled ECS, scoped to Aurore's actual near-term needs (sparse
  set per component, simple `View`, entity handle with generation
  counter for stale-handle detection), is a bounded, well-understood
  amount of code (order of a few hundred to ~1500 lines for the core -
  smaller in scope than M9's shadow-mapping RHI addition) - this project
  has already built comparably-scoped systems from scratch (job system
  v0, render graph v0, the M3 bindless descriptor model) rather than
  vendoring an existing solution, and has explicitly valued "understand
  it" over "fastest path to a feature" in its priority order
  (Constitution Section 2: architectural quality > code quality >
  maintainability > ... > development speed, explicitly last).
- A from-scratch ECS can be shaped exactly around this project's actual
  integration points (M6's `MaterialInstance`/slot-allocator pattern,
  the render graph's resource-handle conventions, `glm`-based
  `Transform`) from day one, rather than adapting Aurore's conventions
  to EnTT's (e.g. EnTT's `entt::entity`/`entt::regist.hpp registry`
  terminology and API shape, `entt::organizer` scheduling model, its own
  signal/event system that this project has no current use for and
  would otherwise carry as unused surface area).
- EnTT is a large library once its full feature set is considered
  (RTTI, reflection, resource cache, process scheduler, service
  locator, meta system) even though the ECS core alone can be
  included standalone (`entity/registry.hpp`) - there is a real
  (if manageable) risk of "creeping" into using more of EnTT's surface
  area than intended over time, a maintainability/architecture-clarity
  cost this project has previously avoided (e.g. rejecting
  `VK_EXT_descriptor_heap` in M3 partly on unnecessary-complexity
  grounds).

**Assessment (recommendation, not a unilateral decision):** both paths
are legitimate and this project's own precedent could support either -
unlike Question 1 (where the tradeoff clearly favors one answer for
Aurore's concrete near-term profile), this question is closer, and the
"build it ourselves" ethos is a genuine, repeatedly-applied project
value, not just a hypothetical option. The research architect's leaning
is toward **building a minimal, scoped, EnTT-inspired sparse-set ECS
from scratch** (same rationale as job system v0/render graph v0: a
first ECS's core surface - entity handles, sparse-set component pools,
a `View`-equivalent, deferred destruction consistent with M4's
`DeferredDeletionQueue` precedent - is bounded, well-precedented in the
literature (Question 1's sources document the exact data structure to
build), and keeps the engine's dependency graph and mental model fully
in this project's own control for a system this central to everything
built on top of it (Scene, Editor, Physics, Animation all sit directly
on the ECS). But given AGENTS.md Section 7 explicitly gates "adding a
major new dependency," **this must be confirmed by the human before
tasks.md is written** - see spec.md's "Architecture decision requiring
human approval."

**Rejected alternative (if vendoring is rejected) - a full archetype
implementation from scratch:** rejected regardless of the build-vs-
vendor outcome, since Question 1 already settles on sparse-set storage
independent of this question.

## Question 3 - Integration with existing render graph / RHI / materials
/ lighting / shadows systems

No new RHI/render-graph public API is required by the ECS itself - this
is a **CPU-side, GPU-agnostic** system (mirrors `engine/shadows/`'s
"pure C++ math, no rendering logic itself" framing from M9's plan.md).
Conceptual integration sketch (not implementation detail - full design
belongs in plan.md and a later Phase 10/11 spec once Scene/Editor exist):

- An **entity** is an opaque handle (index + generation, EnTT-precedent
  stale-handle detection). It owns no data directly.
- **Components** are plain data structs attached to entities:
  `Transform` (position/rotation/scale, `glm`-backed per this project's
  post-M3 `glm` adoption), `MeshRenderer` (a mesh reference + a
  `MaterialInstance` handle - M6's existing slot-allocator-backed type,
  unchanged), `PointLight`/`DirectionalLight` (mirrors M8's `LightData`
  fields), and so on. The ECS module does **not** own `MaterialInstance`,
  mesh data, or GPU resources - those remain owned exactly where M3/M6/
  M7/M8/M9 already put them (the render graph, `Device`, the materials
  module); a component merely *references* them by handle, the same
  ownership shape M6 already established for materials referenced by
  draw calls.
- A **system** (an ordinary function, not a new abstraction) queries
  the ECS each frame (e.g. "all entities with `Transform` + `MeshRenderer`")
  and produces the same kind of per-draw data samples already assemble
  by hand today (M7/M8/M9's samples hardcode this in C++ - the ECS
  replaces that hardcoding with a query, not a new rendering path). This
  keeps Phase 9 strictly additive to the render graph: the render graph
  continues to know nothing about entities/components, exactly as it
  knows nothing about materials or lights today (M6/M8 already pass
  plain data/handles into render-graph passes).
- No serialization concern in Phase 9 (see Question 5/spec.md non-goals).

## Question 4 - Threading / job-system interaction

Priority-ordered sources: this project's own M1 job-system-v0 decision
record (`PROJECT_STATUS.md`'s "Active architectural decisions": "job
system v0 = thread pool," adopted specifically to avoid speculative
complexity ahead of a measured need); Flecs' own documentation
(multithreaded query execution exists but is opt-in, table-granularity
parallelism); EnTT's own position (the library itself is
single-threaded by design - `view`/`group` iteration has no built-in
job-system integration, deliberately left to the application, per
EnTT's own docs framing "pay only for what you use").

**Finding:** neither researched ECS makes parallel iteration mandatory
or foundational to the storage model - it is layered on top, and only
matters once profiling shows single-threaded system iteration is an
actual bottleneck. Aurore has zero entities in production today (Phase
9 is literally the first milestone introducing entities at all) - there
is no measured workload to parallelize yet, and no realistic near-term
entity count (tens to low thousands for a portfolio game, not a
DOTS-scale simulation) that would make single-threaded iteration a
credible bottleneck before other systems (rendering, physics) become the
constraint.

**Decision: ECS iteration is single-threaded (job-system-agnostic) in
Phase 9.** This mirrors the exact "measure before optimizing, don't
build speculative infrastructure ahead of a diagnosed need" precedent
already applied twice in this project (Phase 4b's GPU streaming
deferral: "no concrete use case yet... speculative complexity ahead of
an actual need"; M8's rejection of async compute for the same reason).
The job system (M1 v0 thread pool) remains available and unmodified;
a future milestone may add job-system-parallel system execution once a
real, measured entity-count/system-cost profile justifies it (see
"Future reconsideration criteria" in spec.md).

**Rejected alternative:** designing the storage model's internals
(sparse-set layout, component pool locking) around future parallel
access from day one - rejected as premature optimization with no
current workload to validate it against, same rationale as above.

## Question 5 - Scope boundary with Phase 10 (Scene System)

`ROADMAP.md` lists Phase 10 as "Scene System (serialization, scene
graph, save/load)" separately from Phase 9 ("ECS"). This research
confirms (does not silently assume) that boundary is correct and should
hold:

- **Serialization is a materially separate body of work.** It requires
  a stable on-disk format decision (itself a Section-7-gated "asset/
  serialization format" change per AGENTS.md), a versioning/migration
  strategy, and reflection/introspection over component types (either
  hand-written per-component serialize functions or a reflection layer)
  - none of which the ECS core needs to function at all. Every
  researched ECS (EnTT, Flecs) treats serialization as a separate,
  optional layer built on top of the core storage (EnTT explicitly ships
  a `snapshot`/`snapshot_loader` facility as an add-on, not part of the
  core `registry`).
  Requiring persistence
  before the storage model even exists would invert the natural
  dependency direction (you serialize an already-working entity/
  component model, not the other way around).
- **Scene graph (parent/child hierarchy) is also arguably separate**,
  though a minimal `Parent` component (an entity reference) could
  plausibly live in Phase 9 without pulling in serialization - this is
  flagged as an open question in spec.md rather than pre-decided,
  since a hierarchy relationship is small enough that it might belong in
  either phase depending on what Phase 10's own eventual spec needs.
- This exactly mirrors the Phase 4/4b and Phase 8/8b splitting
  precedent this project has already applied twice: keep the milestone
  that has a diagnosed, concrete need (ECS storage/query, needed
  immediately to represent any game object at all) separate from the
  milestone whose need is real but not yet concrete/scoped (save/load a
  scene - no scene exists yet to save).

**Decision (recommended): Phase 9 (ECS) explicitly excludes
serialization, save/load, and scene-file format design.** Phase 9
delivers the in-memory entity/component storage and query mechanism
only. Phase 10 (Scene System) is the correct, already-planned home for
serialization - no roadmap change needed, this simply confirms the
existing split is sound and should not be blurred by pulling
serialization concerns into Phase 9's spec.

## Prior art referenced

- skypjack/entt, `docs/md/entity.md` and GitHub wiki "Entity Component
  System" page - official design-decision documentation for the
  reference sparse-set ECS implementation.
- Michele Caini, "ECS back and forth" blog series (2019) - author-written
  technical analysis of sparse-set tradeoffs, groups, and archetype
  comparison.
- SanderMertens/flecs, `docs/FAQ.md` - official FAQ for the reference
  archetype/table ECS implementation.
- Sander Mertens, "Building an ECS #3: Storage in Pictures" (Medium,
  2024) - author-written, diagrammed explanation of Flecs' table/
  archetype/sparse-component/entity-index internals.
- SanderMertens/ecs-faq (community-maintained, cross-referenced by both
  camps) - neutral terminology reference (archetype, table, sparse set,
  registry, query, system).
- This project's own prior decisions cited as precedent: M1 job-system-v0
  (simple thread pool, avoid speculative complexity), Phase 4/4b split
  (resource lifetime correctness vs. streaming), Phase 8/8b split
  (lighting vs. shadows), M8's async-compute rejection, ADR-0002 (vcpkg
  manifest-mode dependency strategy), M4's `DeferredDeletionQueue`
  precedent (deferred destruction pattern), M6's `MaterialInstance`/
  slot-allocator ownership pattern (components reference, don't own,
  GPU resources).
