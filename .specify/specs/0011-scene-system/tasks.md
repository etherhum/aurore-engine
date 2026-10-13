# Tasks: 0011 - Scene System (M11, Phase 10: serialization, scene graph, save/load)

Status: APPROVED (2026-09-11); COMPLETE — historical implementation and closure per tasks.md; reconciled 2026-10-06.

- [x] T001 — **Go/no-go checkpoint (human approval required, do not
      proceed past this task without explicit confirmation):** present
      spec.md's "Architecture decisions requiring human approval"
      section (1: JSON via the existing `nlohmann-json` dependency as
      the engine's first serialization format; 2: `Parent`+`Children`
      component-pair hierarchy representation; 3: hand-written
      per-component `to_json`/`from_json` + an explicit registry, not a
      reflection system) to the human and get explicit approval before
      any code is written. Also present spec.md's "Open questions"
      (`MeshRenderer` deliberately excluded from serialization this
      milestone) for awareness - a recommendation, not a decision
      requiring approval, per AGENTS.md Section 8.

      **Human-approved 2026-09-11: all three confirmed as recommended -
      (1) JSON via nlohmann-json (human noted openness to a "better/
      more efficient/industry standard" alternative if one existed;
      JSON remains the correct choice - it is itself the industry-
      standard, diffable, VCS-friendly format for editor-facing scene
      files, exactly Unity's/Godot's own documented rationale, and no
      new dependency is needed), (2) `Parent`+`Children` component pair,
      (3) hand-written `to_json`/`from_json` + explicit registry.
      `MeshRenderer` exclusion from serialization this milestone also
      confirmed. Implementation may proceed.**

- [x] T002 — Create `engine/scene/` module skeleton (CMakeLists.txt,
      `include/aurore/scene/`, `src/`), wired into the build per the
      existing per-module pattern (mirrors `engine/ecs`'s M10 T002
      equivalent). Depends on `aurore_core`, `aurore_ecs`, and
      `nlohmann_json` (already a vcpkg dependency, see
      `engine/shader_system/CMakeLists.txt`'s existing
      `find_package(nlohmann_json CONFIG REQUIRED)` for the exact
      precedent to mirror). No dependency on `engine/rhi`/
      `engine/render_graph` (spec.md, mirrors M10 R6). No behavior yet.
      Full rebuild + `aurore_tests` re-verified green, no regression,
      clang-format clean.

- [x] T003 — Define `Parent`/`Children` components
      (`engine/scene/include/aurore/scene/hierarchy_components.hpp`,
      plain data, no behavior - R1) and implement
      `Scene::set_parent(Entity child, Entity parent)`/
      `Scene::clear_parent(Entity child)`
      (`engine/scene/include/aurore/scene/scene.hpp` + `.cpp`) as the
      sole mutators maintaining both components' mutual consistency.
      Add unit tests per plan.md's testing strategy: interleaved
      attach/detach/re-parent across several entities, asserting
      `Parent`/`Children` consistency after each operation (R8).

- [x] T004 — Implement `WorldTransform` component + the transform-
      propagation system
      (`engine/scene/include/aurore/scene/world_transform.hpp`):
      `propagate_world_transforms(ecs::Registry&)` finds root entities
      (have `Transform`, lack `Parent`) and depth-first walks each
      root's `Children`, composing `parent_world * child_local` at each
      step and writing each visited entity's `WorldTransform` (R2). Add
      unit tests per plan.md's testing strategy: a 2-3 level hierarchy
      with distinct non-identity local transforms at each level,
      asserting each level's `WorldTransform` matches an independently-
      computed expected matrix (R8).

- [x] T005 — Implement hand-written `Transform` `to_json`/`from_json`
      free functions
      (`engine/scene/include/aurore/scene/component_serialization.hpp`
      + `.cpp`, nlohmann-json's ADL customization-point convention) and
      the explicit component-type registry `Scene::save`/`Scene::load`
      iterate over (R4). `Parent`/`Children`/`WorldTransform` are
      **not** independently registered - hierarchy is expressed
      structurally via `"parent_ref"` (plan.md's "Data layout"), and
      `WorldTransform` is derived/recomputed, never serialized
      (spec.md's "Open questions"). `MeshRenderer` is deliberately not
      registered this milestone (spec.md's "Open questions" - a known,
      documented gap, not an oversight).

- [x] T006 — Implement `Scene::save(path)`/`Scene::load(path)`
      (`engine/scene/src/scene.cpp`) per plan.md's exact JSON schema
      and two-pass load algorithm (file-local sequential entity IDs,
      `"parent_ref"` remapping via a `std::vector<Entity>` indexed by
      file-local ID - R5). Malformed input (a `"parent_ref"` pointing
      to a non-existent file-local ID, non-contiguous `"id"` values)
      produces a clear load error (exception + `AURORE_LOG_FATAL`,
      mirrors this project's existing file-loading-helper pattern), not
      undefined behavior. Add unit tests per plan.md's testing
      strategy: a save/load round-trip of a small multi-level-hierarchy
      scene into a **fresh** `Scene`/`Registry` via a temp file,
      asserting entity count, `Transform` values, and hierarchy shape
      (by local structure, not raw `Entity` values) match the original
      (R6/R8); and a malformed-file negative test (R8's "malformed-file
      handling" case).

      **As-built note:** `Scene::save` is non-const (not `const` as
      plan.md's signature sketch showed) - enumerating entities via
      `ecs::View<Transform>` requires a non-const `Registry&` (M10's
      `View<Ts...>` has no `const` overload, and this milestone must not
      add new public API to `engine/ecs` per spec.md's acceptance
      criteria) - a signature-only deviation, no schema/behavior change.

- [x] T007 — Migrate or add a sample (spec.md's "Open questions"
      recommendation: a `Transform`-only hierarchy is sufficient, no
      `MeshRenderer`/asset-system dependency needed) demonstrating R7
      end-to-end: build a scene via `Scene`/hierarchy (at least one
      parent with children), call `propagate_world_transforms` each
      frame, use the resulting `WorldTransform` as a real per-object
      model matrix in a push constant/uniform (the first ECS-backed
      sample to actually do this - M10's `pbr_demo` migration bakes
      positions into vertex data and never uses a model matrix), and
      exercise `Scene::save`/`Scene::load` at runtime (e.g. a keypress
      to save, another to reload). Decide during implementation whether
      this extends an existing sample (`pbr_demo`) or is a small new
      sample - whichever avoids mixing unrelated concerns per this
      project's existing M6/M7 "new sample vs. extend" precedent
      (`.specify/specs/0007-pbr/plan.md`'s "Sample integration"
      section).

      **As-built note:** new `samples/scene_demo` (extending `pbr_demo`
      was rejected - that sample already carries M7's roughness/
      metallic grid + materials concerns, and per plan.md's "System
      integration risk" a new small unlit shader was needed anyway
      since `textured_mesh.frag.slang`'s push constants are already at
      Vulkan's 128-byte ceiling, per PROJECT_STATUS.md's technical-debt
      note). New minimal `shaders/scene_demo.vert/frag.slang` (unlit,
      flat per-object color via push constant, real
      `model_view_projection` = `view_projection * WorldTransform`).
      Five-cube hierarchy (root + 3 children + 1 grandchild, distinct
      colors), root's local rotation animated every frame (a live,
      visible proof that children move with their parent, not just a
      static screenshot). New `Key::J`/`Key::K` (save/load) added to
      `engine/platform` (mirrors `Key::G`/`Key::H`'s M8/M9 precedent) -
      a small, additive platform-layer change, not itself gated.
      `MeshRenderer`/`DemoColor` (a second, deliberately non-registered
      local component demonstrating any POD struct works as a component
      with zero registration) are re-attached by the sample after
      `Scene::load()`, since they never round-trip through the file
      (spec.md's documented gap) - an honest demonstration of exactly
      what does/doesn't survive save/load today. Verified on real
      hardware: zero Vulkan validation warnings, a real `J`→save→`K`→
      reload round-trip produces the exact expected JSON (`parent_ref`
      chains matching the authored hierarchy) and the reloaded scene
      renders identically. Screenshot:
      `docs/performance/renderdoc/scene_demo_hierarchy_screenshot.png`.

- [x] T008 — Confirm R9's convergence criterion directly: no new public
      API was added to `engine/rhi`, `engine/render_graph`, or M10's
      `engine/ecs` `Entity`/`SparseSet<T>`/`Registry`/`View<Ts...>`
      surface by this milestone (a `git diff --stat`/grep check against
      those modules' public headers, not just "it compiles").

      **As-built note:** `git diff 064b3cf --stat -- engine/rhi
      engine/render_graph engine/ecs` (064b3cf = the M10 ECS
      implementation commit this milestone builds on top of) shows
      zero changes to any of the three - direct confirmation, not just
      "it compiles". `engine/platform`'s `Key::J`/`Key::K` addition
      (T007) is the only engine-module change outside `engine/scene`
      itself, and is not one of the three modules this criterion gates.

- [x] T009 — Manual verification pass on real hardware: zero Vulkan
      validation warnings for T007's sample; visual confirmation that
      the hierarchy's `WorldTransform`-driven rendering looks correct
      (e.g. moving/rotating a parent visibly moves/rotates its children
      together); confirmation that save-then-load-back reproduces the
      same visible scene (mirrors M8-M10's real-hardware verification
      precedent).

      **As-built note:** `samples/scene_demo` run on real hardware (AMD
      Radeon RX 7900 XTX) - captured log shows a clean startup sequence
      (instance/device/swapchain/pipeline creation) with zero `[error]`/
      validation-layer output. Screenshot
      (`docs/performance/renderdoc/scene_demo_hierarchy_screenshot.png`)
      shows the 5-cube hierarchy (root + 3 children + 1 grandchild)
      rendering with distinct per-entity colors at their correct
      composed world positions. `Key::J`/`Key::K` exercised via a real
      keypress simulation: saved JSON matched the expected schema
      exactly (file-local sequential ids, correct `parent_ref` chains
      reproducing the authored hierarchy: child entities 1/2/3 all
      reference root's id 0, the grandchild entity 4 references child
      1's id), and the reload (`Scene::load` into a brand new `Scene`
      + `attach_default_renderables`) completed with no errors and the
      log confirms both the save and reload completed successfully.

- [x] T010 — Convergence check: compare implementation against this
      spec/plan/tasks; update `PROJECT_STATUS.md`, `FEATURES.md` (new
      F11xx entries), `MILESTONES.md` (M11 entry, following M9/M10's
      established summary format) per AGENTS.md Section 4.

      **As-built note:** convergence performed 2026-09-11 — code vs
      spec/plan/tasks match with no deviations beyond one signature-
      only detail (`Scene::save` is non-`const`, documented in T006).
      All of R1-R9 verified: `Parent`+`Children` (R1), local
      `Transform`/computed `WorldTransform` split (R2), `Scene` owning
      one `Registry` + JSON save/load via `nlohmann-json` (R3),
      hand-written serialization + explicit registry (R4), file-local
      sequential IDs with remap-on-load (R5), a full round-trip test
      (R6), `samples/scene_demo`'s real-hardware proof (R7), unit-test
      coverage across all pieces (R8), no performance target required
      (R9). All non-goals respected (no editor UI, no asset-UUID
      system, no scene-file migration logic, no dirty-flag propagation,
      no reflection system). R6/spec.md's convergence criterion (no new
      public API added to `engine/rhi`/`engine/render_graph`/M10's
      `engine/ecs` surface) confirmed directly via `git diff --stat`
      (T008). `PROJECT_STATUS.md`, `FEATURES.md` (F1101-F1106), and
      `MILESTONES.md` (M11 entry) updated. M11 CLOSED.
