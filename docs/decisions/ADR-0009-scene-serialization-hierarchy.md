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
[hierarchy components](../../engine/world/include/aurore/world/hierarchy_components.hpp),
[transform propagation](../../engine/world/src/world_transform.cpp), and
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

## Amendment (2026-11-03): optional `"MaterialRef"` component entry; the runtime material observer is removed

Approved in [ADR-0021](ADR-0021-textured-pbr-material-assets.md) section 6 (0022:T000), under the 2026-10-15 additive-entry amendment; `kSceneFileVersion` stays 1 and no migration exists. A fifth optional registry entry `"MaterialRef"` is added by 0022:T004: `{"material": "<uuid>"}`. A missing, non-string or malformed value logs one warning and the entity loads without the component (the `Name`/`Light` precedent); old files load with no `MaterialRef`; an older binary ignores the unknown key and drops it on re-save. The non-serialized runtime pointer `MeshRenderer::material` is removed by the same task (it was never written; every writer and reader is migrated). No runtime pointer, bindless slot or material-table index is serialized.

**As built (2026-11-04, 0022:T004, PR #127):** `"MaterialRef"` is the fifth `component_registry()` entry; `material_ref_from_json` is non-throwing and treats the null id as unusable. `MeshRenderer::material` is removed. See [ADR-0021 as-built](ADR-0021-textured-pbr-material-assets.md) for the resolution and draw rules.

## Amendment (2026-11-28): optional scene-root `environment` entry

Approved in [ADR-0023](ADR-0023-hdr-skylight.md) section 6 (0024:T000); implemented by 0024:T004. The scene file gains one optional root key `environment` (`{"asset", "intensity", "yaw_degrees", "visible"}`) held by `scene::Scene` as an optional value; the scene `version` stays 1 (the additive rule of the 2026-10-15 amendment). A scene without the key loads unchanged; an older binary ignores the key (unknown root keys are ignored by the loader) and drops it on re-save; a malformed value warns and clears the entry; an unresolved or wrong-kind asset id is kept in the data and preserved by a re-save. The component registry (five entries) is unchanged.

**As built (2026-11-30, 0024:T004):** `scene::EnvironmentSettings` (`environment_settings.hpp`) is held by `Scene` as `std::optional` (`environment()`, `set_environment()`); `Scene::save` writes `root["environment"]` only when it is set, so a scene without one saves exactly as before. `Scene::load` replaces the value: an absent key means none, and a value that is not an object, has no canonical non-null `asset` id string, or has an `intensity` that is not a finite number >= 0, a `yaw_degrees` that is not a finite number or a `visible` that is not a boolean logs one warning and leaves none while the rest of the scene loads (a missing `intensity`, `yaw_degrees` or `visible` takes 1, 0 and false). The asset id is never resolved at the scene layer, so an id that does not resolve survives a load and a re-save. Unknown root keys are ignored, which is what an older reader relies on (a test pins it). `kSceneFileVersion` stays 1.

## Amendment (2026-12-03): optional `"RigidBody"` and `"Collider"` component entries

Approved in [ADR-0025](ADR-0025-collision-authoring.md) section 2 (0026:T001), under the 2026-10-15 additive-entry amendment; `kSceneFileVersion` stays 1 and no migration exists. Two optional registry entries `"RigidBody"` (`motion_type`, `mass`, `friction`, `restitution`) and `"Collider"` (`shape` `box` or `sphere`, `center`, `half_extents` or `radius`) are added by 0026:T002a with a tolerant loader (one warning, the entity loads without the component); an older binary ignores them and drops them when it re-saves. No runtime body id is ever stored.

**As built (2026-12-03, 0026:T002a):** `"RigidBody"` and `"Collider"` are the sixth and seventh `component_registry()` entries (the registry has seven), so save, load, Duplicate, delete-undo and redo carry them. `rigid_body_from_json` and `collider_from_json` are non-throwing: `motion_type` and `shape` are required, absent optional keys take the component defaults, unknown keys (including the other shape's dimension) are ignored, and a non-object, an unknown name, a value that is not a finite float, a non-positive mass (for every motion type), half extent or radius, a negative friction or a restitution outside [0, 1] logs one warning and the entity loads without that component. A saved `RigidBody` holds exactly its four keys and a `Collider` its shape, centre and own dimension; floats round-trip bit for bit. Known consequence (accepted with ADR-0025's wording): a value the classifier tolerates but the loader rejects, such as a static or kinematic body with mass 0 or any NaN field (written as `null`), is saved and then dropped with a warning on reload; the editor never authors one (0026:T003 clamps mass to at least 0.001), so only code-created data can hit it.

## Amendment (2026-12-04): optional `"CharacterController"` component entry

Approved in [ADR-0028](ADR-0028-character-controller.md) section 4 (0031:T000), under the 2026-10-15 additive-entry amendment: an optional `"CharacterController"` entry (`radius`, `height`, `walk_speed`, `jump_height`, `max_slope_degrees`, `step_height`), absent keys taking the defaults, tolerant loading like `"Collider"`; `kSceneFileVersion` stays 1 and an older binary drops the entry on re-save. Not yet implemented (0031 T002).

## Amendment (2026-12-04): optional `"Camera"` component entry

Approved in [ADR-0029](ADR-0029-character-camera.md) section 1 (0032:T000), under the 2026-10-15 additive-entry amendment: an optional `"Camera"` entry (`fov_degrees`, `near`, `far`, `distance`, `pivot_height`, `min_pitch_degrees`, `max_pitch_degrees`, `sensitivity`, `follow_damping`, `collision_radius`), absent keys taking the defaults, tolerant loading like `"CharacterController"`; `kSceneFileVersion` stays 1 and an older binary drops the entry on re-save. Not yet implemented (0032 T001a).

## Amendment (2026-12-05): scene format version 2 and the first migration

Approved in [ADR-0033](ADR-0033-physical-sky-atmosphere.md) section 6 (0035:T000); implemented by 0035:T001b. `kSceneFileVersion` becomes 2: a version 1 file is migrated in memory by one pure, tested function (every `Light` and `environment` intensity times 1.2 * 2^15, `ev100` 15, so the look is preserved) and saving writes version 2; version 2 adds the optional root entries `exposure` and `sky`. Implemented by 0035:T001b (2026-12-06): `scene::kSceneFileVersion` and the chain `scene::migrate_scene_document` in `engine/scene/include/aurore/scene/scene_migration.hpp` (a later version appends one more pure step and never edits an existing one); `Scene::load` reads versions 1 and 2 and refuses any other, logging one line when it migrates; an absent version 1 intensity stays absent because the version 2 defaults are the version 1 defaults times the same factor; `exposure` is always written, `sky` only when present.

## Amendment (2026-12-06): scene format version 3 and the fog entry

Approved in [ADR-0034](ADR-0034-volumetric-fog-hdr-post.md) section 7 (0036:T000); to be implemented by 0036:T001a. `kSceneFileVersion` becomes 3 with an optional `fog` root entry; the version 2 to 3 migration is the identity, chained after the version 1 to 2 migration, so a version 1 file migrates through both; older builds refuse version 3 files.

**As built (2026-12-06, 0036:T001a):** `kSceneFileVersion` is 3 (`scene_migration.hpp`); `migrate_scene_v2_to_v3` only sets the version and drops a stray root `fog` key, which a version 2 reader ignored (as the version 1 to 2 step drops a stray `sky`); `migrate_scene_document` chains it after the version 1 to 2 step. `scene::FogSettings` (`fog_settings.hpp`) is held by `Scene` as `std::optional` (`fog()`, `set_fog()`), written as the root `fog` object only when present; a malformed value is cleared with one warning and the rest of the scene loads, as `sky`. The committed starter, sky and course scenes were regenerated by their generators (only their `version` line changed).

## Amendment (2026-12-07): scene format version 4 and the terrain entry

Approved in [ADR-0035](ADR-0035-terrain-layered-materials.md) section 5 (0037:T000); to be implemented by 0037:T001. `kSceneFileVersion` becomes 4 with an optional per-entity `terrain` entry referencing two project-relative data files (`.r16` heights, `.splat` weights); the version 3 to 4 migration is the identity, chained after the earlier steps; older builds refuse version 4 files.

**As built (2026-12-07, 0037:T001):** `kSceneFileVersion` is 4; `migrate_scene_v3_to_v4` only sets the version and drops a stray per-entity `Terrain` component entry, which a version 3 reader ignored; `migrate_scene_document` chains it after the version 2 to 3 step. The tenth registry entry `Terrain` carries the component in an in-memory form whose height and weight data are JSON binary values (what Play's copy and the editor's snapshots carry); `Scene::save` writes them to `<scene stem>.terrain<id>.r16` and `.splat` beside the scene and keeps only the names (`heights_file`, `weights_file`), and `Scene::load` reads them back before the registry loads the entry. A name must be a plain file name in the scene's own directory; a missing, unreadable or wrongly sized file drops the terrain with one warning and the entity loads without it.

## Amendment (2026-12-09): scene format version 5, vegetation and the scene wind

Approved in [ADR-0037](ADR-0037-vegetation-gpu-driven-foliage.md) sections 5 and 7 (0038:T000); to be implemented by 0038:T002. `kSceneFileVersion` becomes 5 with an optional per-entity `vegetation` entry (one per scene) referencing a project-relative `.veg` instance sidecar, and an optional root `wind` entry (velocity, gustiness) that replaces the `fog` entry's `wind`; the version 4 to 5 migration moves `fog.wind` into `wind.velocity` with gustiness 0, chained after the earlier steps, so older scenes keep their fog drift; older builds refuse version 5 files. Implemented by 0038:T002 (2026-12-10) as ADR-0037 section 7 states it: the entry is the component registry's `Vegetation`, its `instances_file` is a plain file name beside the scene (`<scene stem>.vegetation<id>.veg`, read and written like the terrain's sidecars), the root `wind` is always written and an absent or malformed one loads as the default; a version 4 fog whose `wind` a version 4 reader refused is dropped by the migration, as that reader dropped it.

## Amendment (2026-12-13) — Scene v6 entity identity

[ADR-0040](ADR-0040-agent-tooling.md) Decision 4 approved persistent 64-bit entity GUIDs on 2026-12-12. As implemented in 0042:T001, each saved entity has a required `guid` beside `id`, encoded as exactly 16 lowercase hexadecimal digits so JSON clients can preserve all 64 bits. Zero is reserved. The loader rejects missing, malformed, repeated or already live GUIDs before applying scene settings or creating entities. File-local `id` and `parent_ref`, Transform-based enumeration and sidecar naming are unchanged.

The pure v5 to v6 migration replaces ignored `guid` keys with deterministic values in memory. Saving writes v6. Earlier binaries refuse v6. Undo, redo and Play copies preserve identities. Duplication and insertion allocate new ones for the whole subtree. The [implementation plan](../../.specify/specs/0042-editor-automation/plan.md) records generation and fixture rules.

## Amendment (2026-12-17): crash-safe save commit and content-addressed sidecars

[ADR-0042](ADR-0042-layering-and-hygiene.md) Decisions 4 to 6 (approved 2026-12-17, D1). As implemented in 0043:T005: `Scene::save` and `Scene::load` return `std::expected<void, core::Error>`. A sidecar is named `<scene stem>.<role>.<hash16><ext>` (roles `terrain` and `vegetation`, hash16 the FNV-1a64 of its bytes), so unchanged data keeps its name and is not rewritten. Save writes the new sidecars with `core::fs::write_atomic`, then replaces the scene file atomically, then removes the sidecars only the previous file referenced, if their names follow this scene's own pattern (`<stem>.terrain.<hash16>.r16|.splat`, `<stem>.vegetation.<hash16>.veg`, or the legacy `<stem>.terrain<id>` and `<stem>.vegetation<id>` names). An existing sidecar is reused only when its bytes match. Load refuses a self or cyclic `parent_ref` (`Invalid`). A failure at any step leaves the previous scene and its sidecars loadable; a failed load leaves the scene unchanged. The scene schema stays version 6: entries already held plain sidecar names, and a scene saved before keeps loading. Its first save renames its sidecars once. The `.r16`, `.splat` and `.veg` byte layouts are unchanged and documented in [sidecars.hpp](../../engine/scene_io/include/aurore/scene_io/sidecars.hpp).

## Amendment (2026-12-26): scene version 7, clouds and weather

[ADR-0055](ADR-0055-volumetric-clouds.md) Decision 8. As implemented in 0052:T002: `kSceneFileVersion` is 7, with two optional root entries. `clouds` holds one number per member of `world::CloudSettings`. `weather` holds `states` (each a `name` with `clouds`, `fog` and `wind` written as the root entries of these names), `current` and `sequence` (steps with `state`, `hold` and `transition`; both references are indices of `states`). A malformed entry gives one warning and is dropped whole. The version 6 to 7 migration changes only the version and drops stray keys of these names. Older builds refuse version 7.

## Amendment (2026-12-27): scene version 8, particles

[ADR-0056](ADR-0056-particles.md) Decision 7. As implemented in 0053:T001: `kSceneFileVersion` is 8, with an optional entry `particles` in the scene and in each weather state, one member per member of `world::ParticleSettings`. The scene's entry is written only when it is not the default; a state always has one. A malformed scene entry gives one warning and is dropped; in a state it drops the whole weather, as its other parts do. The version 7 to 8 migration changes only the version and drops stray keys of this name, so every amount is 0. Older builds refuse version 8.

## Amendment (2026-12-28): scene version 9, characters

[ADR-0057](ADR-0057-skeletal-animation.md) Decisions 3, 6 and 8. As implemented in 0054:T004: `kSceneFileVersion` is 9. An optional component entry `Animator` names a clip for each of `idle`, `walk`, `run`, `jump`, `fall` and `land`, with an empty text for none. A name that the model does not have is kept. `CharacterController` gains `run_speed` (0 to 20 m/s) and `acceleration` (m/s², 0 for at once). A malformed entry gives one warning and the entity loads without it. The version 8 to 9 migration sets `run_speed` to the walking speed and `acceleration` to 0, so characters move as before, and drops stray keys of these names. Older builds refuse version 9.

## Amendment (2026-12-28): scene version 10, spotlights

[ADR-0058](ADR-0058-spotlights.md) Decision 8. As implemented in 0025:T001: `kSceneFileVersion` is 10. `Light` gains the type `spot` and, written for every type, `inner_angle_degrees`, `outer_angle_degrees` (both of the whole cone, 0 < outer < 180, inner at most outer) and `fog_strength` (0 or more, 1 by default). A malformed entry gives one warning with its cause and the entity loads without its light. The version 9 to 10 migration changes only the version. It drops stray keys of these names and a light of the type `spot`, which a version 9 reader refused. Older builds refuse version 10.

## Amendment (2026-12-29): scene version 11, time of day and adaptive exposure

[ADR-0059](ADR-0059-time-of-day.md) Decision 7. As implemented in 0055:T001: `kSceneFileVersion` is 11. An optional root entry `time_of_day` holds `hour` (0 to 24), `passes`, `day_minutes` (0.5 to 1440), `noon_elevation_degrees` (5 to 90), `north_degrees` (-360 to 360) and `moon_phase` (0 to 1). `exposure` gains `adaptive`, `min_ev100`, `max_ev100`, `compensation`, `brighten_speed` and `darken_speed`, without effect before 0055:T004. A malformed entry gives one warning with its cause and is dropped. The version 10 to 11 migration changes only the version and drops stray keys of these names, so the sun stands still and the exposure is fixed. Older builds refuse version 11.
