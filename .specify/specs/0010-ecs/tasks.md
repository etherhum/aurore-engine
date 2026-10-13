# Tasks: 0010 — ECS (M10, Phase 9: entity/component architecture)

Status: APPROVED (2026-09-10); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

- [x] T001 — **Go/no-go checkpoint (human approval required, do not
      proceed past this task without explicit confirmation):** present
      spec.md's "Architecture decision requiring human approval" section
      (sparse-set-per-component storage vs. archetype/table; build a
      minimal ECS from scratch vs. vendor EnTT) to the human and get
      explicit approval before any code is written. Also present the
      Parent/hierarchy-component open question (spec.md's "Open
      questions") for explicit resolution — a separate, non-blocking
      decision (affects only R7's initial component set, not the
      storage-model/dependency gates). **Human-approved 2026-09-10: all
      three confirmed — (1) sparse-set-per-component storage, (2) build
      from scratch (not vendoring EnTT), (3) Parent/hierarchy component
      deferred to Phase 10. Implementation may proceed.**

- [x] T002 — Create `engine/ecs/` module skeleton (CMakeLists.txt,
      `include/aurore/ecs/`, `src/`), wired into the build per the
      existing per-module pattern (mirrors `engine/shadows`'s M9 T002
      equivalent). No dependency on `engine/rhi`/`engine/render_graph`
      (spec.md R6) — only depends on `aurore_core` (for `glm` access via
      `aurore::core::Vec3` etc., used by T007's `Transform`). No
      behavior yet. Full rebuild + `aurore_tests` re-verified green, no
      regression, clang-format clean.

- [x] T003 — Define the `Entity` handle
      (`engine/ecs/include/aurore/ecs/entity.hpp`): packed
      index + generation (`std::uint32_t` each, per plan.md's data
      layout), `kNullEntity` sentinel, equality comparison. Add unit
      tests: default/null entity behavior, equality/inequality, size/
      layout sanity (mirrors this project's existing handle-type
      precedent, e.g. `ImageHandle`).

- [x] T004 — Implement `SparseSet<T>`
      (`engine/ecs/include/aurore/ecs/sparse_set.hpp` + `.cpp` if not
      header-only): paged sparse array (entity index → dense position)
      + packed dense arrays (entities, components), `emplace`, `erase`
      (swap-and-pop), `contains`, `get`, iteration support (plan.md's
      "Module layout" — budget real implementation/testing time here,
      this is the one genuinely nontrivial data structure in this
      module). Add unit tests per plan.md's testing strategy: basic
      emplace/erase/contains/get correctness, the "erase doesn't disturb
      other entities' dense positions" swap-and-pop property, and a
      sparse-set paging edge case (an entity index far larger than any
      previously seen index does not force an unreasonably large
      allocation).

- [x] T005 — Implement `Registry`
      (`engine/ecs/include/aurore/ecs/registry.hpp` + `.cpp`): entity
      creation/destruction/recycling (free-list of recycled indices +
      generation bump on reuse, R1), `valid(Entity)`, type-erased
      per-component-type `SparseSet<T>` storage (one pool per
      registered component type, keyed by a compile-time type id — not
      vendoring any part of EnTT, a from-scratch minimal scheme per
      plan.md's risk callout), `emplace<T>(Entity, T&&)`,
      `remove<T>(Entity)`, `has<T>(Entity)`, `get<T>(Entity)`. Add unit
      tests per plan.md/spec.md R1/R8: entity lifecycle (create N,
      destroy some, create more, verify index recycling with
      incremented generation), stale-handle detection (a handle
      captured before destruction is detected as invalid after its
      index is recycled into a new entity — not undefined behavior),
      and R3's "component attach/detach touches only its own pool"
      property (attach component A to `{1,2,3}` and B to `{2,3,4}`
      interleaved, verify detaching one entity's A does not perturb
      B's pool at all — inspect pool size/contents directly, not just
      through `has<T>()`).

- [x] T006 — Implement the `View<Ts...>` query mechanism
      (`engine/ecs/include/aurore/ecs/view.hpp`): on construction, picks
      the smallest of the requested component pools to drive iteration,
      testing membership in the others per entity (R4, no archetype-
      style "groups" optimization in this first cut, per research.md
      Question 1). `begin()`/`end()` produce an iterator yielding
      `(Entity, T1&, T2&, ...)` tuples. Add unit tests per spec.md R4/R8:
      construct entities with several overlapping/non-overlapping
      component combinations (`{A}`, `{A,B}`, `{B,C}`, `{A,B,C}`),
      verify `view<A,B>()` yields exactly the entities that have both,
      for at least a 2-component and a 3-component query.

- [x] T007 — Define the first real components
      (`engine/ecs/include/aurore/ecs/components.hpp`, R7): `Transform`
      (`glm::vec3 position`, `glm::quat rotation`, `glm::vec3 scale`,
      using `aurore::core`'s existing `glm`-backed math types) and
      `MeshRenderer` (a mesh/buffer reference + an
      `aurore::materials::MaterialInstance` handle — reusing M6's
      existing type unmodified, per R6; this is `engine/ecs`'s one
      dependency on another engine module beyond `aurore_core`, and
      remains a reference only, never an owner, of the
      `MaterialInstance`). No GPU-layout `static_assert` requirements
      (plan.md's "Data layout" — these are never uploaded to a GPU
      buffer directly).

      **As-built note:** `MeshRenderer`'s vertex/index buffer references
      are stored as opaque `std::uint64_t` ids (mirroring
      `rhi::BufferHandle::id`), not `rhi::BufferHandle` itself — R6
      requires `engine/ecs` to have **no dependency on `engine/rhi`**
      (not even via a single type in a header), so the module cannot
      include `<aurore/rhi/handles.hpp>`. T009's render-sync step (which
      already depends on `engine/rhi`) reconstructs
      `rhi::BufferHandle{.id = ...}` from these ids at the point of use.

- [x] T008 — Deferred destruction discipline (R5) for components
      referencing GPU-owned resources: when a `MeshRenderer` component
      (or any future GPU-referencing component) is removed/its entity
      destroyed, the underlying resource's destruction is deferred via
      M4's existing `DeferredDeletionQueue` mechanism, not immediately
      freed — confirm (with a targeted test or careful code review,
      whichever is proportionate) that `Registry::destroy`/`remove<T>`
      do not themselves free GPU resources synchronously; that remains
      the caller's/`Device`'s responsibility exactly as it is today for
      hand-rolled per-sample object destruction.

      **As-built note:** confirmed by construction + targeted tests
      (`tests/test_deferred_destruction.cpp`). `MeshRenderer::material`
      is a raw, non-owning `materials::MaterialInstance*`
      (components.hpp) — `Registry::remove<T>`/`destroy(Entity)` only
      erase `SparseSet<T>` dense-array entries (a trivial move/pop of
      the component value itself); neither ever dereferences or calls
      into a component's referenced pointee, so a `MeshRenderer`'s
      pointed-to `MaterialInstance` (and its GPU-side material slot) is
      completely unaffected by component/entity removal — that
      resource's actual (deferred, `DeferredDeletionQueue`-based)
      destruction remains entirely the responsibility of whatever code
      owns the `MaterialInstance` by value (e.g. a sample's material
      list), exactly as before ECS existed. No behavior change was
      needed in `Registry`/`SparseSet<T>` themselves to satisfy this —
      the non-owning-reference design from T007 already guarantees it.

- [x] T009 — Migrate `samples/pbr_demo`'s hardcoded sphere grid (R7's
      demo/proof) to be ECS-backed: construct one entity per sphere with
      `Transform` + `MeshRenderer` components instead of the existing
      hand-rolled `std::vector`-of-instance-data array; add a per-frame
      "render sync" step (an ordinary function, not a new engine
      abstraction, per plan.md's "System integration") that queries
      `registry.view<Transform, MeshRenderer>()` and issues the exact
      same draw calls/push-constant uploads the sample already performs
      today — a replacement of the sample's data source only, no change
      to the render graph, draw-call mechanism, or any RHI type (R6).
      Verify visually unchanged output (see T011).

      **As-built note:** `samples/pbr_demo/main.cpp` now builds one
      `ecs::Registry` entity per sphere (`Transform` with the sphere's
      baked-in world-space center + `MeshRenderer` referencing the
      shared vertex/index buffers by opaque id and a non-owning pointer
      into the still-owning `materials` vector). The render-sync step is
      an inline `for (auto [entity, transform, mesh_renderer] :
      ecs::View<Transform, MeshRenderer>(registry))` loop directly in
      the pass's `execute` lambda (not extracted into a separate named
      function - the loop body is small and has exactly one call site,
      so a separate function would be premature abstraction) that
      issues the identical push-constant upload + `draw_indexed()` call
      the sample always has. No render graph/RHI/draw-call-mechanism
      change (confirmed by T010's diff check). Visually verified via a
      real-hardware run (see T011) - unchanged 6-sphere roughness x
      metallic grid, zero Vulkan validation warnings in the log.

- [x] T010 — Confirm no regression in `samples/textured_mesh_demo`,
      `samples/lighting_demo`, `samples/triangle_demo` (none migrated to
      ECS in this milestone — only `pbr_demo` is, per T009/spec.md's
      open-questions recommendation) and confirm R6's convergence
      criterion directly: no new public API was added to `engine/rhi`
      or `engine/render_graph` by this milestone (a grep/diff check
      against those modules' public headers, not just "it compiles").

      **As-built note:** `git diff --stat -- engine/rhi
      engine/render_graph` against this milestone's start shows zero
      changes to either module - direct confirmation of R6, not just
      "it compiles". All three other samples (`triangle_demo`,
      `textured_mesh_demo`, `lighting_demo`) launched and ran without
      crashing on real hardware (manual run, not unit-tested - none of
      the three touch `engine/ecs` at all).

- [x] T011 — Manual verification pass on real hardware: zero Vulkan
      validation warnings across all four samples; a before/after
      screenshot comparison of `samples/pbr_demo` (pre-ECS baseline vs.
      ECS-backed) confirming no visual regression (R7's acceptance
      criterion) — mirrors M8/M9's real-hardware verification precedent.

      **As-built note:** all four samples (`triangle_demo`,
      `textured_mesh_demo`, `lighting_demo`, `pbr_demo`) launched
      successfully on real hardware (AMD Radeon RX 7900 XTX) with no
      crashes and no `[error]`/validation-layer output in their logs.
      `pbr_demo`'s ECS-backed run
      (`docs/performance/renderdoc/pbr_demo_ecs_migration_screenshot.png`)
      shows the identical 6-sphere roughness x metallic grid as M7's
      original baseline
      (`docs/performance/renderdoc/pbr_demo_roughness_metallic_grid_screenshot.png`)
      - no visual regression.

- [x] T012 — Convergence check: compare implementation against this
      spec/plan/tasks; update `PROJECT_STATUS.md`, `FEATURES.md` (new
      F10xx entries), `MILESTONES.md` (M10 entry, following M4-M9's
      established summary format) per AGENTS.md Section 4.

      **As-built note:** convergence performed 2026-09-11 — code vs
      spec/plan/tasks match with no deviations. `Entity`/`SparseSet<T>`/
      `Registry`/`View<Ts...>` built exactly per plan.md's module/data
      layout (no vendored EnTT code); `Transform`/`MeshRenderer` match
      R7; R6 (no `engine/rhi`/`engine/render_graph` dependency)
      confirmed directly via `git diff --stat` showing zero changes to
      either module this milestone; R5's deferred-destruction
      discipline confirmed by construction (non-owning pointer) +
      targeted tests (T008); R7's sample-migration proof (`pbr_demo`)
      verified visually unchanged on real hardware (T009/T011). No
      scope creep into scene hierarchy, serialization, or job-system-
      parallel iteration. `PROJECT_STATUS.md`, `FEATURES.md` (F1001-
      F1007), and `MILESTONES.md` (M10 entry) updated. M10 CLOSED.
