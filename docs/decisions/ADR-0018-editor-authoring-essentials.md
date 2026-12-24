# ADR-0018: Editor authoring essentials — names, duplicate, history, framing

Status: ACCEPTED (2026-10-15) — human architecture decision: all five proposed per-area options were approved exactly as the recommended packet (see the [0019:T000 receipt](../../.specify/specs/0019-editor-authoring-essentials/tasks.md#t000-architecture-approval-receipt)). Implementation/acceptance/publication state is owned by the 0019 task ledger; no implementation, runtime result or measurement is claimed by this decision. The 256-entry/~16 MiB bound, the 1.15 framing margin and all cost figures are unmeasured initial constants.
Amended 2026-12-24 by [ADR-0054](ADR-0054-editor-interface.md): sections 1 and 3 (keys, Escape), from 0051:T005 and T007.
Owning task: [0019:T000](../../.specify/specs/0019-editor-authoring-essentials/tasks.md#atomic-tasks), sole draft [PR #94](https://github.com/etherhum/aurore-engine-archive/pull/94).
Approval evidence: selections `names` = Approve additive Name, version stays 1; `duplicate` = Approve subtree duplicate (D2); `history` = Approve U3 command+snapshot history; `framing` = Approve retained AABB on MeshAsset; `surface` = Approve shortcuts + Hierarchy entries/buttons, given after reviewing this packet in draft PR#94 at `a849d02e1961d4fbd0d9b6fa31fdefa68cb59d05`. Product approval alone did not supply them.
Amends (accepted; only at the clauses below): ADR-0009 (additive component entries), ADR-0010 (editor-local history/entity operations and shortcut input gating), ADR-0011 (bounds metadata on `MeshAsset`) — each carries a dated amendment section. ADR-0008 (ECS storage), ADR-0003 (RHI) and ADR-0017 (picking) are unchanged.

## Context

The editor creates, deletes, reparents and edits entities by mutating `Scene`/`Registry` directly from Hierarchy, Inspector and gizmo code; entities have no name (`Entity %u` label); a scene file stores `Transform` and `MeshRenderer` per entity under version `1`; `MeshAsset` is GPU-only with no CPU bounds; `SelectionState` (ADR-0017) is the single selection authority with generation/scene-epoch guards. Product scope (names, duplicate, frame selection, undo/redo for create/delete/transform) is approved by ADR-0016; the technical design is not.

## Problem

Choose designs for four areas without weakening ECS handle safety, the serialization contract or the shared-selection/picking contracts, and without a generic reflection/command framework.

## Options and proposal (recommended option first in each area)

### 1. Names and serialization

| Option | Shape | Consequence |
|---|---|---|
| **N1a (proposed)** | New `ecs::Name { std::string value; }` registered as a `"Name"` entry in `component_registry()`; **scene version stays `1`**, the entry is optional. | Old files load unchanged (the loader only reads registry-named keys; absent key = unnamed). A file written with names and loaded by an older binary drops names silently (unknown keys are ignored by the current loader). No migration code. |
| N1b | Same component, **version bump to 2**; loader accepts 1 and 2. | Old binaries reject new files explicitly; adds the first migration/version-branch path that ADR-0009 deliberately has not built ("version checking alone is not migration support"). |
| N2 | Scene-side map entity→name. | Splits ownership from ECS conventions; must track generation reuse. Rejected. |
| N3 | Editor-only table. | Cannot persist (R1). Rejected. |

Sub-policy (proposed with N1a): unnamed entities keep the existing fallback label `Entity <index>`; creation sites assign **no** name. One validation owner, `ecs::normalize_name(std::string_view)`, used by Inspector commit and loader: trim ASCII whitespace, drop control characters, reject invalid UTF-8 (result empty), truncate to **63 bytes at a code-point boundary**; empty result means "remove the `Name` component" (unnamed). Duplicate names are allowed (names are display data, never identity). A loader encountering a non-string or invalid name logs a warning and loads the entity unnamed; a non-string is not a load error. The Inspector commits on `IsItemDeactivatedAfterEdit` (one validation, one history entry later).

Required companion fix inside T001: gizmo `T/E/R` shortcuts and Main's unconditional `Escape`→close are gated off while `ImGui::GetIO().WantTextInput` — today typing in any text field would switch gizmo mode and Escape would close the editor.

### 2. Duplicate and the parent-child policy

| Option | Shape | Consequence |
|---|---|---|
| D1 | Single entity; children are not copied. | Smallest; a duplicated parent silently loses its content. |
| **D2 (proposed)** | **Subtree duplicate**: the selected entity and all descendants; the copy root becomes a new last child of the source's parent (or a root); Parent/Children rebuilt only through `Scene::set_parent`; selection moves to the copy root. | Matches Godot's documented recursive `Node.duplicate` ("children copied from the original, recursively"); structure preserved; no Scene API change. Sibling position is "end of siblings" because `set_parent` only appends. |
| D3 | Subtree duplicate under a user-chosen parent. | Needs a destination UI; not required by R3. |

Copy content (proposed): **duplicate equals what a save/reload of the subtree would produce**, driven by `scene::component_registry()` (`has/save/load`), so the copier cannot silently diverge from serialization; plus the editor-session-local `DemoColor`, copied explicitly (a new copy would otherwise be colorless). Consequences: `MeshRenderer` keeps the same `AssetId` and `first_index` (shared GPU buffers, nothing deep-copied) and `material` is `nullptr` as after reload; `RigidBody`/`BoxCollider`/`SphereCollider` are **not copied** because they are not in `component_registry()` today (collision authoring is reserved for M24); Transform is the local transform unchanged (the copy overlaps the original until moved); names: the copy root gets `"<name> (Copy)"` when the source is named (normalized/truncated), descendants keep their names, unnamed stays unnamed. No clipboard/prefab/cross-scene copy.

### 3. Undo/redo

| Option | Shape | Consequence |
|---|---|---|
| U1 | Pure inverse-command stack, no data capture. | Cannot undo a delete (components are destroyed). Not viable alone. |
| U2 | Whole-scene serialized snapshot per edit. | Uniform and simple; cost scales with scene size; restores every entity with new handles (all selection/history handles invalid); `DemoColor` is not serialized. Rejected. |
| **U3 (proposed)** | Editor-local `EditHistory` with **value entries** (Transform before/after, Name before/after, reparent old/new parent+sibling index) and **structural entries** (create/delete/duplicate) holding a registry-driven per-subtree snapshot (compact JSON text + `DemoColor` + parent handle/sibling index + original ordered `Children`). | Small per-entry memory; every mutation has exactly one recorder; reuses the T003 snapshot primitive. |
| U3-R | U3 plus a new `ecs::Registry` API to resurrect the exact `{index, generation}`. | Handles stay stable but needs an ADR-0008 amendment; the generation was bumped at destroy and later creates/undos advance slots, so exact restoration is not generally possible without rewinding generations. Not proposed. |

Contract (proposed with U3):

- **Handle policy:** a restored entity gets a *new* handle from `Registry::create()`. `EditHistory` rewrites every handle to the old entity in its own undo/redo entries (bounded scan, at most the capacity below) when the restore happens. `SelectionState` is told the new handle. No Registry API change and no stable-ID component.
- **Coverage (every editor mutation of the scene):** create entity, create child, delete (existing reparent-children-to-grandparent behavior, with the original sibling order of the parent's `Children` restored on undo), reparent drag-drop, gizmo transform, Inspector transform, name edit, duplicate. Mutations that bypassed history would break later undo assumptions, so partial coverage is not proposed. Root-level Hierarchy ordering is Registry pool order and is not authored data; undo restores parent and sibling order under a parent, not the order among roots.
- **Reparent precondition:** the reparent command refuses a target equal to the entity or one of its descendants. Existing drag-drop only rejects self; dropping an ancestor on a descendant creates a Parent cycle (registered as [KI-0016](../known-issues.md#ki-0016--hierarchy-drag-drop-can-create-parent-cycles)). The new check is part of T005's reparent entry, not a separate fix.
- **Coalescing:** one entry per interaction: gizmo `IsUsing` rising→falling edge; Inspector widget `IsItemActivated`→`IsItemDeactivatedAfterEdit`. The before-value is captured at begin; an interaction that ends with an unchanged value records nothing. The primitive lives in `EditHistory` (T004) and is tested without ImGui.
- **Ordering/bound:** undo/redo strictly linear; a new recorded edit clears redo. Bound: **256 entries and ~16 MiB of estimated snapshot bytes** (both unmeasured initial constants), oldest evicted first; the newest entry is always retained even if alone it exceeds the byte bound.
- **Scene replacement:** a successful scene load clears history at the same commit point that already advances the selection epoch (`load_scene_preserving_selection` takes the history); a failed load preserves scene, selection and history.
- **Selection:** after undo/redo `SelectionState` selects the entity the entry affects when it is valid, else clears; the entry never selects a recycled replacement.
- **Precondition failure:** an entry whose entity is invalid at undo/redo time (an invariant violation under linear history) logs an error, clears the history and mutates nothing.
- **Input:** `Ctrl+Z` undo, `Ctrl+Y` and `Ctrl+Shift+Z` redo, `Ctrl+D` duplicate, `F` frame; each ignored while `WantTextInput`, an active ImGui item, an open popup or a gizmo interaction is active (ImGui text fields keep their own text undo). Hierarchy gains `Duplicate`/`Frame Selected` context entries and a header row with `Undo`/`Redo` buttons disabled when unavailable. No menu bar, new panel or command framework.
- **Not covered:** persistent history, redo across scene loads, multi-select, merge across interactions with different targets.

### 4. Frame selection and bounds

| Option | Shape | Consequence |
|---|---|---|
| **F1 (proposed)** | `assets::MeshAsset` gains `MeshBounds { Vec3 min, max; bool valid }` (about 28 bytes) filled by the glTF importer from vertex positions and by procedural registration callers (editor cube ±0.5); other callers keep the default `valid=false`. | No per-vertex CPU retention (not the geometry ADR-0017 rejected for picking); `AssetManager::find` already returns it; small ADR-0011 amendment. |
| F1b | Bounds in an `AssetManager` side table. | Same memory; leaves `MeshAsset` untouched but adds a second lookup API. |
| F3 | Fixed builtin bounds. | Cannot frame imported meshes (R4). |
| F4 | GPU reduction/readback. | Renderer/readback scope disproportionate to a 6-float record. |

Framing contract (proposed): world AABB = the 8 local-AABB corners through `WorldTransform` (correct for rotation, non-uniform and reflected scale; conservative); **subtree** union (selected entity plus descendants) so an empty parent frames its content; fit sphere = centre of the union AABB, radius half its diagonal; `distance = radius / sin(min(vfov, hfov) / 2) × margin` (margin an unmeasured design constant, initially 1.15); orbit yaw/pitch unchanged, `target` set to the centre, result clamped to the existing orbit limits (best effort for extreme sizes, no camera redesign), applied immediately (no animation). Entity subtree without any valid bounds (empty transform, unloaded/stale procedural `AssetId`, `first_index` slices use the whole-asset bounds as a conservative superset): `target` moves to the entity's world position with a default radius of 1.0. Invalid or unselected entity: no-op. Pure CPU function in `editor/frame_selection.{hpp,cpp}`; no retained asset/Registry pointer; no change to picking (the last submitted frame contract of ADR-0017 still governs clicks).

## Concrete affected files (candidates grounded in the baseline)

| Area | Files |
|---|---|
| T001 names | `engine/ecs/include/aurore/ecs/name.hpp` (new `Name`, `normalize_name`), `engine/ecs/CMakeLists.txt`, `engine/scene/src/component_serialization.cpp` (registry entry + JSON), `editor/hierarchy_panel.cpp` (label), `editor/inspector_panel.cpp` (field), `editor/gizmo.cpp` and `editor/main.cpp` (text-input gating), `tests/test_name.cpp`, `tests/test_component_serialization.cpp`/`tests/test_scene_save_load.cpp` (extended) |
| T002 framing | `engine/assets/include/aurore/assets/mesh_asset.hpp`, `engine/assets/src/gltf_mesh_importer.cpp`, `editor/main.cpp` (cube bounds, camera application, F key), `editor/frame_selection.{hpp,cpp}` (new), `editor/hierarchy_panel.cpp` (context entry), `tests/test_editor_frame_selection.cpp`, `tests/CMakeLists.txt` |
| T003 duplicate | `editor/entity_ops.{hpp,cpp}` (new: `EntitySnapshot` capture/instantiate, create/delete/duplicate moved out of `hierarchy_panel.cpp`), `editor/hierarchy_panel.cpp`, `editor/main.cpp`, `tests/test_editor_entity_ops.cpp` |
| T004 history core | `editor/edit_history.{hpp,cpp}` (new), `editor/selection_state.hpp` (load commit takes history), `tests/test_editor_edit_history.cpp` |
| T005 integration | `editor/gizmo.cpp`, `editor/inspector_panel.cpp`, `editor/hierarchy_panel.cpp`, `editor/main.cpp`, `editor/entity_ops.*`, integration tests |

Every mutation and every history entry has exactly one owner: `entity_ops` mutates structure, `EditHistory` owns entries and snapshots, `SelectionState` stays the only selection authority, `Scene::set_parent/clear_parent` stay the only Parent/Children mutators. Engine APIs gain no editor concepts (only `Name` and `MeshBounds`).

## Behavioral test contracts (CPU, real implementations)

- Names: normalize boundaries (empty, whitespace-only, control characters, 63/64-byte limits at a multi-byte boundary, invalid UTF-8); save/load round-trip; a v1 file without `Name` loads unnamed; hostile name value loads unnamed with a warning; duplicate names allowed.
- Framing: AABB of rotated/non-uniform/reflected transforms; subtree union; sin-based fit for tall/wide aspects; no-bounds fallback; invalid selection no-op; importer bounds equal an independently computed min/max of a known mesh.
- Duplicate: root, parent-with-children, mesh-referencing entity; Parent/Children consistency; independence of copies; `DemoColor` copied; physics components not copied; copy name; selection result; save/reload of duplicates; slot reuse cannot select a wrong entity.
- History: undo/redo order; redo cleared by a new edit; entry-count and byte eviction with newest retained; coalesced interaction yields one entry and an unchanged interaction none; delete-undo restores components, parent, sibling order and children; handle rewrite across stacked entries with slot reuse in between; scene replacement clears, failed load preserves; invalid-entity precondition clears without mutating; reparent cycle refused.

## Consequences and cost hypotheses (none measured)

Name: one small heap-or-SSO string per named entity. Snapshot: compact JSON text on the order of a few hundred bytes per entity (hypothesis); a deleted entity is one entity (children are reparented, not deleted), a duplicate undo is the copied subtree. Handle rewrite: scan of at most 256 entries per restore. Bounds: 28 bytes per mesh asset. Frame: O(subtree). Measurement scenarios to run later and record without invented thresholds: snapshot bytes per entity and total at the bound on a representative scene; delete-undo/redo and duplicate time for a large subtree (for example 1000 entities); importer bounds cost on `assets/sphere.glb`; end-to-end frame latency. Real hardware and logs belong to T006.

## Rejected alternatives

Whole-scene snapshots (U2), scene-side/editor-only name storage (N2/N3), registry handle resurrection (U3-R) without an ADR-0008 amendment, GPU/CPU-geometry bounds (F4/CPU triangles), clearing history on reparent instead of covering it, silently choosing a parent-child policy, clipboard/prefab/multi-select scope, a general command or reflection framework.

## Future reconsideration criteria

Revisit snapshots as typed structs if measured snapshot size/time is a problem; revisit version bump when a breaking schema change (not an additive component) is needed; revisit U3-R if handle remapping proves error-prone in T005/T006; revisit retained bounds if a second consumer needs geometry; revisit the 256/16 MiB constants and the 1.15 margin from measured data.

## References

Peer-editor behavior (accessed 2026-10-15): [Godot `UndoRedo`](https://docs.godotengine.org/en/stable/classes/class_undoredo.html) (action grouping, `MERGE_ENDS` merging sequential changes to one value, `max_steps`, `clear_history`); [Godot `Node.duplicate`](https://docs.godotengine.org/en/stable/classes/class_node.html) (recursive copy of serialized properties and children); [Unity `Undo`](https://docs.unity.com/en-us/engine/7000.0/script-reference/unityeditor/undo) (delta stack, mouse-down group splitting, `CollapseUndoOperations`, destroy recorded so the object can be recreated); [Unity `SceneView.Frame(Bounds)`](https://docs.unity.com/en-us/engine/7000.0/script-reference/unityeditor/sceneview/frame) (frames given bounds, instant or animated); [Unity Hierarchy duplicate](https://docs.unity3d.com/6000.2/Documentation/Manual/Hierarchy.html) (`Ctrl+D`); [Unreal `FScopedTransaction`](https://dev.epicgames.com/documentation/unreal-engine/API/Editor/UnrealEd/FScopedTransaction?lang=en-US) (scope-delimited transactions). These are comparison references, not requirements; peer subtree-duplicate behavior for Unity/Unreal was not verified beyond the cited pages.

## As-built note (2026-10-15, 0019:T006/T007)

Implemented exactly as approved; no clause changed. Deliberate as-built details (none a design change): create and duplicate share one structural `InsertEdit`; delete is a single-entity `DeleteEdit` carrying its ordered children; `EditHistory::reparent` is the only reparent path and refuses self/descendant drops (KI-0016 resolved); sibling position is restored using only `Scene::set_parent/clear_parent` (re-appending the siblings that follow); a Transform difference below 1e-5 (or a negated quaternion) is not an edit, found live when a gizmo press without movement recorded an invisible entry; the shortcut gate is `WantTextInput`, any active item, any open popup or a gizmo drag, plus Ctrl/Alt rules per key.

The cost hypotheses above were measured once (Debug MSVC build, one development machine, 2026-10-15; throwaway timing code, not committed; no thresholds adopted): a subtree of 1001 entities duplicates and records in 82 ms with an estimated 267 B per entity, undo 5.9 ms and redo 10.4 ms; deleting and undoing a leaf costs 0.11 ms and 3.3 ms (the undo includes the handle rewrite across the retained snapshots); framing a 1001-mesh subtree takes 3.1 ms; importing `assets/sphere.glb` with bounds takes 36.7 ms without a GPU. The 256-entry bound was observed live (`255 undo remaining` after the first undo of 270 duplicates). The 16 MiB bound, the 1.15 framing margin and the 63-byte name limit remain unmeasured design constants; revisit them from real authoring use.

## Amendment (2026-10-16): light value-edit history entry

Approved in [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) (0021:T000); implemented by 0021:T004. `EditHistory::Entry` gains a `LightEdit` (before/after `ecs::Light`) recorded with the same begin/commit/cancel coalescing as `TransformEdit`, so one drag or one text edit is one undo step; byte accounting, handle rewriting and replay are extended in the five places a `TransformEdit` touches. Light creation is one `InsertEdit` through `entity_ops::create_light`; duplicate and delete need no new code because `EntitySnapshot` captures every registered component. The 256-entry/~16 MiB bounds are unchanged and unmeasured.

## Amendment (2026-11-03): material assignment and material value-edit history entries

Approved in [ADR-0021](ADR-0021-textured-pbr-material-assets.md) section 9 (0022:T000); implemented by 0022:T005. `EditHistory::Entry` gains `MaterialAssignmentEdit{Entity, AssetId before, after}` (a null id means no `MaterialRef`) and `MaterialEdit{AssetId, before, after}` (the material record), the latter with the `LightEdit` begin/commit/cancel coalescing for factor drags and one step per map change; byte accounting, handle rewriting (assignment only) and replay are extended in the places a `LightEdit` touches, and replay applies material values through a narrow `MaterialApplier` interface set by the editor (a failed apply clears the history with an error). Duplicate and delete need no new code (registry-driven). The 256-entry/~16 MiB bounds are unchanged.

**As built (2026-11-04, 0022:T005, PR #128):** `MaterialAssignmentEdit` and `MaterialEdit` are two more entries of the one history; `MaterialEdit` is replayed through a `MaterialApplier` set by `main`, and at most one transform, Light or material interaction is open. See [ADR-0021 as-built](ADR-0021-textured-pbr-material-assets.md).
