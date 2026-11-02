# ADR-0009: Scene JSON serialization and component hierarchy

Status: ACCEPTED (original decision: 2026-09-11)
Recorded: 2026-10-06 — retrospective indexing authorized by the current
architectural-audit maintenance request; no reapproval or format change.
Approval evidence: [0011 spec](../../.specify/specs/0011-scene-system/spec.md#architecture-decisions-requiring-human-approval)
and [0011 tasks T001](../../.specify/specs/0011-scene-system/tasks.md), recording
human approval of all three decisions on 2026-09-11.

## Context and problem

The ECS needs a hierarchy and portable scene persistence before editor
construction. Choose the hierarchy representation, scene-file format, and
component serialization mechanism without introducing a generic reflection
system or serializing process-local handles.

## Decision

- A `Scene` owns one `ecs::Registry`. `Parent(Entity)` and
  `Children(vector<Entity>)` represent hierarchy; callers use
  `Scene::set_parent` / `clear_parent` rather than independently mutating
  the paired components.
- `Transform` is parent-relative local data. `WorldTransform` is derived
  by root-to-child propagation (`parent_world * child_local`) and fully
  recomputed each frame, not serialized or dirty-flag optimized.
- Persist a hand-written JSON schema using the existing `nlohmann-json`
  dependency. The current version is `1`, with `entities`, sequential
  file-local `id`, nullable `parent_ref`, and `components`; no raw runtime
  entity index/generation is persisted. Load creates fresh handles and
  remaps hierarchy references. Unsupported versions are errors, not
  silently migrated.
- Hand-written per-component `to_json` / `from_json` functions and an
  explicit component registry own serialization. No runtime reflection,
  shared inspector registry, or automatic serialization discovery exists.
- The implemented save enumeration is **Transform-bearing entities**.
  Component-less / non-Transform entities are not saved; a parent outside
  that enumeration is not persisted and its saved child becomes a root.
  This as-built bound is indexed in [KI-0008](../known-issues.md#ki-0008--scene-persistence-boundaries),
  not expanded by this retrospective record.
- M11 deliberately excluded `MeshRenderer`; the later approved asset UUID
  representation adds its registry entry under [ADR-0011](ADR-0011-asset-identity.md).
  Current registered data is `Transform` plus `MeshRenderer`; hierarchy is
  structural, and `WorldTransform` remains derived.

As-built sources: [`Scene`](../../engine/scene/src/scene.cpp),
[hierarchy API](../../engine/scene/include/aurore/scene/scene.hpp),
[hierarchy components](../../engine/scene/include/aurore/scene/hierarchy_components.hpp),
[transform propagation](../../engine/scene/src/world_transform.cpp), and
[serialization registry](../../engine/scene/src/component_serialization.cpp).
Implementation/evidence remain in [0011 tasks](../../.specify/specs/0011-scene-system/tasks.md)
and [0014 tasks T008](../../.specify/specs/0014-asset-pipeline-foundation/tasks.md).

## Consequences and rejected alternatives

JSON is inspectable and uses an existing dependency; no binary runtime
format or YAML was adopted. Parent-only storage was rejected because the
editor needs child enumeration; the paired representation centralizes
consistency. Explicit component serializers keep the initial format small
and auditable; adding a component requires an intentional registry entry.
The format is not a promise of full scene/asset reconstruction: callers
load asset sources and restore nonserialized material observers separately.
No ECS storage, allocator, or threading model changes follow from this ADR.

## Future reconsideration criteria

Revisit migrations when retained scene files need to survive an actual
schema change; version checking alone is not migration support. Revisit
full transform recomputation only at a measured bottleneck. Expand the
save enumeration or add additive/streamed scenes only for an approved
concrete consumer requirement. See [KI-0007](../known-issues.md#ki-0007--world-transforms-recompute-every-frame)
and [KI-0008](../known-issues.md#ki-0008--scene-persistence-boundaries).

## Amendment (2026-10-15): additive optional component entries

Accepted by [ADR-0018](ADR-0018-editor-authoring-essentials.md) (0019:T000 human receipt). A new component may be added as an **optional** entry in `component_registry()` without changing `kSceneFileVersion`: the loader reads only registry-named keys, so existing files load with the component absent and older binaries ignore the unknown key. The first such entry is `Name` (`ecs::Name`, a JSON string, at most 63 UTF-8 bytes, normalized by `ecs::normalize_name`; a non-string value, or a string that normalizes to empty, loads the entity unnamed with a warning for the rejected cases). Clarification recorded by 0019:T001 (2026-10-15, found by independent review): ill-formed UTF-8 *bytes* in a scene file never reach the `Name` loader because the JSON parser rejects the whole file as malformed, like any other malformed scene (`Scene::load` throws, nothing is loaded); `normalize_name`'s own ill-formed-UTF-8 rejection protects values that bypass the parser. The version number stays reserved for breaking schema changes; migrations remain unbuilt. Nothing else in this ADR changes.

## Amendment (2026-10-15): `MeshRenderer.first_index` selects a sub-mesh

Accepted by [ADR-0019](ADR-0019-project-assets-static-import.md) (0020:T000 human receipt). The serialized `MeshRenderer` shape and `kSceneFileVersion` (`1`) do not change. Semantics only: for an asset that has a sub-mesh table, `first_index` identifies the sub-mesh whose range starts there and the draw count comes from that sub-mesh; an asset without a table keeps the previous meaning. Saved scenes keep storing only the mesh `AssetId` and `first_index`; resolving the id to a project file is the catalog's job, not the scene's.

## Amendment (2026-10-16): optional `"Light"` component entry

Approved in [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) (0021:T000), under the 2026-10-15 additive-entry amendment above; `kSceneFileVersion` stays 1 and no migration exists. A fourth optional registry entry `"Light"` is added by 0021:T003: `{"type": "directional"|"point", "color": [r,g,b], "intensity": f, "range": f, "cast_shadows": b}`. Missing optional keys take their defaults; an unusable value (non-finite or negative color/intensity, non-positive point range, unknown type) logs one warning and the entity loads without the component, so an invalid light never fails a scene load (the `Name` precedent). Old files load unchanged with no `Light`. An entity without `Transform` is still not saved (KI-0008), so a light entity carries one. `ecs::Light` is a data-only component in `engine/ecs` with no new dependency on `lighting`.

**As built (2026-10-23, 0021:T003, PR #117):** the `"Light"` entry is the fourth `component_registry()` entry; `light_from_json` is non-throwing and a missing `"type"` is directional; a directional light's `range` is ignored (a non-finite one is unusable, a negative one is accepted), only a point light's must be positive. See [ADR-0020 as-built](ADR-0020-editor-lit-scene-rendering.md) for the exact rules.
