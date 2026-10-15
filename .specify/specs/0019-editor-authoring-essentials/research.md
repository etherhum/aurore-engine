# Research: 0019 - Editor authoring essentials

Source baseline: initial facts read 2026-10-14 on `feature/0018-m16-closeout`; **re-verified 2026-10-15 at main `8696fff39af684b41507b05063406ce17084eac4`** by 0019:T000 (corrections and additions in "T000 verification" below). Nothing here is a measurement, a prototype result or an approval; the human disposition lives in the tasks ledger receipt and ADR-0018.

## Reading rules

Facts below cite current source files and are observations only. Every "option" is unselected analysis for T000's human gate. Costs are hypotheses; no benchmark exists. Peer-editor behavior (Unity/Unreal/Godot) and official/library references must be re-researched with URLs and access dates in T000 rather than assumed from this file.

## Source facts (observed 2026-10-14)

### Entities and components

- `engine/ecs/include/aurore/ecs/components.hpp` defines plain-struct components: `Transform` (position, quaternion rotation, nonuniform scale), `RigidBody`, `BoxCollider`, `SphereCollider`, `MeshRenderer` (`assets::AssetId mesh`, `first_index`, non-owning `materials::MaterialInstance* material`). There is no name/label component.
- `engine/scene/include/aurore/scene/hierarchy_components.hpp` defines `Parent` and `Children`; the comment states both are kept mutually consistent only by `Scene::set_parent/clear_parent` and must never be mutated directly. `WorldTransform` is derived, never serialized.
- Entities are `{index, generation}` handles in `ecs::Registry` (ADR-0008); `Registry::valid` rejects recycled handles.

### Scene serialization

- `engine/scene/src/scene.cpp`: `constexpr int kSceneFileVersion = 1`; `save` writes `root["version"]` and `root["entities"]`; `load` fatally rejects any file whose `version` is absent or differs (`Unsupported scene file version`). There is therefore no current forward/backward tolerance: adding a field with unchanged version versus a version bump/migration is a real T000 decision.
- `engine/scene/include/aurore/scene/component_serialization.hpp`: `component_registry()` returns `ComponentTypeEntry {name, has, save, load}` entries (explicit `std::function` adapters, not reflection). `Transform` and `MeshRenderer` have hand-written nlohmann `to_json/from_json`; `MeshRenderer` persists only `mesh` (hex AssetId) and `first_index`, so `material` is `nullptr` after load. Hierarchy is serialized structurally via `parent_ref`.
- Consequence for names/duplicate: a registry-driven copier would copy exactly the serializable set (so a duplicate's `MeshRenderer::material` is null unless explicitly handled), while a custom copier could also copy the non-serialized material pointer. Physics components' serialization status must be checked in T000.

### Editor structure

- `editor/hierarchy_panel.cpp` (202 lines): labels entities as `Entity %u` (index only); creates via `registry.create()` plus `emplace<ecs::Transform>` (root, child and menu paths); delete reparents children to the grandparent (or roots) before `registry.destroy` and clears selection if selected; drag-and-drop reparent via `Scene::set_parent` guarded only against dropping an entity onto itself — **there is no ancestor-cycle guard** (the 2026-10-14 text claiming one was wrong; see [KI-0016](../../../docs/known-issues.md#ki-0016--hierarchy-drag-drop-can-create-parent-cycles)). All these mutations call `Scene`/`Registry` directly: there is no command layer, so undo/redo requires either routing them through one or capturing state around them.
- `editor/main.cpp`: owns `std::unique_ptr<scene::Scene>` and `SelectionState`; initial sample scene creation (root, children, sphere) via `registry().create()`; scene load goes through `load_scene_preserving_selection` (temporary load, prepare callback, commit, `selection.scene_replaced()`).
- `editor/selection_state.hpp`: full `ecs::Entity` plus `scene_epoch` and intent counters; `selected(registry)` clears destroyed/recycled handles; `select`, `clear`, `scene_replaced`, `begin_intent`, `apply_result`. It holds no Registry/Scene observers and nothing serialized. History restoring entities will have to interact with these generation/epoch rules.
- `editor/gizmo.*`, `editor/inspector_panel.*` mutate `Transform` directly (gizmo drag is continuous; Inspector edits are widget-driven), which defines the coalescing problem for history.
- `editor/viewport_panel.*` and `viewport_pick.*` own the camera, the ID-attachment pick path and image-local click admission (ADR-0017); frame selection adds a camera action and must keep input ownership consistent with those rules.

### Assets and bounds

- `engine/assets/include/aurore/assets/mesh_asset.hpp`: `MeshAsset` holds `vertex_buffer`, `index_buffer`, `index_count` only (GPU-resident, no CPU geometry or bounds). `AssetManager` caches by `AssetId`; importer is `gltf_mesh_importer`; procedural meshes are registered separately. Framing therefore needs a new bounds source for both imported and procedural meshes. `MeshRenderer::first_index` slicing means one asset may serve several entities with different index ranges, so per-asset bounds may be a superset of an entity's drawn slice: T000 must decide whether slice bounds matter.
- ADR-0017 (M16) selected GPU-ID picking and rejected CPU geometry retention for picking; whether a small fixed-size bounds record is a materially different cost is a T000 question to put to the human, not assumed.

## Option analysis (unselected)

### Names

| Option | Shape | Consequences (hypotheses) |
|---|---|---|
| N1 | New `Name` component with bounded string, registered in `component_registry()` | Matches existing explicit-registry pattern; requires version/optional-field policy; per-entity storage cost small. |
| N2 | Name stored in a Scene-side map keyed by entity | Avoids a component but splits ownership and must handle generation reuse/deletion; diverges from ECS conventions. |
| N3 | Editor-only name table not in the Scene | Breaks persistence requirement unless serialized separately; rejected on its face by R1 unless T000 reframes. |

Sub-decisions: scene version bump versus optional field; legacy file behavior (current loader rejects unknown version); maximum length, empty/whitespace, uniqueness (unique-required, auto-suffix, or free duplicates), UTF-8 handling, ImGui buffer ownership, default label for unnamed entities (`Entity N` fallback versus generated names at creation).

### Duplicate

| Option | Shape | Consequences |
|---|---|---|
| D1 | Single-entity duplicate; children are not copied; copy attaches as sibling of the source | Simplest; surprising for parents; matches some editors' shallow mode. |
| D2 | Subtree duplicate; hierarchy shape copied with new handles, copy attached as sibling of the source root | Preserves structure; needs mapping old-to-new handles and Parent/Children reconstruction through `Scene::set_parent`. |
| D3 | Subtree duplicate attached under a chosen parent or at root | Same as D2 with destination policy; interacts with selection and drag/drop. |

Sub-decisions: registry-driven serializable copy versus explicit per-component copy; `MeshRenderer` asset reference shared (same `AssetId`, same GPU buffers) versus any deep copy (not applicable to UUID refs); `material` pointer behavior; physics component copy and runtime body ownership (ADR-0013 keeps runtime IDs nonserialized); copy naming; resulting selection (copy root); behavior when the selection's subtree is large (cap?). The parent-child policy is explicitly reserved for human approval by ADR-0016 and spec 0018.

### Undo/redo

| Option | Shape | Consequences |
|---|---|---|
| U1 | Command stack with explicit inverse operations per edit type | Small per-entry memory; each editor mutation must be routed through commands; delete-undo needs captured component data and handle policy. |
| U2 | Whole-scene snapshot per edit (serialize via Scene JSON) | Simple and uniform; memory/time scales with scene size; restores entities with possibly new handles, which invalidates held handles and selection unless remapped; bound likely by count/bytes. |
| U3 | Per-entity subtree snapshots for structural edits plus value commands for transforms | Hybrid; most code. |

Cross-cutting decisions: entity-handle stability on delete/undo (restored entity gets a new generation versus attempting to restore the same slot; the Registry's generation rules may not allow the same handle), command-held handles versus stable authoring IDs (names are not IDs), where history lives and who owns it relative to `main.cpp`'s Scene/SelectionState, memory bound (entries versus bytes), gizmo-drag and Inspector-scrub coalescing rule (begin/end of interaction), whether name/duplicate/reparent are covered in this milestone, redo-clearing, history policy on successful scene replacement (clear is the conservative candidate) and failed load (preserve), and shortcut/menu surface and input ownership with ImGui text input focus.

### Framing

| Option | Shape | Consequences |
|---|---|---|
| F1 | Compute and retain per-asset local AABB at import/procedural registration (small fixed-size record beside `MeshAsset` or in `AssetManager`) | CPU memory of 6 floats per asset (hypothesis); requires importer and procedural paths to compute bounds; stays outside GPU buffers. |
| F2 | Derive bounds on demand from CPU data re-read from the source file | Needs source access at frame time; fails for procedural unless regenerated; rejected unless T000 finds otherwise. |
| F3 | Fixed builtin bounds only | Does not satisfy imported-mesh framing. |
| F4 | GPU reduction/readback of bounds | Adds renderer/readback scope; disproportionate (hypothesis). |

Sub-decisions: world-space bounds from local AABB under nonuniform/reflected parent transforms (transform the eight corners versus conservative sphere), subtree versus single-entity framing, handling of `first_index` slices, fit math (FOV, aspect, near/far, margin), camera animation or immediate set, defined behavior for entities without `MeshRenderer`, and interaction with the 0018 picking snapshot (framing changes the camera used by later frames; the last submitted frame contract still applies).

## Measurement scenarios (to define in T000, none performed)

Candidates only: history memory per entry/bound at representative scene sizes; save/snapshot time for U2; duplicate time for a large subtree; per-asset bounds memory and import-time cost; frame-selection latency. Thresholds must not be invented; record actual hardware/environment and results later.

## Open questions for T000 (human)

1. Name storage form, version policy and uniqueness/length rules.
2. Duplicate: subtree versus single entity, attach location, selection result, physics/material handling.
3. History model, handle policy on restore, ownership/lifetime, memory bound, scene-replacement policy, coverage beyond create/delete/transform.
4. Bounds source/ownership and whether a small retained-bounds record is acceptable under ADR-0011/0017's no-retained-geometry stance.
5. Shortcut/menu surface and input-ownership interaction with text fields and the viewport.

## T000 verification (2026-10-15, main `8696fff3`)

Observations from reading current source; none is a measurement.

- **Handles cannot be resurrected.** `Registry::destroy` bumps the slot generation and pushes the index on a LIFO free list; `create` reuses the most recent free index with the bumped generation. There is no API to create at a given `{index, generation}`; an undone delete therefore yields a new handle, and `valid()` rejects the old one. Any history must remap handles or amend ADR-0008.
- **Serializable set is `Transform` and `MeshRenderer` only.** `RigidBody`, `BoxCollider`, `SphereCollider`, the editor-local `DemoColor` (`editor/viewport_panel.hpp`) and `MeshRenderer::material` are not in `component_registry()`. `Scene::save` enumerates `ecs::View<Transform>` only (KI-0008). A registry-driven copy/snapshot is exactly "what save/reload keeps"; `DemoColor` needs an editor-side copy and physics components are dropped.
- **Loader tolerance.** `Scene::load` throws unless `version == 1`, but iterates `component_registry()` and reads a component only if its key exists; an unknown key in an entity's `components` is ignored and an absent key is skipped. An additive optional `"Name"` entry therefore loads in old files and is ignored by old binaries without a version bump.
- **Hierarchy mutation is append-only.** `Scene::set_parent` appends to the parent's `Children`; delete's reparent-to-grandparent appends children to the grandparent, losing their original order. Restoring sibling order on undo requires clear-and-reappend through the existing API; root order is Registry pool order and is not authored data.
- **Text-input hazards that names introduce.** `gizmo.cpp` reads `ImGuiKey_T/E/R` unconditionally and `main.cpp` closes the editor on `Key::Escape` unconditionally; neither consults `WantTextInput`. Today no text field exists in the editor; a name field makes both reachable.
- **Orbit camera** is a local `OrbitCameraState {target, yaw, pitch, distance}` in `main()` with distance clamped to `[0.5, 50]`; camera far plane is `100`. Frame selection changes only `target`/`distance`.
- **Procedural AssetIds are session-local.** `register_procedural_mesh` mints a fresh id each run; a scene saved in an earlier session references an id that `AssetManager::find` returns `nullptr` for after relaunch, so a framing no-bounds fallback is reachable in normal use.
- **Bounds sources.** The glTF importer already builds a `std::vector<Vertex>` of positions in `import_gltf_mesh`; the four `MeshAsset{...}` construction sites are the importer, the editor cube and the `pbr_demo`/`physics_demo`/`scene_demo` samples. No `Aabb` type exists in `engine/core`.
- **Peer-editor references** with access date 2026-10-15 are listed in ADR-0018; Godot `Node.duplicate` documents recursive child copying, Godot `UndoRedo` documents `MERGE_ENDS`/`max_steps`, Unity `Undo` documents delta stacks with mouse-down group splitting and recreate-on-undo of destroyed objects.

## References

- [Spec](spec.md), [plan](plan.md), [tasks](tasks.md).
- [ADR-0008 ECS storage](../../../docs/decisions/ADR-0008-ecs-storage.md), [ADR-0009 scene serialization/hierarchy](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md), [ADR-0010 editor architecture](../../../docs/decisions/ADR-0010-editor-architecture.md), [ADR-0011 asset identity](../../../docs/decisions/ADR-0011-asset-identity.md), [ADR-0016 scene-authoring priority](../../../docs/decisions/ADR-0016-scene-authoring-priority.md), [ADR-0017 viewport picking](../../../docs/decisions/ADR-0017-viewport-picking.md).
- [0018 viewport selection](../0018-editor-viewport-selection/spec.md) for the shared-selection and picking contracts this feature builds on.
