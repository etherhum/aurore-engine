# Aurore Engine — Project Status

Last updated: 2026-09-18

## Roadmap change (2026-09-18, M14 close)

M14 (Phase 12a — Asset Pipeline Foundation) closed (DONE). Convergence
(T012) confirms implementation matches spec/plan/tasks with no
unexplained deviations: `assets::AssetId`/`AssetMetadata`/`AssetManager`
built exactly per plan.md's module layout (`engine/assets`, new),
`tinygltf`'s glTF 2.0 mesh importer reads POSITION + index data
(corrected from plan.md's original position+normal+UV assumption once
the actual integration target's - the editor/`scene_demo` - true
vertex layout was checked), `ecs::MeshRenderer` now carries an
`assets::AssetId` (human-approved, replacing its opaque buffer-id
fields outright) and is serializable (closing M11/M13's long-
documented gap), and the editor's demo scene renders a real, committed
`.glb` file via `AssetManager` (T009's concrete demonstrable proof).
`git diff --stat` confirms zero changes to `engine/rhi`/
`engine/render_graph`/`engine/materials` across the whole milestone -
the first milestone since M2 not needing a human-approved RHI/render-
graph addition. 674 assertions / 135 test cases (up from 624/119 at
M13's close). One acknowledged, undischarged verification gap: the
save/reload half of T011's full workflow was argued correct by
construction rather than re-verified via a live UI click-through (see
`MILESTONES.md`'s M14 entry and tasks.md's T011 as-built note for the
full reasoning) - flagged for the human to spot-check if firmer
confidence is wanted. See `MILESTONES.md`'s M14 entry for the full
as-built summary and `FEATURES.md`'s F14xx entries.

## Roadmap change (2026-09-16, M14 start)

M14 (Phase 12a — Asset Pipeline Foundation) spec/plan/research/tasks
written the same day M13 closed. `ROADMAP.md`'s one-line Phase 12
("importers, UUIDs, dependency graph, cook") is split into **Phase
12a** (this milestone: asset UUIDs + JSON sidecar metadata, a glTF 2.0
mesh importer via new dependency `tinygltf`, and closing M11/M13's
long-documented `MeshRenderer`-serialization gap) and **Phase 12b**
(dependency graph, a cook/offline-processing step, texture-asset
UUIDs, hot-reload — deferred, unscheduled), mirroring the Phase 4/4b,
8/8b, and 11a/11b split precedent. Three decisions human-approved
2026-09-16: (1) **`tinygltf` via vcpkg** as the glTF parsing library —
depends only on `nlohmann-json`/`stb`, both already vendored (zero new
transitive dependency surface); (2) **UUID + JSON sidecar**
(`<source>.meta.json`) as the asset-identity model, mirroring this
project's own M11 `nlohmann-json` precedent rather than a central
registry; (3) **`ecs::MeshRenderer` gains an `assets::AssetId` field**,
replacing its existing opaque buffer-id fields outright — a real public
API change, and a new `engine/ecs` → `engine/assets` module dependency
(the same kind M6 already established for `::material`). See
`.specify/specs/0014-asset-pipeline-foundation/` for full spec/plan/
research and tasks.md's T001 for the approval record.

## Roadmap change (2026-09-14, M13 start)

M13 (Phase 11b — Editor Inspector & Gizmos) spec/plan/research/tasks
written and human-approved the same day M12 closed. Three decisions
confirmed: (1) **ImGuizmo via vcpkg** (depends only on `imgui`, already
present since M12) as the viewport's transform-manipulation gizmo
library — "for now," a custom gizmo implementation remains a possible
future reconsideration, not ruled out permanently; (2) **hand-written
per-component `draw_inspector` functions + an explicit registry**,
structurally separate from M11's serialization registry, not a
reflection system — the third consecutive milestone (M10, M11, M12) to
reconfirm this non-goal; (3) **entity create/delete/reparent included
in this milestone** (not deferred to a further Phase 11c) — completes
`ROADMAP.md`'s long-standing "create/edit/save a scene" vertical slice.
See `.specify/specs/0013-editor-inspector-gizmos/` for full spec/plan/
research and tasks.md's T001 for the approval record. Human-approved
2026-09-14.

## Roadmap change (2026-09-11, M12 start)

`ROADMAP.md`'s Phase 11 ("Editor — viewport, hierarchy, inspector,
gizmos — treated as its own product") split into **Phase 11a — Editor
Shell** (this milestone: dedicated editor executable, viewport,
hierarchy panel, load/save UI) and **Phase 11b — Editor Inspector &
Gizmos** (deferred, not yet spec'd), mirroring the Phase 4/4b and 8/8b
splitting precedent — both halves are concrete, independently-
demonstrable bodies of work, not a deferral of uncertain-need work.
M12 (Phase 11a) spec/plan/research/tasks written and human-approved the
same day M11 closed. Three decisions confirmed: (1) **Dear ImGui via
vcpkg** (`imgui[vulkan-binding,win32-binding,docking-experimental]`) as
the engine's first UI toolkit — the de facto standard for engine-
internal tool UI, a solved/non-differentiating problem per this
project's own `nlohmann-json`/`spdlog`/`glm` precedent of not
reinventing commodity infrastructure; (2) **a new, separate `editor/`
executable** (mirrors `samples/`), not an edit/play-mode toggle inside
the engine runtime — no existing runtime/mode architecture to extend,
and inventing one un-scoped would be speculative ahead of a shippable-
game milestone; (3) the Phase 11a/11b split itself. See
`.specify/specs/0012-editor-shell/` for full spec/plan/research and
tasks.md's T001 for the approval record. Human-approved 2026-09-11.

## Roadmap change (2026-09-11, M11 start)

M11 (Phase 10 — Scene System) spec/plan/research/tasks written and
human-approved the same day M10 closed. Three decisions confirmed:
(1) **JSON via the already-linked `nlohmann-json` dependency** as the
engine's first serialization format (no new dependency) — the
industry-standard, diffable, VCS-friendly choice for editor-facing
scene files, matching Unity's/Godot's own documented rationale; (2)
**`Parent`+`Children` component pair** for the scene graph (not
`Parent`-only) — O(1) child enumeration, needed for Phase 11 Editor's
imminent hierarchy-panel requirement; (3) **hand-written per-component
`to_json`/`from_json` + an explicit component-type registry**, not a
reflection/introspection system — matches this project's existing
hand-written-per-type style, revisitable once Phase 11's editor
inspector has its own concrete reflection requirement.
`MeshRenderer` is deliberately excluded from serialization this
milestone (no asset-UUID system exists until Phase 12) — a documented
gap, not an oversight; the sample proof (T007) uses a `Transform`-only
hierarchy instead. See `.specify/specs/0011-scene-system/` for full
spec/plan/research and tasks.md's T001 for the approval record.
Human-approved 2026-09-11.

## Roadmap change (2026-09-11, M10 close)

M10 (Phase 9 — ECS) closed (DONE). Convergence (T012) confirms
implementation matches spec/plan/tasks with no deviations: `Entity`/
`SparseSet<T>`/`Registry`/`View<Ts...>` built from scratch exactly per
plan.md's module/data layout, `Transform`/`MeshRenderer` components
added (R7), `engine/ecs` confirmed to have zero dependency on
`engine/rhi`/`engine/render_graph` (R6 — `git diff --stat` against
those modules shows no changes this milestone; `MeshRenderer` stores
opaque `std::uint64_t` buffer ids, not `rhi::BufferHandle`, precisely
to preserve this), deferred-destruction discipline (R5) confirmed by
construction + targeted tests, and `samples/pbr_demo` migrated to be
ECS-backed (R7's demo/proof) with a real-hardware run confirming no
visual regression against the M7 baseline screenshot. 556 assertions /
102 test cases (from M9's 439/80). See `MILESTONES.md`'s M10 entry for
the full as-built summary and `FEATURES.md`'s F10xx entries.

## Roadmap change (2026-09-10, M10 start)

M10 (Phase 9 — ECS) spec/plan/research/tasks written and human-approved
the same day M9 closed. Three decisions confirmed: (1) storage model is
**sparse-set-per-component** (EnTT-shaped), not archetype/table — a fit
judgment for this project's near-term profile (editor-driven component
add/remove churn favored over massive-entity-count dense-iteration
throughput), not a general performance claim, revisitable per
research.md's future-reconsideration criteria; (2) **build a minimal
ECS from scratch** rather than vendor EnTT (a new-major-dependency
question per AGENTS.md Section 7) — both paths were legitimate per
this project's own precedent (build-it-ourselves ethos vs. avoiding
re-deriving correctness-hazard-prone sparse-set/versioning code), human
confirmed the from-scratch recommendation; (3) a `Parent`/hierarchy
component is deferred to Phase 10 (Scene System), not included in
Phase 9's initial component set. See `.specify/specs/0010-ecs/` for
full spec/plan/research and tasks.md's T001 for the approval record.
Human-approved 2026-09-10.

## Roadmap change (2026-09-10, M9 close)

M9 (Phase 8b — Shadows) closed (DONE). Convergence (T017) reconfirms
both decisions from the 2026-08-28 entry below now that implementation
is complete: (1) the depth-only offscreen render target RHI/render-
graph addition was implemented exactly as approved, purely additively;
(2) point-light and spot-light shadow casting remain deferred to a
future fast-follow milestone — not yet numbered/scheduled, no ADR or
roadmap phase assigned yet, tracked only as a known gap (`MILESTONES.md`
M9 entry's "Known risks"). `ROADMAP.md`'s Phase 8b entry updated to
reflect M9's actual (not just planned) scope. See `MILESTONES.md`'s M9
entry for the full as-built summary, including two real bugs found and
fixed along the way (a pre-existing M8 clustered-light-culling Y-flip
bug, and a zero-sized-window crash unrelated to shadows).

## Roadmap change (2026-08-28)

M9 (Phase 8b — Shadows) spec/plan/research/tasks written and
human-approved. Two decisions confirmed: (1) the engine's first
depth-only offscreen render target capability is added to the RHI and
render graph (`ImageDesc::array_layers`, depth-only
`GraphicsPipelineDesc`/`begin_rendering` mode, render-graph layer-write/
array-read resource access) — purely additive, no existing
graphics-pipeline API used by prior samples changes, larger surface
than M8's compute-pipeline addition but following the same "flag for
human approval before implementation" precedent (AGENTS.md Section 7);
(2) point-light and spot-light shadow casting is deferred to a future
fast-follow milestone (not yet numbered/scheduled) — M9 implements
cascaded shadow maps for the directional light only. See
`.specify/specs/0009-shadows/` for full spec/plan/research and
tasks.md's T001 for the approval record. Human-approved 2026-08-28.

## Roadmap change (2026-08-27)

Phase 8 ("Lighting") split into **Phase 8** (multi-light storage +
culling, e.g. clustered/tiled forward shading) and **Phase 8b**
(Shadows — shadow mapping techniques), with Phase 8b deferred until
after Phase 8's multi-light model exists. Rationale: same as the
Phase 4/4b split precedent below — multi-light storage/culling and
shadow mapping are each substantial enough to warrant their own
scoped milestone (M8, M9) rather than one giant "Lighting" milestone
mixing two different, individually-reviewable bodies of work. Neither is
speculative — both are real, already-planned work from the original
Phase 8 scope; this is a sequencing/scoping split, not a deferral of
uncertain-need work (unlike Phase 4b). Human-approved 2026-08-27.

## Roadmap change (2026-08-26)

Phase 4 ("GPU Resource System deepening") split into **Phase 4**
(Resource Lifetime Correctness — safe bindless slot reuse under
in-flight command buffers, resolves TD-0002) and **Phase 4b** (GPU
Resource Streaming — staging at scale, async transfer queue), with
Phase 4b deferred to after Phase 7 (PBR). Rationale: TD-0002 and
`MILESTONES.md` (M3 entry) already documented that Phase 6 (Materials)
cannot safely create/destroy textures at runtime without this fix — it
is a real, diagnosed dependency, not a nice-to-have. Streaming/async
transfer, however, have no concrete use case yet (engine has exactly
one static texture and one static mesh) and would be speculative,
unvalidatable engineering built ahead of need — same rationale
previously applied to job-system v0 (simple thread pool) and to
rejecting `VK_EXT_descriptor_heap` in M3. The original Phase 4 wording
conflated these two very different kinds of work; splitting them
resolves this without skipping either. See architect review
(2026-08-26; no ADR filed — recorded here per `ROADMAP.md`'s "minor
reorderings via git blame + PROJECT_STATUS note" rule; this does not
reverse ADR-0006 territory — no synchronization-ownership change, only
resource create/destroy lifetime scope). Human-approved 2026-08-26.

## Current milestone

M14 — Asset Pipeline Foundation (Phase 12a) — DONE (2026-09-18). See
`MILESTONES.md`'s M14 entry for the full as-built summary. This closes
`ROADMAP.md`'s Phase 12a; Phase 12b (dependency graph, cook step,
texture-asset UUIDs, hot-reload) remains unscheduled. Next milestone
not yet spec'd - requires a fresh spec/plan/research/tasks pass and
human approval before starting (AGENTS.md Section 1), not yet begun.

## Current feature

None in progress - M14 (0014-asset-pipeline-foundation) is complete.
Awaiting the next milestone's spec to be written and human-approved
before a new feature begins.

## Current task

None in progress. See "Next allowed tasks" below.

## Note on T004/T004b's manual-verification approach (2026-09-15/16)

Both tasks needed real, interactive mouse-drag verification (does the
gizmo actually drag correctly, does the camera orbit feel right).
This agent's own screen-automation attempts (blind `SetCursorPos`/
`mouse_event` clicks) proved unreliable - imprecise coordinate mapping
caused at least one misclick to land on an unrelated desktop
application instead of the editor window. Rather than continue
automating unreliably (with a real risk of interacting with the
human's other open applications), verification was handed to the
human directly, across two rounds of feedback that surfaced and led to
fixing four real bugs (see tasks.md's T004/T004b as-built notes for
the full list: a pre-existing viewport-window-collapse bug unmasked by
this session's `imgui.ini` deletion, a leftover M12 demo animation
fighting with gizmo edits, an inverted-and-distorting gizmo drag from
an un-accounted-for Vulkan Y-flip, and inverted camera-orbit axes).
This - human-in-the-loop interactive verification instead of automated
screenshots - is the intended pattern for any future editor-UI task
this agent cannot reliably click through itself.

## Note on demos (human guidance, 2026-09-09)

Per-task self-demos are not warranted mid-milestone — visual/RenderDoc
demonstration is reserved for milestone completion (AGENTS.md Section
3bis's intent), not individual tasks. Verification for in-progress
tasks is build/test/real-hardware-run based (rebuild success, `ctest`
pass count, zero Vulkan validation errors on a real-hardware run).

## Completed milestones

- M0 — Project Foundation (2026-08-18).
- M1 — Platform Layer (2026-08-18). See git history / MILESTONES.md for
  detail.
- M2 — Vulkan RHI (2026-08-25). See `MILESTONES.md` for detail.
- M3 — Rendering Foundation (2026-08-25). See `MILESTONES.md` for
  detail.
- M4 — Resource Lifetime Correctness (2026-08-26). See `MILESTONES.md`
  for detail.
- M5 — Shader System (2026-08-27). Adopted Slang (ADR-0007) for
  build-time Slang-to-SPIR-V compilation, reflection-driven
  descriptor-layout validation, permutations, caching, and Debug-only
  hot reload. Two real Slang-specific bugs found and fixed during
  manual validation (matrix `mul()` operand order; hot-reload
  thread-affinity/TDR risk) — see `MILESTONES.md` for detail.
- M6 — Materials (2026-08-27). New `engine/materials/` module
  (`MaterialInstance`, `MaterialParams`, `MaterialSlotAllocator`)
  backed by a single fixed-capacity GPU storage buffer indexed by a
  `material_index` push constant field. Runtime create/destroy reuses
  M4's `DeferredDeletionQueue` unmodified; any new Vulkan descriptor
  binding stays hand-maintained, validated against shader reflection
  (mirrors M5 T015). Two real Vulkan validation issues found and fixed
  while adding the second descriptor binding — see `MILESTONES.md` for
  detail.
- M7 — PBR (2026-08-27). Cook-Torrance BRDF (GGX/Smith/Schlick +
  Lambertian diffuse) implemented in `textured_mesh.frag.slang`,
  finally consuming M6's `MaterialParams::roughness`/`::metallic`. One
  hardcoded directional light + constant ambient via a new `LightParams`
  uniform buffer (`Device::update_light`) — explicit Phase 8 boundary
  (no multi-light/clustered/shadows). Approximated ACES tone mapping.
  New `samples/pbr_demo` (6-sphere roughness x metallic grid) confirms
  physically correct BRDF behavior on real hardware — see
  `MILESTONES.md` for detail.
- M8 — Lighting (2026-08-27). Replaced M7's single-instance
  `LightParams` with a GPU-resident `LightData` storage buffer
  (directional + point, `kMaxLights = 64`) and clustered forward-shading
  culling: engine's first compute pipeline (human-approved new RHI
  public API) plus `light_culling.comp.slang` (16x9x24 screen-tile x
  logarithmic-depth grid). `textured_mesh.frag.slang` extended with
  real per-cluster lookup/multi-light BRDF accumulation and a
  `DEBUG_HEATMAP` debug permutation. New `samples/lighting_demo`
  (32 animated point lights). Two real bugs found and fixed
  (`push_constants()`'s hardcoded graphics-stage flags never exercised
  with a compute pipeline; cluster/light-index buffers needed to be
  host-visible/zero-initialized for samples that never dispatch
  culling). Explicit Phase 8b boundary — no shadow mapping. See
  `MILESTONES.md` for detail.
- M9 — Shadows (2026-09-10). Cascaded shadow maps (4 cascades) for the
  directional light: new `engine/shadows/` module (pure, unit-tested
  cascade split/view-projection math), the engine's first depth-only
  offscreen render target capability (human-approved new RHI public
  API — `ImageDesc::array_layers`, `GraphicsPipelineDesc::depth_only`,
  `CommandList::begin_shadow_rendering()`), a device-owned shadow map
  image array + `ShadowCascadeData` buffer, and
  `textured_mesh.frag.slang` extended with per-fragment cascade
  selection + 3x3 hardware PCF + slope-scaled bias/normal offset,
  gated behind a new `ENABLE_SHADOWS` shader permutation (`Key::G`
  toggle in `samples/lighting_demo`, which also gained a ground
  plane). Point/spot-light shadows explicitly deferred (non-goal,
  research-backed). Three real bugs found and fixed during manual
  verification: a pre-existing M8 clustered-light-culling Y-flip bug
  (cluster AABBs built with an unflipped view-space Y axis, causing
  wrong-cluster light-list reads — present since M8, only exposed by
  M9's ground plane), a ground-plane texture-tiling issue initially
  mistaken for the same bug, and an unrelated zero-sized-window crash.
  See `MILESTONES.md` for detail.
- M10 — ECS (2026-09-11). New `engine/ecs/` module built entirely
  from scratch (human-approved 2026-09-10: sparse-set-per-component
  storage, not archetype/table; no EnTT vendoring) - `Entity` handle,
  paged `SparseSet<T>`, `Registry` (recycling + type-erased
  per-component pools), `View<Ts...>` query mechanism, and the first
  two real components (`Transform`, `MeshRenderer`). Confirmed zero
  dependency on `engine/rhi`/`engine/render_graph` (R6) -
  `MeshRenderer` stores opaque `std::uint64_t` buffer ids rather than
  `rhi::BufferHandle`. `samples/pbr_demo` migrated to be ECS-backed,
  verified visually unchanged against the M7 baseline on real
  hardware. See `MILESTONES.md` for detail.
- M11 — Scene System (2026-09-11). New `engine/scene/` module:
  `Parent`/`Children` hierarchy components (human-approved 2026-09-11:
  component pair, not `Parent`-only), `WorldTransform` computed every
  frame by a depth-first propagation system (`Transform` is now the
  parent-relative local transform), hand-written `Transform`
  `to_json`/`from_json` + an explicit component-type registry
  (human-approved: not a reflection system), and `Scene::save`/`load`
  via JSON (human-approved: the already-linked `nlohmann-json`
  dependency, no new dependency) with file-local sequential entity IDs
  (not raw `Entity` handles, unstable across a round-trip). New
  `samples/scene_demo` (a 5-cube animated hierarchy) proves
  `WorldTransform`-driven rendering and a real save/load round-trip via
  new `Key::J`/`Key::K` bindings; `MeshRenderer` is deliberately not
  serialized this milestone (no asset-UUID system until Phase 12) - a
  documented gap. See `MILESTONES.md` for detail.
- M12 — Editor Shell (2026-09-14). New, dedicated `editor/` executable
  (mirrors `samples/`, not an edit/play-mode toggle inside the engine
  runtime) - the engine's first GUI editor. Dear ImGui via vcpkg
  (human-approved first UI toolkit), a viewport panel rendering a
  `Scene` into an owned offscreen color+depth image pair (via a new,
  human-approved `CommandList::begin_offscreen_rendering()`,
  discovered mid-milestone to be a real architecture gap - there was no
  existing way to render color into an arbitrary owned image), a
  read-only hierarchy panel, and load/save UI. `ROADMAP.md`'s Phase 11
  split into 11a (this milestone) and 11b (M13). One real bug found and
  fixed: Dear ImGui's Win32 backend unconditionally sets
  `ImGuiBackendFlags_PlatformHasViewports`, making `ImGui_ImplVulkan_
  Init()` assert - fixed by explicitly clearing the flag. See
  `MILESTONES.md` for detail.
- M13 — Editor Inspector & Gizmos (2026-09-16). Completes `ROADMAP.md`'s
  "create/edit/save a scene" vertical slice (Phase 11, both halves).
  Inspector panel (`editor/inspector_panel.hpp`/`.cpp`) editing the
  selected entity's `Transform`; viewport gizmos (`editor/gizmo.hpp`/
  `.cpp`, new `imguizmo` dependency) with parent-relative world-to-
  local write-back; an orbit camera controller (added mid-session,
  human-approved - a real gap the original spec never addressed,
  `engine/platform`'s first scroll-wheel input support); hierarchy
  panel entity create/delete-with-child-reparenting/drag-and-drop
  reparenting. Four real bugs found and fixed during human-in-the-loop
  manual verification (this agent's own screen-automation attempts
  proved unreliable and were abandoned): a pre-existing (since M12)
  Viewport-window auto-collapse bug on a fresh `imgui.ini`-less launch,
  a leftover M12 demo animation fighting with gizmo edits, an
  inverted/distorting gizmo drag from an unaccounted-for Vulkan Y-flip
  reaching ImGuizmo, and inverted camera-orbit axes. See
  `MILESTONES.md` for detail.
- M14 — Asset Pipeline Foundation (2026-09-18). New `engine/assets`
  module: `assets::AssetId` (128-bit UUID), `assets::AssetMetadata`
  (`.meta.json` sidecar, human-approved UUID+JSON-sidecar identity
  model), a glTF 2.0 mesh importer (human-approved `tinygltf`
  dependency, zero new transitive dependency surface), and
  `assets::AssetManager` (`AssetId -> MeshAsset` cache).
  `ecs::MeshRenderer`'s opaque buffer-id fields replaced outright with
  a single `assets::AssetId` (human-approved), migrated across
  `pbr_demo`/`scene_demo`/the editor, and made serializable - closing
  M11/M13's long-documented gap. The editor's demo scene now renders a
  real, committed `.glb` file (`assets/sphere.glb`, CC0) via
  `AssetManager`. Seven real, unplanned issues found and fixed along
  the way (a stale vcpkg registry hash, a wrong vertex-layout
  assumption in this milestone's own plan, a rejected first test-asset
  candidate that was itself a cube, a shared-buffer migration subtlety
  in `pbr_demo`, a real `DemoColor` regression bug, and a tiny-CAD-
  units scale issue) - see `MILESTONES.md` for the full list. Zero
  changes to `engine/rhi`/`engine/render_graph`/`engine/materials` -
  the first milestone since M2 not needing a human-approved RHI/
  render-graph addition. One acknowledged verification gap: the save/
  reload half of the full workflow was argued correct by construction,
  not re-verified via a live UI click-through. See `MILESTONES.md` for
  detail.

## Blockers

None currently open. Resolved (2026-08-27): GitHub-hosted Actions
runners (`windows-latest`) became unusable on this account ("recent
account payments have failed or your spending limit needs to be
increased" — GitHub Actions billing error, unrelated to code).
Resolved by registering a self-hosted Windows runner on the primary
dev machine and pointing `.github/workflows/ci.yml` at it instead —
see `docs/setup/self-hosted-runner.md` for the full setup/
troubleshooting record. All 5 CI checks (clang/msvc x debug/release,
clang-format) verified green on the self-hosted runner (PR #22).

## Known bugs

None currently open. See `docs/known-issues.md`.

## Technical debt

See `docs/technical-debt.md`. TD-0001 RESOLVED via ADR-0006
(2026-08-18). TD-0002 RESOLVED (2026-08-26) via spec 0004's
`DeferredDeletionQueue`. No open technical debt items currently. Note
(not yet a tracked debt item): the shared push-constant struct used by
`textured_mesh.vert/frag.slang` and its samples is now at Vulkan's
128-byte guaranteed-minimum ceiling (M8) — the next feature needing a
new per-draw field must use a uniform/storage buffer instead.

## Active architectural decisions

ADR-0001 (C++23/platform), ADR-0002 (build/deps), ADR-0003 (RHI
abstraction), ADR-0004 (physics backend: Jolt), ADR-0005 (AI workflow),
ADR-0006 (Render Graph owns synchronization, now implemented by M3's
render graph v0). ADR-0007 (shading language: Slang, 2026-08-26, for
M5's shader system). Plus M1's two decisions (job system v0 = thread pool;
logging = spdlog), M2's two decisions (VMA for GPU memory allocation;
swapchain recreation in scope for M2), M3's three decisions
(stb_image for texture loading; classic Descriptor Indexing over
`VK_EXT_descriptor_heap`; cube as first textured mesh), a post-M3
fast-follow decision (2026-08-26): adopt **glm** to replace M3's
hand-rolled `engine/core/include/aurore/core/math.hpp`, with
`Vec3`/`Mat4` kept as thin aliases so call sites were unaffected, and
M8's human-approved architecture change (2026-08-27): add the engine's
first compute pipeline capability to the RHI/render graph (purely
additive, no existing graphics-pipeline API changed) — see
`.specify/specs/0008-lighting/spec.md`'s "Architecture decision
requiring human approval" section and `MILESTONES.md`'s M8 entry.
M9's human-approved architecture change (2026-08-28): add the engine's
first depth-only offscreen render target capability to the RHI/render
graph (`ImageDesc::array_layers`, `GraphicsPipelineDesc::depth_only`,
`CommandList::begin_shadow_rendering()`, render-graph `Usage::
DepthAttachmentLayer`/`SampledArray`) — purely additive, no existing
graphics-pipeline API changed, larger surface than M8's compute-
pipeline addition but following the same precedent — see
`.specify/specs/0009-shadows/spec.md`'s "Architecture decision
requiring human approval" section and `MILESTONES.md`'s M9 entry.

## Performance baseline

- `docs/performance/job-system-baseline.json` — job system array-sum
  benchmark (M1), ~3.4x speedup vs single-threaded on the dev machine.
- `docs/performance/renderdoc/triangle_demo_frame1257.rdc` — M2
  RenderDoc frame capture of `samples/triangle_demo`.
- `docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc` — M3
  RenderDoc frame capture of `samples/textured_mesh_demo`.
- `docs/performance/renderdoc/materials_demo_two_materials_screenshot.png`
  — M6 manual-verification screenshot of `samples/textured_mesh_demo`
  extended with two distinct materials sharing one pipeline.
- `docs/performance/renderdoc/pbr_demo_roughness_metallic_grid_screenshot.png`
  — M7 manual-verification screenshot of `samples/pbr_demo` (6-sphere
  roughness x metallic grid), confirming physically correct BRDF
  behavior.
- `docs/performance/renderdoc/lighting_demo_clustered_culling_screenshot.png`
  — M8 manual-verification screenshots (two captures ~2s apart) of
  `samples/lighting_demo`, proving live, non-uniform, animated
  per-cluster light culling.
- `docs/performance/renderdoc/lighting_demo_cluster_heatmap_screenshot.png`
  — M8 per-cluster light-count heatmap (`H` key toggle in
  `samples/lighting_demo`), showing real per-cluster count variation.
- `docs/performance/renderdoc/lighting_demo_shadows_on_screenshot.png` /
  `lighting_demo_shadows_off_screenshot.png` — M9 manual-verification
  screenshots of `samples/lighting_demo` with cascaded shadow mapping
  toggled via `Key::G` (T013/T016), confirming clean rendering (zero
  Vulkan validation errors) and the T014 fixes (ground plane texture
  tiling, M8 cluster Y-flip bug) hold.
- `docs/performance/renderdoc/pbr_demo_ecs_migration_screenshot.png` —
  M10 manual-verification screenshot of the ECS-backed
  `samples/pbr_demo` (T011), confirming the identical 6-sphere
  roughness x metallic grid as M7's baseline screenshot above - no
  visual regression from the data-source migration to `engine/ecs`.
- `docs/performance/renderdoc/scene_demo_hierarchy_screenshot.png` —
  M11 manual-verification screenshot of `samples/scene_demo` (T009): a
  5-cube hierarchy (root + 3 children + 1 grandchild) rendering with
  distinct per-entity colors at correct composed world positions,
  confirming `WorldTransform` propagation and a real `Scene::save`/
  `load` round-trip (`Key::J`/`Key::K`) both work correctly on real
  hardware with zero Vulkan validation warnings.
- `docs/performance/renderdoc/editor_inspector_gizmos_t004_gizmo_screenshot.png`
  — M13 manual-verification screenshot (T004) of the editor's Viewport
  panel rendering correctly post-fix (does not itself show the gizmo -
  capturing that requires a live mouse selection this agent cannot
  reliably automate; see below for a screenshot that does).
- `docs/performance/renderdoc/editor_inspector_gizmos_t005_hierarchy_gizmo_screenshot.png`
  - M13 manual-verification screenshot (T005): Entity 0 selected in the
  Hierarchy panel, its `Transform` shown in the Inspector panel, and
  the translate gizmo mid-manipulation visible in the Viewport -
  confirms R1/R2/R3's inspector/gizmo/hierarchy-selection integration
  all working together correctly.
- `docs/performance/renderdoc/editor_asset_pipeline_t009_real_gltf_mesh_screenshot.png`
  — M14 manual-verification screenshot (T009): the editor's demo scene
  rendering a real, committed `.glb` file (`assets/sphere.glb`) via
  `AssetManager` alongside the pre-existing hardcoded cube hierarchy -
  the sphere renders as a genuinely round shape, visually distinct
  from every cube in the scene, confirming the glTF mesh importer/
  `AssetManager`/`MeshRenderer` migration all work together correctly
  on real hardware with zero Vulkan validation warnings.

## Next allowed tasks

M13 (0013-editor-inspector-gizmos) is complete (T001-T008 all done).
M14 (0014-asset-pipeline-foundation) is complete (T001-T012 all done,
DONE 2026-09-18). Next milestone (Phase 12b or the next `ROADMAP.md`
phase) not yet spec'd - requires a fresh spec/plan/research/tasks pass
and human approval before starting (AGENTS.md Section 1), not yet
begun.
