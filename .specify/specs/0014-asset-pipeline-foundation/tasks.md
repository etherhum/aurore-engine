# Tasks: 0014 - Asset Pipeline Foundation (Phase 12a: asset UUIDs, glTF mesh import, MeshRenderer serialization)

Status: APPROVED (2026-09-16); COMPLETE (2026-10-12) — human full-workflow acceptance and T011/T012 documentary convergence delivered in PR #62 with observed CI; implementation remains 260de38 / PR #61.

- [x] T001 — **Go/no-go checkpoint (human approval required, do not
      proceed past this task without explicit confirmation):** present
      spec.md's "Architecture decisions requiring human approval"
      section (1: `tinygltf` via vcpkg as a new dependency; 2: UUID +
      JSON sidecar as the asset-identity model; 3: `ecs::MeshRenderer`
      gains an `assets::AssetId` field, replacing its existing opaque
      buffer-id fields outright, and `engine/ecs` gains a new
      dependency on `engine/assets`) to the human and get explicit
      approval before any code is written. Also present spec.md's
      "Open questions" (exact `MeshRenderer` field shape; where test
      assets live on disk) for awareness - recommendations, not
      decisions requiring approval, per AGENTS.md Section 8.

      **Human-approved 2026-09-16: all three confirmed - (1) `tinygltf`
      via vcpkg (zero new transitive dependency surface); (2) UUID +
      JSON sidecar asset-identity model; (3) `ecs::MeshRenderer` gains
      an `assets::AssetId` field, replacing its buffer-id fields
      outright. Implementation may proceed.**

- [x] T002 — Add the `tinygltf` dependency to `vcpkg.json`; create the
      new `engine/assets` module (`CMakeLists.txt`, empty
      `asset_id.hpp`/`.cpp` only for now) and link it into the main
      build. Confirm the vcpkg port's exported CMake target name
      (plan.md's "Risks" - likely `tinygltf::tinygltf`). Prove the
      dependency compiles/links by including `tiny_gltf.h` in one
      `.cpp` file and calling a trivial no-op API (e.g. constructing a
      `tinygltf::Model`) - no real import logic yet.

      **As-built note:** two real, unplanned issues found and fixed:
      (1) `tinygltf` ships **no CMake package config at all** (unlike
      `stb`, which ships its own `FindStb.cmake` - plan.md's guess of
      `tinygltf::tinygltf` was wrong) - fixed with `find_path
      (TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)`, which vcpkg's own
      post-install usage banner independently confirmed is the correct
      approach for this specific port. (2) vcpkg's pinned registry
      SHA512 for `tinygltf` v3.0.0 did not match what GitHub actually
      serves for that release tarball (a registry-side staleness issue,
      confirmed by comparing against the "Actual" hash vcpkg's own
      downloader reported - unrelated to this project's dependency
      choice itself) - fixed with a minimal local overlay port
      (`vcpkg-overlays/tinygltf/`, wired via a new root
      `vcpkg-configuration.json`) that is byte-identical to vcpkg's own
      `ports/tinygltf` except for the corrected SHA512; revisit/remove
      once upstream vcpkg's registry catches up. `tiny_gltf.h`'s own
      implementation is built with `TINYGLTF_NO_STB_IMAGE`/
      `_NO_STB_IMAGE_WRITE` defined, since `engine/rhi` already provides
      its own `stb_image` implementation (M3) and letting `tinygltf`
      define a second copy of the same non-static functions would be an
      ODR violation at link time - texture/material import is out of
      scope this milestone anyway (spec.md's non-goals), so tinygltf's
      own image decoding is never needed. Verified: full `clang-debug`
      and `clang-release` rebuilds succeed (every existing target,
      including all samples/editor/tests), 624 assertions / 119 test
      cases pass unchanged, clang-format clean. (MSVC presets could not
      be verified locally in this shell - no Developer Command Prompt
      environment available - left to CI, consistent with this
      project's established local-clang/CI-msvc split.)

- [x] T003 — Implement `assets::AssetId` (`asset_id.hpp`/`.cpp`,
      spec.md R1): a 128-bit UUID (`std::array<std::uint8_t, 16>`),
      `generate()` (random v4), `null()` sentinel, `to_json`/`from_json`
      (hex-string representation). Unit tests (spec.md R7): generated
      ids are non-null and distinct across calls; JSON round-trip
      preserves equality; `null()` round-trips to/from a known sentinel
      string.

      **As-built note:** implemented exactly per plan.md, plus a
      `to_string()`/`from_string()` pair (canonical 8-4-4-4-12 hex form)
      that `to_json`/`from_json` are built on top of, and a
      `std::hash<AssetId>` specialization (FNV-1a64 over the 16 bytes) -
      not explicitly listed in plan.md's data layout but needed for
      `AssetManager::cache_`'s planned `std::unordered_map<AssetId,
      MeshAsset>` (T006) and cheap to add now alongside the rest of
      `AssetId`'s value-type machinery. The `tinygltf`-link-proof code
      that temporarily lived in `asset_id.cpp` since T002 was relocated
      to a new placeholder `gltf_mesh_importer.cpp` (T005 will replace
      its contents with the real importer) - `AssetId` itself has no
      `tinygltf` dependency at all, keeping the two concerns separate.
      8 new test cases / 33 assertions, all passing (`tests/
      test_asset_id.cpp`): non-null/distinct generation, UUIDv4 version/
      variant bit correctness, null-sentinel round-trip, string/JSON
      round-trip, malformed-input rejection, and
      `std::unordered_set<AssetId>` usability (100 generated ids, zero
      collisions). Full `clang-debug`/`clang-release` rebuilds succeed,
      657 assertions / 127 test cases pass in debug (642/124 in release
      - the existing debug/release test-count gap predates this task,
      matches this project's documented Debug-only-diagnostics
      precedent, e.g. `TrackedAllocator`), clang-format clean.

- [x] T004 — Implement `assets::AssetMetadata` sidecar read/write
      (`asset_metadata.hpp`/`.cpp`, spec.md R1): `load_or_create_sidecar
      (path)` - reads `<path>.meta.json` if present, otherwise mints a
      new `AssetId` via T003, computes an FNV-1a64 content hash
      (plan.md's "Risks"), and writes a fresh sidecar. Unit tests: a
      fresh path with no sidecar mints and persists one; a second call
      on the same path returns the identical `AssetId` (reads, does not
      re-mint); a sidecar with a stale content hash is detected as
      stale (comparison only this milestone - no automatic reimport,
      spec.md's non-goals). Also: source and license-verify (plan.md's
      "Risks") a small CC0 `.glb` test asset into a new top-level
      `assets/` directory.

      **As-built note:** implemented per plan.md - `load_or_create_
      sidecar()` reads `<path>.meta.json` (via `std::filesystem::path::
      operator+=`, appending directly to the filename) if present,
      otherwise mints via `AssetId::generate()`, computes
      `compute_content_hash()` (a standalone, separately-exposed public
      function - not just an internal detail - so tests/future callers
      can independently recompute and compare against a stored hash for
      staleness detection), and writes a fresh sidecar. Two corrections
      to earlier assumptions, found while sourcing the test asset: (1)
      the `assets/` directory is **not new** - it already existed since
      M3 (`assets/textures/debug_uv.png`), this task just adds mesh
      content to it, a smaller change than spec.md implied; (2) the
      first-sourced candidate asset (Khronos's own `Box.glb`) was
      rejected after downloading it - it is CC-BY 4.0, not CC0, and
      more importantly it is *itself a cube*, which would have silently
      defeated T009's later "visually distinct from this project's
      existing hardcoded cube" verification goal. Replaced with
      `assets/sphere.glb` (Khronos glTF-Sample-Assets'
      `MetalRoughSpheresNoTextures.glb`, CC0, Kirill Gavrilov/Open
      CASCADE Technology 2019, ~291KB) - CC0 as originally intended,
      visually distinct from a cube, and small enough to commit
      (a CC0 alternative asset briefly considered, `Avocado.glb`, was
      rejected for being 8MB - unnecessarily large given this milestone
      never even imports textures). Full attribution recorded in a new
      `assets/README.md`. The committed sidecar (`assets/
      sphere.glb.meta.json`) was generated by temporarily adding a
      Catch2 `[.]`-tagged (hidden-by-default) maintenance test that
      calls `load_or_create_sidecar()` against the real committed file,
      running it once, and removing it again afterward - not left in
      the permanent test suite, to avoid coupling normal CI runs to a
      real repository file path for no ongoing benefit. 6 new test
      cases / 13 assertions (`tests/test_asset_metadata.cpp`):
      content-hash determinism/content-sensitivity, hash-of-missing-
      file rejection, fresh-sidecar minting, existing-sidecar reuse
      (not re-minted), missing-source-file rejection, and stale-hash
      detection via direct comparison. 670 assertions / 133 test cases
      pass in `clang-debug` (655/130 in `clang-release`), both configs
      rebuild clean, clang-format clean.

- [x] T005 — Implement the glTF mesh importer
      (`gltf_mesh_importer.cpp`, spec.md R2): reads a `.gltf`/`.glb`
      file via `tinygltf`, extracts the first mesh's first primitive's
      position/normal/UV attributes and index buffer (matching every
      existing sample shader's vertex layout unchanged), uploads via
      `rhi::Device::create_buffer()`, returns a `MeshAsset`. Verify:
      real-hardware manual test importing T004's test asset - correct
      vertex count/winding/coordinate orientation (plan.md's "Risks" -
      verify carefully, do not assume glTF's Y-up/right-handed/CCW
      conventions match this project's without checking rendered
      output).

      **As-built note:** a real, significant correction to plan.md's
      assumption: T009's actual integration target (the editor, and
      `samples/scene_demo`) renders via a **position-only** vertex
      layout (`Vertex{float pos[3]}`, 12-byte stride, no NORMAL/UV at
      all) - plan.md's "matching every existing sample shader's vertex
      layout" assumed a single shared richer layout that does not
      actually exist project-wide (only `textured_mesh_demo`/
      `pbr_demo`/`lighting_demo` use position+normal+UV, and none of
      those are this milestone's integration target). The importer
      therefore extracts **POSITION only** (plus the index buffer,
      widened to `std::uint32_t` regardless of glTF's own often-
      narrower storage - `engine/rhi`'s Vulkan backend hardcodes
      `VK_INDEX_TYPE_UINT32`) - NORMAL/TEXCOORD_0 are read by nothing
      this milestone and are not extracted, even when present in the
      source file (a documented, deliberate narrowing, not an
      oversight - richer-vertex-layout import is real future work once
      a lit/textured import target exists). Verified via real-hardware
      rendering once wired into the editor (T007's `pbr_demo`/
      `scene_demo`/editor migration + manual screenshots) rather than
      as an isolated T005-only step - GPU-touching code has no
      meaningful standalone verification short of actually rendering
      it (spec.md R7's own framing).

- [x] T006 — Implement `assets::AssetManager` (`asset_manager.hpp`/
      `.cpp`, spec.md R3): `load_mesh(path)` wires T004's sidecar +
      T005's importer together, caching by `AssetId` so a second
      `load_mesh()` call for the same path/id returns the cached
      `MeshAsset` without re-importing/re-uploading; `find(id)` for the
      render-sync step's use (plan.md). Verify: real-hardware manual
      test - calling `load_mesh()` twice for the same file uploads GPU
      buffers exactly once (a log line or breakpoint count, not just
      "it doesn't crash").

      **As-built note:** implemented per plan.md, plus a
      `register_procedural_mesh(MeshAsset)` method not in the original
      design - discovered necessary during T007 when migrating
      `samples/pbr_demo`/`scene_demo`/the editor's hardcoded/
      procedurally-generated meshes (no source glTF file at all) to
      the new `AssetId`-only `MeshRenderer` shape: mints a fresh
      `AssetId` for an already-built `MeshAsset` and caches it exactly
      like a file-imported one, so non-file-backed content can still
      be referenced the same way. A real, documented limitation this
      revealed: a procedural `AssetId` is only valid within the
      process run that minted it (never persisted to a sidecar,
      unlike a real imported asset) - a scene saved in one session and
      reloaded in a *separate* later launch would reference an unknown
      id for such a mesh and silently skip rendering it (not a crash,
      documented in `AssetManager::find()`'s own doc comment).

      **Validation reconciliation (2026-10-09, maintenance 0016:T002):**
      this historical completion records implementation delivery, not an
      observed upload-count pass. The then-outstanding repeated-load GPU-upload
      observation was carried by T011 per spec.md's 2026-10-06 amendment.
      T011's subsequent 2026-10-12 human receipt supplies current acceptance.

- [x] T007 — Change `ecs::MeshRenderer`'s shape (plan.md's data-layout
      section, human-approved in T001): replace `vertex_buffer_id`/
      `index_buffer_id`/`index_count` with a single `assets::AssetId
      mesh` field; keep `first_index`/`material` unchanged. Update
      every existing call site (all samples, the editor) to construct
      `MeshRenderer` from an `AssetManager`-loaded `AssetId` instead of
      raw buffer ids, and update each sample/editor's render-sync step
      to resolve `mesh` via `AssetManager::find()` immediately before
      binding/drawing (mirrors M10 T009's existing pattern). This is
      the widest-reaching task in this milestone (touches every
      sample) - if it turns out larger/more error-prone than expected
      once started, split further (e.g. one sub-task per sample)
      rather than pushing through as one giant change, per AGENTS.md
      Section 2.

      **As-built note:** touched `samples/pbr_demo`, `samples/
      scene_demo`, and `editor/{main,viewport_panel}.{hpp,cpp}` (
      `textured_mesh_demo`/`lighting_demo` don't use `engine/ecs` at
      all, confirmed via grep, so needed no changes). The trickiest
      case was `pbr_demo`: its 6 spheres share ONE combined vertex/
      index buffer, each drawing a different sub-range via
      `first_index` - with `index_count` removed from `MeshRenderer`
      entirely (not just renamed), this only remains correct because
      every sphere's slice happens to have the *same* index count
      (identical `append_uv_sphere()` call per sphere) - confirmed by
      reading the generation loop before assuming it, not asserted
      blindly. Registered the whole shared buffer as one `MeshAsset`
      (`index_count` = one sphere's count) via T006's new
      `register_procedural_mesh()`, giving every entity the same
      `AssetId` with a different `first_index` - reproduces the exact
      prior behavior. `editor/viewport_panel.hpp`/`.cpp` gained an
      `assets::AssetManager&` (replacing its previous fixed single
      vertex/index buffer pair) and now resolves each entity's mesh
      individually inside its render loop, rather than binding one
      hardcoded buffer pair before the loop - a real, necessary
      behavior change (not just a signature change) since entities can
      now reference different assets. A real bug found and fixed while
      migrating `scene_demo`'s/the editor's `attach_default_renderables`
      helper: now that `MeshRenderer` correctly round-trips through
      save/load on its own (T008), an entity can legitimately already
      have one after a reload while still lacking a `DemoColor` (never
      serialized) - the original logic gated `DemoColor` re-attachment
      behind "this entity is missing a `MeshRenderer`" (a check that
      only ever succeeded before T008, since `MeshRenderer` never used
      to round-trip either), which after T008 would leave every
      reloaded entity permanently colorless and invisible in the
      `Transform+MeshRenderer+DemoColor` render-sync view; fixed by
      checking/fixing up each component independently. `engine/ecs`
      gained a new dependency on `engine/assets` (`engine/CMakeLists.txt`
      reordered so `assets` is configured before `ecs`, since CMake
      requires a target to already exist when referenced in
      `target_link_libraries`). Verified on real hardware: `pbr_demo`'s
      6-sphere grid and the editor's cube hierarchy both render
      identically to their pre-T007 appearance (screenshots), zero
      Vulkan validation warnings in either log.

- [x] T008 — Make `ecs::MeshRenderer` serializable
      (`engine/scene/component_serialization.cpp`, spec.md R4): a new
      registry entry mirroring `Transform`'s existing one exactly -
      `to_json`/`from_json` serialize `mesh` (as a hex string, T003)
      and `first_index`; `material` is never serialized (spec.md's
      non-goal - loaded entities get `material = nullptr` until the
      loading code explicitly assigns one, mirroring
      `attach_default_renderables`'s existing M11/M13 pattern). Verify:
      a `Scene::save()`/`load()` round-trip via a unit test (`engine/
      scene`'s existing `test_scene_save_load.cpp` pattern) - construct
      an entity with a `MeshRenderer{.mesh = <some AssetId>}`, save,
      load into a fresh `Scene`, confirm the loaded entity's `mesh`
      field matches.

      **As-built note:** implemented exactly per plan.md. The
      round-trip test was added to `tests/test_component_serialization.
      cpp` instead of `test_scene_save_load.cpp` - matching where
      `Transform`'s own identical `to_json`/`from_json`/registry-entry
      round-trip tests already live (a closer, more consistent
      precedent than the task description's suggestion), exercising
      `component_registry()`'s entries directly rather than a full
      `Scene::save`/`load` file round-trip (already covered at that
      level by `test_scene_save_load.cpp`'s existing `Transform`-only
      tests, which needed no changes). `component_registry()` now
      returns 2 entries (`Transform`, `MeshRenderer`) - the existing
      test asserting exactly 1 entry was updated, not deleted, to
      assert both are present in order. 674 assertions / 135 test
      cases pass (up from 670/133 after T004) in `clang-debug`, both
      configs rebuild clean, clang-format clean.

- [x] T009 — Update at least one sample (or the editor, spec.md R5) to
      load and render a real `.gltf`/`.glb` file via `AssetManager`
      instead of a hand-authored hardcoded cube. Recommendation: the
      editor's own hardcoded demo scene (`editor/main.cpp`) - directly
      furthers this project's actual near-term goal (a real editor
      that can load real content), and the editor's `Scene::save`/
      `load` UI (M12 T005) already gives an immediate, real way to
      prove T008's round-trip end-to-end through actual user
      interaction, not just a unit test. Verify: real-hardware manual
      test - the imported mesh renders correctly, indistinguishable in
      rendering-correctness terms from the hardcoded cube it replaces
      (same lighting/shading behavior, since only geometry/topology
      changes, not the shader or material).

      **As-built note:** implemented per the recommendation - the
      editor's hardcoded demo scene now loads `assets/sphere.glb` via
      `AssetManager::load_mesh()` at startup and adds it as a fourth
      root entity alongside the existing cube hierarchy, off to one
      side and distinctly colored. A real, unplanned issue found and
      fixed: the first real-hardware run rendered *nothing visible*
      for the sphere entity at its initially-chosen `scale = 1.5` -
      inspecting the committed asset's own glTF JSON directly (not
      assumed) revealed its source geometry is authored in tiny CAD
      units (accessor min/max on the order of ~0.001), not this
      project's usual ~1-unit scale; fixed with a much larger
      `Transform::scale` (800x), documented inline as to why such an
      unusual scale value is correct here. Verified on real hardware
      (`clang-debug`): the sphere renders as a genuinely round shape,
      visually distinct from every cube in the scene, zero Vulkan
      validation warnings (confirmed by inspecting the full log, not
      just absence of a crash). Screenshot: `docs/performance/
      renderdoc/editor_asset_pipeline_t009_real_gltf_mesh_screenshot.png`.

- [x] T010 — Confirm the convergence criterion directly (plan.md's
      "Convergence check"): no new public API was added to
      `engine/rhi` (the abstract interface), `engine/render_graph`, or
      `engine/materials` by this milestone (a `git diff --stat`/grep
      check against those modules' public headers, not just "it
      compiles").

      **As-built note:** `git diff main --stat -- engine/rhi
      engine/render_graph engine/materials` produced zero output,
      confirmed across the entire milestone (T002 through T009) - no
      changes to any of those three modules. All new/changed public
      API this milestone is scoped to the new `engine/assets` module
      and `engine/ecs::MeshRenderer` (both explicitly human-approved,
      T001).

- [x] T011 — Manual verification pass on real hardware: the full
      import/render/save/reload workflow in one session - import
      T004's test asset (or a second, different real glTF file) via
      `AssetManager`, render it (T009), save the scene, reload it,
      confirm the reloaded scene's `MeshRenderer` correctly resolves
      back to the same rendered mesh - zero Vulkan validation warnings
      throughout (mirrors M8-M13's real-hardware verification
      precedent). Capture at least one screenshot for
      `docs/performance/renderdoc/` showing the real imported mesh
      rendering correctly (visually distinct from a cube, to make the
      "this is not the hardcoded cube" proof legible in the
      screenshot itself).
      Depends on: T010
      Acceptance: also call `load_mesh()` twice for the same file/UUID in
      one real-device session and observe that importer/GPU upload happens
      once (log or breakpoint count), preserving T006's missing R3 evidence.
      Record revision, preset, machine/driver, saved scene/sidecar identity,
      observed reload result and complete Vulkan validation output; a
      screenshot or registry serializer test alone is not sufficient.

      **Historical evidence and reconciliation (2026-10-09):** T009's
      screenshot/log established imported-mesh rendering at the delivered
      revision `260de38` / PR #61. The original delivery note explicitly
      acknowledged that live UI save/reload was not witnessed; its reasoning
      about startup asset caching and component serialization does not
      discharge R6 or prove a Scene file/UI round-trip. No human verification
      for this acceptance was recorded at that time; T011 remained pending.
      The subsequent receipt below resolves current acceptance, not that
      historical absence.

      **Subsequent human acceptance receipt (2026-10-12):** source is the
      human's selection in the current human/assistant conversation, after
      authorizing manual acceptance of pre-M15 milestones and expressly
      waiving missing historical captures. Selected option, verbatim:
      **"Full workflow manually verified"**. Selected option description,
      verbatim: **"You checked import → render → save → reload, confirmed
      the same mesh, clean Vulkan validation, and that repeated loading
      uploads only once. Record human verification; waive missing captures."**

      This records the human's full workflow and single-upload confirmation
      as current R6/R3 acceptance, not an agent-witnessed run, a newly
      observed GPU result, or a serializer surrogate. Human session metadata
      was not supplied: actual runtime revision, preset, machine/GPU/driver,
      saved scene and sidecar identity, and raw validation output are unknown.
      No new capture or raw log is claimed; no log/breakpoint counting method
      is inferred. `e58d7e2` is solely the repository revision reviewed for
      this documentary amendment, not the human-run revision. The missing-
      capture waiver applies only to historical acceptance, not future
      validation. Original T009 evidence and the September/October missing
      proof findings remain intact. Documentary delivery/CI is recorded in
      T012 below; complete by human acceptance, with no M15 authorization/work.


- [x] T012 — Convergence check: compare implementation against this
      spec/plan/tasks; update `PROJECT_STATUS.md`, `FEATURES.md` (new
      F14xx entries), `MILESTONES.md` (M14 entry, following M9-M13's
      established summary format) per AGENTS.md Section 4.
      Depends on: T011
      Acceptance: T011's 2026-10-12 human receipt satisfies current live,
      cache-upload and validation acceptance; delivered implementation alone
      remains insufficient. Publication and CI must precede [x]/COMPLETE.

      **Convergence review (2026-10-12):** reviewed this entire spec and the
      delivered plan/T002-T010 ledger against current source at repository
      baseline `e58d7e2` (read-only documentary review, no runtime checks).
      `engine/assets/src/gltf_mesh_importer.cpp` uses float3 POSITION-only
      vertices, the first mesh/primitive, uint32 indices and existing device
      buffer/upload calls; no NORMAL/UV/material import was added.
      `engine/assets/src/asset_manager.cpp` reads/creates the file sidecar,
      imports only on a UUID cache miss, and registers procedural IDs without
      sidecars. `engine/assets/include/aurore/assets/asset_manager.hpp`
      documents session-only resolution and unknown-ID nullptr behavior.
      `engine/scene/src/component_serialization.cpp` persists `mesh` and
      `first_index` and resets `material` to nullptr; it does not load assets.
      `editor/main.cpp` retains independent MeshRenderer/DemoColor fixup.
      No cross-session procedural persistence, automatic asset discovery,
      richer layouts or material serialization is implied by human acceptance.

      T002's dependency/overlay evidence, T003/T004's CPU identity/sidecar
      evidence, T005/T007's migration/rendering evidence, T008's registry-only
      tests, T009's genuine imported-mesh screenshot/log, and T010's historical
      no-change public-API review retain their original scope. None is recast
      as live save/reload or single-upload proof; those are accepted from
      T011's human receipt. The plan's test-asset location and incomplete
      nullptr comment were reconciled with delivered source/ledger; non-goals
      and accepted limits remain unchanged. PROJECT_STATUS/FEATURES/MILESTONES
      and architecture/issue navigation are synchronized; all pre-M15 milestone
      dependencies are complete without replaying historical implementation.
      This source/ledger review performed no GPU run or historical test replay.
      Delivery: documentary amendment `50edba4` pushed to PR #62, OPEN/unmerged.
      All nine checks in run
      https://github.com/etherhum/aurore-engine-archive/actions/runs/38230977712 pass;
      `gh pr checks 62 --watch --interval 30` exits 0. Exact local state,
      49-fixture, 147-file formatting, 109-link and fresh-checkout receipts are
      retained by 0005:T017 with `validation-evidence-2026-10-12.zip` and
      `ci-evidence-38230977712.zip` in the 0005 bundle. CI builds/tests are
      current documentary delivery evidence, not a substitute for the human
      live/cache attestation or historical capture inspection. T011/T012 and
      M14 are COMPLETE; M15:T001 is next, unapproved/unstarted. Subsequent
      completion receipts do not backdate CI results at `50edba4`.
