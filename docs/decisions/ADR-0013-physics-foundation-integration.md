# ADR-0013: Physics foundation integration and ownership

Status: ACCEPTED (2026-10-12); the component, `BodyDesc` shape and physics-persistence parts are amended for collision authoring by [ADR-0025](ADR-0025-collision-authoring.md) (2026-12-03)
Approval evidence: [0015:T001 human receipt](../../.specify/specs/0015-physics-foundation/tasks.md), the user's explicit selections "Approve independent pool", "Approve phased delivery", and "Approve complete contract" in the approval-checkpoint invocation.

## Context

[ADR-0004](ADR-0004-physics-backend.md) already selects Jolt behind an engine physics abstraction. M14's required acceptance/convergence is complete. That backend decision did not authorize scheduler integration, public ECS components/dependencies, simulation policies or the Phase 13 split.

The [0015 spec](../../.specify/specs/0015-physics-foundation/spec.md) owns R1-R7 and exact shape/input/lifetime/driving/timing requirements; the [plan](../../.specify/specs/0015-physics-foundation/plan.md) owns the approved data/API shapes and implementation design. This ADR indexes their significant architecture decisions, not observed implementation or milestone closure.

## Problem

Choose a bounded first physics integration without exposing Jolt to gameplay/ECS, changing core scheduling speculatively, creating an ECS/physics dependency cycle, or treating a falling-boxes sample as the promised playable-controller vertical slice.

## Options

- Independent Jolt JobSystemThreadPool: use the reference scheduler, keep core unchanged; potentially oversubscribe CPU cores alongside the engine pool.
- Custom shared-worker adapter: avoid a second pool but design/verify job allocation, references, queueing, subset barriers and queued-wrapper completion. Jolt supplies JobSystemWithBarrier; adaptation is not proven impossible or proven to require a core redesign. See [corrected research](../../.specify/specs/0015-physics-foundation/research.md#t001-source-review-2026-10-12).
- One combined Phase 13 milestone: foundation and playable controller together; larger closure scope than the atomic foundation sequence.
- Phase 13a foundation followed by 13b playable controller: independently validate backend/body/sync behavior without substituting it for vertical slice #5.
- Put ECS-aware synchronization inside physics or keep body IDs in components: couples backend/entity lifetime and risks a module cycle or runtime-ID persistence. Sample-local ownership keeps the backend entity-agnostic.

## Decision

The human explicitly approved all three T001 scopes on 2026-10-12:

1. **Superseded by [ADR-0045 Decision 2](ADR-0045-jobs-physics-scale-asset-residency.md) (approved 2026-12-17, implemented 2026-12-20 in 0046:T002).** Jolt now shares the engine pool through a per-world `JobSystemWithBarrier` adapter. Original decision follows for historical context. Use Jolt's independent JobSystemThreadPool. Accept possible CPU oversubscription, leave core::JobSystem unchanged, and do not implement a custom scheduler adapter in this feature.
2. Deliver M15 as Phase 13a physics foundation. The 2026-10-12 decision scheduled Phase 13b playable character controller as the next physics milestone; the human's 2026-10-13 [ADR-0016](ADR-0016-scene-authoring-priority.md) priority amendment inserts scene authoring/visual quality and collision authoring before it. The falling-boxes demo does not satisfy vertical slice #5; all technical contracts below remain unchanged.
3. Approve the complete spec/plan API/dependency/policy contract:
   - Public Jolt-free PhysicsBackend/BodyHandle/MotionType/BodyDesc/BodyTransform; create/destroy/drive/step/read operations. Physics depends publicly on core math and privately on Jolt, never ECS/RHI.
   - Public RigidBody/BoxCollider/SphereCollider components; ECS -> physics for MotionType. No runtime body ID/handle in components or scene serialization.
   - Sample-local synchronization owns the generation-aware entity/body/configuration map for one registry/backend pair and ends/resets before their teardown/replacement. Only eligible root entities with exactly one valid collider receive bodies.
   - Explicit meter dimensions independent of render scale. Follow the spec's invalid-input rejection/exclusion, quaternion normalization and no-clamping/no-precedence rules.
   - Deletion, component removal, invalidity, reparenting and reset destroy old bodies before stepping. Configuration changes recreate bodies and reset dynamic velocity. Dynamic simulation owns pose after creation; write-back preserves render scale.
   - Static edits apply immediately even without a tick. Kinematic targets use velocity-aware movement on the next fixed tick, retaining the latest pending target. No dynamic teleport operation.
   - Accumulate 1/60-second ticks with retained fractional remainder, clamp positive frame delta to 0.25 seconds and discard excess without catch-up debt. Reject negative/nonfinite delta without time/state mutation. No interpolation or cross-platform replay/bitwise determinism.


T002 build amendment (2026-10-12): after actual static Jolt/ASan STL
annotation mismatch, the human selected **"Approve vcpkg ASan variant"**.
The [T002 receipt](../../.specify/specs/0015-physics-foundation/tasks.md)
authorizes same pinned official Jolt source via a scoped per-port vcpkg
sanitizer configuration using matched clang-cl, preserving other dependency
settings, ordinary presets, Debug consumer and every annotation/quality gate.
This justified build amendment changes no simulation/public API policy;
real-Jolt ASan smoke and full affected acceptance remain required.

0029:T004 backend-buffer correction (2026-12-03): the editor Play live
acceptance found that a full world (1024 bodies, about 1000 resting on one
floor at once) overflowed Jolt's body-pair and contact-constraint buffers,
which were sized equal to the 1024-body capacity, and hit a Jolt assertion in
Debug. The human selected **"Raise buffers in T004 (Recommended)"**: the
backend-private constants become 65536 body pairs and 10240 contact
constraints (Jolt's own sample ratios); the body capacity, the temporary
allocator, the public API and every policy above are unchanged. Measured cost:
about +9.5 MB private memory per backend (Debug, about 10.6-11.2 MB before and
19.8-20.3 MB after). Evidence and the regression test are in the
[0029 T004 ledger entry](../../.specify/specs/0029-editor-play-stop/tasks.md).

## Consequences

- At the original 2026-10-12 approval snapshot, public API/module changes were authorized but unimplemented and T002-T008 remained pending. Current implementation/acceptance/delivery belongs to the owning 0015 ledger; this historical consequence is not a present blocker or a substitute for observed evidence. The decision above is unchanged.
- Runtime ownership remains backend-private; synchronization cannot live in engine/physics or survive registry replacement through file-static state.
- Collider scale is explicit; changing visible scale alone does not resize collisions. Configuration recreation resets dynamic motion rather than silently retuning an existing body.
- Frames longer than 0.25 seconds deliberately lose simulation time; work is bounded to at most 15 ticks per call. Accepted fractional time is not dropped.
- Real-Jolt CPU behavior and live real-hardware demo/full validation logs remain required. Architecture approval is not GPU, serializer, scheduler, benchmark or package-integration proof.
- Character controller, parented physics, extra shapes/queries/joints/CCD, physics serialization, dynamic teleport, core redesign and renderer public API changes remain outside this foundation.

## Rejected alternatives

The human selected the independent-pool and phased-delivery options, not the shared-worker or combined-milestone alternatives. A shared adapter is deferred because its correctness/ownership work is unnecessary for this approved slice, not because core adaptation is categorically impossible. ECS-aware backend ownership and component-stored body IDs are excluded by the approved sample-local, entity-agnostic boundary. Falling boxes are explicitly rejected as a substitute for the playable controller.

## Future reconsideration criteria

Revisit worker sharing when profiling demonstrates contention or concrete scheduler requirements justify a separately approved design. Expand shapes, queries or controller behavior only for the approved next gameplay slice. Parented physics needs explicit world/local ownership; physics persistence needs format/lifetime approval. If the pinned Jolt package cannot satisfy an approved policy, stop and amend the spec/plan through human approval rather than implementing a fallback.

## Amendment (2026-12-04, ADR-0027)

[ADR-0027](ADR-0027-input-actions.md) (human-approved in 0030:T000) moves the owner of the fixed step out of `PhysicsBackend::step`: a tick clock in `aurore_simulation` keeps the same 1/60 s tick, 0.25 s clamp and 15-tick cap, takes one input snapshot per tick and advances physics through an additive one-tick backend call. `step(frame_delta)` stays for callers that do not use the clock. Nothing else in this ADR changes; implementation is 0030:T001a.

## Amendment (2026-12-04, ADR-0028)

[ADR-0028](ADR-0028-character-controller.md) (human-approved in 0031:T000) adds a character surface beside bodies: `CharacterHandle`, `CharacterDesc`, `CharacterState` and five `PhysicsBackend` calls implemented with Jolt `CharacterVirtual`, with a capsule private to the character (`physics::Shape` stays box and sphere) and no public scene query. Characters are updated at the start of each backend tick, single-threaded, before `PhysicsSystem::Update`. The Jolt-free header rule, meters, root-only eligibility and the non-serialization of runtime ids are unchanged. Not yet implemented (0031 T001).

## Amendment (2026-12-04, ADR-0029)

[ADR-0029](ADR-0029-character-camera.md) (human-approved in 0032:T000) adds the first public scene query to the Jolt-free boundary: `PhysicsBackend::cast_sphere(const SphereCast&) const -> std::optional<SphereCastHit>` (origin, direction, maximum distance and radius in meters; the nearest body hit's distance and normal), implemented with Jolt `NarrowPhaseQuery::CastShape`. It sees every body and no character, changes nothing and is single-threaded like the rest of the backend; no Jolt type enters the public header. It is one call for the camera's obstruction, not a general query API. Implemented by 0032:T001 (ADR-0029 "As built").
