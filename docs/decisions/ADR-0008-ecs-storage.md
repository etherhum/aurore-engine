# ADR-0008: Sparse-set ECS storage and ownership

Status: ACCEPTED (original decision: 2026-09-10)
Recorded: 2026-10-06 — retrospective indexing authorized by the current
architectural-audit maintenance request; no reapproval or scope expansion.
Approval evidence: [0010 spec](../../.specify/specs/0010-ecs/spec.md#architecture-decision-requiring-human-approval-resolved)
and [0010 tasks T001](../../.specify/specs/0010-ecs/tasks.md), both recording
human approval on 2026-09-10.

## Context and problem

Scene, editor, and later gameplay systems need reusable CPU-side entity /
component storage. The foundational choices were storage shape and whether
to build it locally or vendor an ECS dependency.

## Decision

Amended 2026-12-17 by [ADR-0042](ADR-0042-layering-and-hygiene.md), Decisions 1–3.
The ECS links core only. World owns the domain components and links the
physics types (0043:T004). Sequential process-local component
ids index separately owned sparse sets. Queries never create pools. `View` and
`ConstView` cache pool pointers and filter the smallest pool without allocation.
Structural changes to a participating pool invalidate a view. Revisit type
identity before adding plugins or DLLs.

- Build a small, from-scratch sparse-set-per-component ECS, not EnTT or
  archetype/table storage. Each typed pool has packed dense entity/component
  arrays and sparse entity-index indirection; removal uses swap-and-pop.
- Entities are opaque index + generation handles (`uint32_t` each).
  Recycling an index advances its generation; stale handles are rejected
  until the accepted generation-wrap boundary ([KI-0006](../known-issues.md#ki-0006--finite-ecs-generation-counters)).
- `Registry` owns entity lifetimes and component pools. `View<Ts...>`
  iterates the smallest participating pool and checks membership in the
  rest. Iteration is single-threaded; no archetype groups or job-system
  integration are implicit in this approval.
- Components are plain data. `MeshRenderer` observes a material and a mesh
  identity; it does not create or own GPU resources. The resource owner
  retains the existing fence-gated deferred-deletion discipline.
- Hierarchy and persistence live above ECS in [ADR-0009](ADR-0009-scene-serialization-hierarchy.md).
  The later approved mesh-identity dependency / component-shape change is
  recorded in [ADR-0011](ADR-0011-asset-identity.md). ADR-0042 moved
  `AssetId` to core and removed the transitive RHI dependency through assets.

As-built sources: [`Entity`](../../engine/ecs/include/aurore/ecs/entity.hpp),
[`SparseSet`](../../engine/ecs/include/aurore/ecs/sparse_set.hpp),
[`Registry`](../../engine/ecs/include/aurore/ecs/registry.hpp),
[`View`](../../engine/ecs/include/aurore/ecs/view.hpp),
[`components`](../../engine/world/include/aurore/world/components.hpp), and
[module dependencies](../../engine/ecs/CMakeLists.txt).
Implementation/evidence remain in [0010 tasks](../../.specify/specs/0010-ecs/tasks.md).

## Consequences and rejected alternatives

Sparse sets fit near-term editor component add/remove churn without moving
other component types. Archetypes remain a legitimate different workload
tradeoff, not a universally inferior design. EnTT was rejected as the
initial dependency choice in favor of a deliberately small local module;
this is not approval to recreate its entire feature set. Packed pool
mutation can invalidate references/iteration; consumers must respect the
existing storage API rather than assume stable addresses.

## Future reconsideration criteria

Revisit storage/grouping or parallel iteration only for a measured workload
that demonstrates a bottleneck. Revisit generation width if real long-lived
per-index churn makes wraparound relevant. Dependency, ownership, threading,
or storage-model changes require the architecture approval process; this
record changes none of them.
