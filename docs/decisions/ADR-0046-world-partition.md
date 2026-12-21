# ADR-0046: World partition and position precision

Status: ACCEPTED (2026-12-21)

- **Approval evidence:** The human answered “je valide” to the architecture
  proposed for [0046:T007](../../.specify/specs/0046-jobs-and-scale/tasks.md).

## Context

[ADR-0045, Decision 5](ADR-0045-jobs-physics-scale-asset-residency.md) and
[0046:T007](../../.specify/specs/0046-jobs-and-scale/tasks.md) call for a design
decision only. This sets direction for a future objective. The engine, file
formats, dependencies and roadmap remain unchanged in M45.

Today a [terrain](../../engine/world/include/aurore/world/terrain.hpp) can span
2,048 intervals of 64 m each, or 131,072 m. A [scene](../../engine/scene_io/src/scene.cpp)
loads as one document with sidecars. It already saves persistent entity GUIDs
alongside local parent indices ([ADR-0040, Decision 4](ADR-0040-agent-tooling.md)).

## Problem

How can an editor camera and a player visit distant parts of one world without
keeping the entire scene active or losing small movements near either observer?

### Measured translation error

Windows x64, dc28bc4, MSVC 14.51.36231, /fp:precise, project GLM,
[core::Vec3](../../engine/core/include/aurore/core/math.hpp). At each distance D
in metres, move along +X in 1,000 steps of 1 mm starting at D. Measure the
offset from the fixed observer at D. All lengths in the last five columns are
millimetres except the count of steps that leave the stored position unchanged.

| D (km) | Float spacing | First 1 mm step | Unchanged / 1,000 | Max absolute error today | Max error subtracting in double first |
|---:|---:|---:|---:|---:|---:|
| 1 | 0.061035 | 0.976563 | 0 | 0.030273 | 0.000030 |
| 5 | 0.488281 | 0.976563 | 0 | 0.242188 | 0.000030 |
| 20 | 1.953125 | 1.953125 | 488 | 0.968750 | 0.000030 |
| 100 | 7.812500 | 0 | 872 | 3.875000 | 0.000030 |

To reproduce, use integer D and i from 0 to 1,000. Set x = D + i / 1000.0
in double at each step. For today's path subtract two Vec3 values with X set
to float(x) and float(D) and Y and Z zero. For the proposed path use float(x − D).
Compare each result multiplied by 1000.0 in double with i. Count equal consecutive
X values. Spacing is the difference to the next greater float at D, via
std::nextafter. These are sample maxima for a one-metre translation. Rotation,
projection, physics contacts and accumulated motion need separate tests.

## Options

1. Keep a single scene and float positions. This is inexpensive for small maps
   but requires loading everything and loses fine movement at distance.
2. Stream cells and periodically move the simulation origin. This keeps local
   floats small around one observer. Every shift must coordinate physics, jobs,
   editor tools, temporal history and other observers.
3. Stream cells with double world positions and camera-relative float draws.
   Each view can choose its own origin. CPU position storage and conversions
   cost more, and physics needs a precision plan of its own.

## Decision

Adopt option 3, informed by the [partition research](../../.specify/specs/0046-jobs-and-scale/research.md#world-partition-and-precision).

### Cells and ownership

- Index a sparse XZ grid by floor division from the world origin, including
  negative coordinates. Start experiments at 256 m per cell, four 64 m tree
  tiles per axis. Use half-open bounds and tune the size before freezing a format.
- A hierarchy belongs to the cell containing its root. Index its full bounds
  for discovery from neighbouring cells. Keep global settings and explicitly
  persistent entities outside the grid. Transfer a moving root and its children
  together at a simulation boundary, retaining identity and unsaved state.
- Keep the existing 64-bit entity GUID through moves, undo, unload and reload.
  Duplicate with fresh GUIDs. Index GUID to owner across the whole world and
  reject collisions even in unloaded cells. File-local indices stay local.
  Cross-cell links use GUIDs and may be unresolved until activation. Required
  targets must be ready before use. Detect cycles and activate the group together.
  Asset references retain their existing AssetIds.

### Storage and migration

- Let scene_io own a versioned manifest, a global chunk and independently
  readable cell chunks. Index bounds, dependencies, GUID ownership and payload
  hashes in the manifest or its referenced index. Save changed chunks and
  sidecars under new content names first, then atomically replace the manifest.
  A crash leaves the previous complete generation readable. Retain unchanged
  and unloaded chunks, including when a move changes two cells.
- Keep single-file scenes loadable. Use the existing v1–v5 migration to v6 in
  memory. Convert explicitly to a separate destination, preserving GUIDs,
  hierarchy, transforms, settings, asset references and sidecars. Reject invalid
  links or unsupported data before publication. Reopen and compare all entities,
  references and terrain seams before adoption. Retain the source for rollback.
  Older readers must reject the new format. Widening a float cannot restore
  precision already lost. See [KI-0008](../known-issues.md#ki-0008--scene-persistence-boundaries).

### Terrain and distant views

- Tile on the authored sample lattice, with one owner per shared edge sample.
  A tile can intersect several cells when spacing does not divide cell width.
  Reference-count those tiles. Preserve heights, layer weights and vegetation
  placement without resampling. Refresh both sides of an edited seam, including
  collision and normals. Distinguish terrain sample tiles from physics compounds.
- Build hierarchical levels of detail (HLOD) as disposable proxies for groups
  of cells. Invalidate by source hashes. Use screen-space error and hysteresis
  per view. Keep the covering proxy until replacement draws are ready, swap at
  a frame boundary and avoid double drawing. Proxies supply no gameplay identity
  or collision. Missing proxies fall back to source geometry within budget.

### Streaming and precision boundaries

- Combine player, editor camera and teleport destination requests. Prefetch
  ahead of motion and release beyond a wider radius. Prioritise collision near
  players over visual detail. Decode on jobs, request assets through residency
  and budget upload and activation separately. Discard stale job completions.
  Activate only validated data at a safe tick boundary. Hold a teleport or
  movement into missing collision until ready. On failure report the affected
  cell and keep the last safe state.
- Unload after the last source and required dependency release the cell.
  Pin dirty edits and active simulation state until saved or transferred.
  Detach physics and entities before releasing handles. Residency controls
  eventual GPU eviction.
- Keep authoritative world translations and camera origins in double.
  Subtract the view origin before narrowing to float. Keep local vertices and
  GPU matrices in float. Apply compatible origins to culling, shadows, picking
  and previous-frame transforms, including when switching cameras.
- [Jolt's adapter](../../engine/physics/jolt/src/jolt_physics_backend.cpp)
  currently accepts float positions. Prototype double world positions through
  the physics boundary and verify the pinned Jolt build, cost and determinism
  before adoption. If unavailable, compare bounded local physics regions and
  revisit the decision before implementation.

## Consequences

Independent views and incremental saves become possible. World indices, proxy
builds, dirty cells and physics readiness add memory and lifecycle costs.
A later implementation proposal must specify budgets, schemas, API changes
and compatibility tests. Exercise negative boundaries, distant simultaneous
observers, rapid teleports, failed loads, interrupted saves, GUID collisions
and edits across seams before enabling conversion.

## Rejected alternatives

Option 1 remains suitable for small projects. It cannot address the measured
loss or bound active content for large worlds. Option 2 is viable for a single
local simulation but couples unrelated views to coordinated origin changes.

## Future reconsideration criteria

Revisit if double physics cannot meet measured memory or tick budgets, distant
observers require separate simulations, or vertically stacked worlds make XZ
cells too expensive. Re-evaluate cell size and HLOD using measured travel speed,
I/O latency, activation spikes and peak residency on representative hardware.
