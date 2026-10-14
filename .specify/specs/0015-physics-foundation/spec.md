# Spec: 0015 - Physics Foundation (Phase 13a)

Status: COMPLETE (2026-10-13) — all approved R1-R7 implementation/CPU/quality/live acceptance and final convergence/DoD are delivered. T001's 2026-10-12 architecture/API/scope approval is unchanged; consolidated T007/former T008 closes through PR#85 and its verified native evidence-0015-T007 terminal receipt. The prior publication snapshot remains truthful at its revision. ADR-0004/0013 technical decisions are unchanged; ADR-0016 records the later authoring-before-controller priority.

## Summary

Deliver the first rigid-body simulation slice: an `engine/physics` module
wrapping Jolt behind `PhysicsBackend`, `ecs::RigidBody`/`BoxCollider`/
`SphereCollider` components, sample-local ECS synchronization, and a
`samples/physics_demo` showing dynamic boxes settling on a static floor.
No gameplay/ECS public header exposes a Jolt type.

The **Phase 13a/13b split is human-approved on 2026-10-12** in T001:
foundation here, then the playable character controller (vertical slice #5)
in Phase 13b as the next physics milestone. Falling boxes do not satisfy
that vertical slice. ADR-0004 settles backend selection only; T001 and
ADR-0013 record approval of threading, public APIs/dependencies and policies.

## Motivation and prerequisites

Existing samples render Transform-driven objects without physics. Jolt
selection (ADR-0004) is settled; T001 now approves its engine integration. This
builds on the existing rendering/assets path without expanding rendering
APIs. Engine implementation T002+ also depends on
`0014-asset-pipeline-foundation/tasks.md` T012 closure, now COMPLETE under
the recorded 2026-10-12 acceptance/delivery and merged PR #62. This
prerequisite correction is separate from the explicit T001 approval below.

## Requirements (approved in T001)

- R1: `engine/physics` provides a Jolt-free public `PhysicsBackend`, opaque
  `BodyHandle`, `MotionType`, `BodyDesc`, and `BodyTransform`. Concrete Jolt
  implementation stays private under `engine/physics/jolt/`.
- R2: Integrate vcpkg `joltphysics` using Jolt's `PhysicsSystem`, temporary
  allocator, minimal NON_MOVING/MOVING layers, and independent
  `JobSystemThreadPool`. T001 approves this second pool and oversubscription
  tradeoff; it is not an adapter onto `core::JobSystem` and does not expand it.
- R3: Add public ECS components: `RigidBody{motion_type, mass, friction,
  restitution}`, `BoxCollider{half_extents}`, `SphereCollider{radius}`.
  `RigidBody` refers to `physics::MotionType`, so `engine/ecs` gains a
  public dependency on `engine/physics`, approved in T001.
  No body ID/handle is stored in a component or serialized.
- R4: A sample-local sync owner holds an internal generation-aware
  `Entity -> BodyHandle` mapping for one registry/backend pair. It reconciles
  eligible entities before stepping, drives static/kinematic poses from
  ECS, and copies dynamic simulated position/rotation back afterward.
  Its lifetime must end before registry/backend lifetime; it destroys all
  mapped bodies on teardown/reset. `engine/physics` never depends on ECS.
- R5: The demo uses existing ECS/assets rendering: a static floor and a
  grid/stack of dynamic boxes. Collider dimensions are chosen to match
  visible geometry explicitly, not derived implicitly from render scale.
- R6: Real-hardware verification shows boxes falling, colliding with the
  floor/each other, settling plausibly without falling through or sustained
  jitter; zero unexplained Vulkan/synchronization-validation messages and
  clean shutdown. A screenshot demonstrates rendering, not log cleanliness.
- R7: CPU-only real-Jolt behavioral validation covers settling, fractional
  fixed-step accumulation/elapsed-time partition equivalence, and bounded
  large-delta handling. Sync validation covers entity/component lifetime,
  invalid collider exclusivity, and ECS-driven static/kinematic movement.
  Component default-field assertions are not acceptance evidence.

## Shape, coordinate, and lifecycle contract (R3/R4)

- Only **root entities** are eligible: Transform + RigidBody + exactly one
  of BoxCollider/SphereCollider and no non-null Parent. Transform position/
  rotation therefore equal world position/rotation. Parented physics,
  world/local conversion, and inherited scale are out of scope. Making a
  mapped entity non-root removes its body before the next step.
- Box half-extents and sphere radius are in **meters**, independent of
  Transform scale. Render scale is preserved during dynamic write-back;
  changing render scale never changes collision dimensions.
- Zero or two colliders is invalid, with no precedence. Box extents/radius
  must be finite and strictly positive; positions/quaternions must be finite
  and quaternion norm nonzero (normalize valid quaternions); dynamic mass
  must be finite and positive, friction finite/nonnegative, restitution
  finite in [0,1]. Static/kinematic mass is unused. The backend rejects
  invalid BodyDesc with `std::invalid_argument` before creating any body;
  sync excludes invalid entities and removes any old mapped body. It does
  not silently choose a shape, clamp dimensions, or fabricate a substitute.
- Before stepping, deleted entities, generation changes, removed Transform/
  RigidBody/collider, invalid shapes, and newly parented entities lose their
  bodies/mappings. Restoring eligibility creates a new body at the current
  ECS pose. Registry replacement requires sync reset first; no file-static
  map may survive a scene/registry replacement.
- Editing motion type, physical parameters, or collider dimensions recreates
  the body at current ECS pose; dynamic velocity resets. No in-place body
  tuning or dynamic teleport API is included. After initial creation,
  dynamic position/rotation is simulation-authoritative, not ECS-driven.
- Static Transform edits apply to the existing body's pose before stepping,
  including frames with no fixed tick. Kinematic edits submit a target;
  on the next fixed tick Jolt moves to it over that tick (velocity-aware
  kinematic movement, not a dynamic teleport). If no tick occurs, the target
  remains pending; latest ECS target wins. Static/kinematic Transform is
  never overwritten from simulation. Plan.md defines the approved backend
  operation supporting this contract.

## Fixed-step contract (R2/R7)

`PhysicsBackend::step(frame_delta_seconds)` accumulates accepted time in
seconds and runs only 1/60-second simulation ticks. Fractional remainder
persists; a sub-tick frame performs no simulation update. Dynamic read-back
reports the most recent completed tick (no interpolation in this foundation).

Negative/nonfinite delta rejects with `std::invalid_argument` without
changing time/state; zero adds no time. A finite positive frame delta is
clamped to **0.25 seconds**, discarding excess immediately (no future
catch-up debt). At most 15 fixed ticks run per call, with prior fractional
remainder retained. Equivalent accepted elapsed time partitioned into
sub-tick/whole-tick frames yields equivalent dynamic results within numerical
tolerance for a stationary scene. This is not cross-platform replay or
bitwise determinism. Driving edits/lifetime reconciliation still run on
frames without simulation ticks.

## Architecture approval (0015:T001, 2026-10-12)

The human explicitly approved all three scopes in this invocation; the
dated receipt and exact selected options are in tasks.md T001:

1. **Independent Jolt thread pool** alongside `core::JobSystem`, including
   accepted risk of oversubscription. A shared adapter must honor Jolt's
   job/barrier and queued-job lifetime contracts; it is a separate design
   not implemented or proven here. See the corrected threading research.
2. **Phase 13 split** into 13a foundation and 13b playable character
   controller as the next physics milestone. ROADMAP records this approved
   scope/scheduling amendment; no successor implementation is started here.
3. **New public physics/component API and dependency boundary:** R1/R3 data
   types and create/destroy/drive/step/read operations; ECS -> physics for
   `MotionType`; sample-local sync with internal body mapping, root-only
   eligibility, exclusive shapes, meter dimensions, invalid-input/lifetime/
   driving and fixed-step policies above. No physics -> ECS dependency.

The human selected "Approve independent pool", "Approve phased delivery",
and "Approve complete contract". T001 owns the actual approval receipt;
the earlier 2026-10-06 draft clarification was not approval.

## Non-goals

Character controller, capsule/mesh/convex colliders, joints, raycasts/shape
queries, CCD, parented physics, dynamic teleporting, scene serialization of
physics components, replay/network determinism, transform interpolation,
core job-system redesign, and changes to RHI/render-graph/material public APIs.
A reusable ECS-aware engine physics system is not built in this foundation.

## Acceptance criteria

- The approved R1/R3 API exposes no Jolt types and has no physics -> ECS
  dependency; all T001 decisions are recorded before implementation.
- A real Jolt box settles on a static floor at the expected height (R2/R7).
- Two sub-tick deltas trigger one tick only when their sum reaches 1/60;
  equivalent accepted-time partitions yield equivalent motion. A 1-second
  frame advances only 0.25 seconds, and a later zero delta does not catch up
  discarded time (R2/R7).
- Entity deletion/component removal/reparenting/reset leaves no colliding
  ghost body and does not write into a deleted/recycled entity; restoration
  creates a fresh body. Invalid zero/two collider states create none (R4/R7).
- Static and kinematic ECS movement changes collision behavior in the world;
  dynamic results update ECS pose without changing render scale (R4/R7).
- The actual sample demonstrates falling/settling, verified live with clean
  validation/shutdown logs and a screenshot (R5/R6).
- Implementation/evidence/docs converge before closure; no unchecked live
  requirement is replaced by code reasoning or a default-value assertion.

## Future reconsideration criteria

Revisit shared workers after core independently gains dependency/barrier
primitives or profiling proves contention; expand colliders/queries for a
concrete gameplay need (e.g. a separately approved character controller).
Parented physics needs an explicit world/local ownership design, not an
implicit extension of this root-only contract.
