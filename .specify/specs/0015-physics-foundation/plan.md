# Plan: 0015 - Physics Foundation (Phase 13a)

Status: COMPLETE (2026-10-13) — approved implementation design unchanged; T001-T006 and consolidated T007/former T008 architecture/behavior/code/spec/plan/tasks/DoD convergence are delivered. Actual PR#85 protected publication/cleanup and re-downloaded verified evidence-0015-T007 qualify late completion; prior [v]/VALIDATION_PENDING snapshot remains historical. ADR-0016 changes future priority only, not this delivered physics design.

Read spec.md/research.md first. ADR-0004 settles Jolt selection only;
T001's dated human receipt and ADR-0013 settle this integration design.

## Approved architecture scope

1. Jolt's independent `JobSystemThreadPool` alongside the engine pool.
2. Phase 13a foundation / 13b character-controller split; Phase 13b is
   the approved next physics milestone, not implemented in this feature.
3. New physics API, public `RigidBody`/`BoxCollider`/`SphereCollider` APIs,
   ECS -> physics dependency for MotionType, sample-local sync/internal map,
   and spec.md's root/shape/unit/lifetime/driving/fixed-step contracts.

T001 records the actual 2026-10-12 approval; M14 T012 closure is complete.
This approval-checkpoint invocation does not begin T002 or implement physics.

## Module/dependency layout

```text
engine/physics/
  CMakeLists.txt
  include/aurore/physics/
    body_handle.hpp
    physics_backend.hpp
  jolt/src/
    jolt_physics_backend.hpp/.cpp
    jolt_layers.hpp/.cpp
samples/physics_demo/
  CMakeLists.txt
  main.cpp
  physics_sync.hpp/.cpp
```

`aurore_physics` publicly depends on `aurore_core` for math, privately on
Jolt, never on ECS/RHI. `aurore_ecs` publicly depends on `aurore_physics`
for the component enum. Only sample-local sync consumes both modules;
putting ECS-aware sync in engine/physics would introduce a cycle and is
not an allowed implementation choice. No sample helper is re-exported
as an engine API.

T002 uses the pinned vcpkg `joltphysics` 5.6.0 port. Its actual portfile
exports the **Jolt** CMake package (not `joltphysics`); use
`find_package(Jolt CONFIG REQUIRED)` and imported `Jolt::Jolt` privately.
The manifest baseline is unchanged; no extra Jolt feature is requested.

T002 introduced the private `JoltRuntime` process-global allocator/type/factory
owner. T004 migrates it to mutex-serialized counted leases around one embedded
factory, constructed after allocator hooks. The first lease registers types;
the last unregisters types/default material before destroying the factory.
Pre-existing foreign factory ownership rejects rather than being overwritten.
Every backend's lease is constructed first and destroyed last, after its bodies,
worker pool, solver/shapes, workspace and filters. Coexisting backends share
only registration, not worlds or body ownership; no backend-instance limit.
This private lifetime implementation follows the already-approved ownership
contract; it adds no concurrent mutation guarantee to the public operations.

**T002 ASan amendment (2026-10-12):** the user selected "Approve vcpkg
ASan variant" after the real annotate_string mismatch; tasks.md owns the
exact receipt. Only clang-asan selects an overlay x64-windows triplet that
inherits the standard triplet and customizes `PORT == joltphysics`: same
pinned official port/source, Release /MD-compatible dependency build,
matching consumer clang-cl and ASan instrumentation with STL annotations.
All other ports retain ordinary settings, and other presets use the
standard triplet. No annotation/ABI/check suppression or validation waiver.
Resolve the configured consumer compiler before vcpkg's project() install;
pass its exact path and vcpkg root via ABI-tracked VCPKG_ENV_PASSTHROUGH,
which survives nested compiler probes. Enable vcvars explicitly for the
chainloaded clang-cl/SDK build. Chainload the existing Windows toolchain;
compiler tracking and chainload contents participate in package cache identity.
Compiler/link probes run in Release as well (`CMAKE_TRY_COMPILE_CONFIGURATION`),
matching this dependency's /MD CRT rather than CMake's default /MDd probe;
the engine consumer stays Debug and all actual compiler/ABI checks execute.
Source pin/export/private boundary remain unchanged. Real-Jolt ASan smoke
and applicable full gates must prove recovery before task delivery.

## Public data/API

Use a small physics-local opaque BodyHandle pattern; do not take a
physics -> RHI dependency for `rhi::Handle<Tag>` or assume a shared core
handle template exists. Jolt IDs/sequence details remain backend-private.
A handle is valid only in its creating backend until destruction.

```cpp
namespace aurore::physics {
struct BodyHandle { std::uint64_t value = 0; }; // zero is invalid

enum class MotionType { Static, Kinematic, Dynamic };
struct BodyTransform {
    core::Vec3 position;
    glm::quat rotation;
};
struct BodyDesc {
    MotionType motion_type = MotionType::Static;
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    float mass = 1.0F;
    float friction = 0.5F;
    float restitution = 0.0F;
    std::optional<core::Vec3> box_half_extents;
    std::optional<float> sphere_radius;
};
class PhysicsBackend {
public:
    virtual ~PhysicsBackend() = default;
    static std::unique_ptr<PhysicsBackend> create();
    virtual BodyHandle create_body(const BodyDesc& desc) = 0;
    virtual void destroy_body(BodyHandle body) = 0;
    virtual void set_driven_transform(BodyHandle body,
                                      const BodyTransform& target) = 0;
    virtual void step(float frame_delta_seconds) = 0;
    [[nodiscard]] virtual BodyTransform get_transform(BodyHandle body) const = 0;
};
}
```

T003 implements these exact types/declarations in public body_handle.hpp and
physics_backend.hpp, exported by aurore_physics's PUBLIC include directory.
The backend factory definition and all concrete operations are T004, not a
fallback/null factory or a mock implementation. BodyHandle carries only its
opaque uint64_t value; ID allocation/encoding/liveness belongs to T004's
private body resources. Exactly one optional shape must be present; optional
fields never define shape precedence.
Invalid descriptors throw `std::invalid_argument` before body creation:
finite positive box extents/radius, finite position/nonzero finite
quaternion (normalize valid input), positive finite dynamic mass, finite
nonnegative friction, finite restitution in [0,1]. Static/kinematic mass
is ignored. Collider dimensions use meters, never Transform scale.

The backend owns Jolt `PhysicsSystem`, temporary allocator, thread pool,
and body resources. NON_MOVING contains static bodies; MOVING contains
kinematic/dynamic bodies, using the minimal HelloWorld layer scheme.

T004 private implementation choices (2026-10-13): `JoltPhysicsBackend` owns
all concrete operations; no public factory shim. Upstream-style capacities
are 1,024 bodies/body pairs/contact constraints, default body mutex count,
10 MiB preallocated temporary workspace, 2,048 jobs and eight barriers.
One collision step runs per fixed tick with upstream gravity/solver defaults.
Each independent pool uses `cores > 1 ? min(2, cores - 1) : 1` workers; this
keeps simultaneous worlds bounded while preserving an actual worker even
when hardware concurrency is one or unknown. These reversible private
capacities are not new public configuration or measured performance targets.
Body capacity exhaustion and solver resource flags fail explicitly; an
already-executed Jolt update is not rolled back on a resource error.

Opaque process-wide monotonic identities are never reused, including across
backend teardown; backend-local bookkeeping rejects invalid/stale/foreign
handles with `std::invalid_argument` without touching another body. Jolt IDs
remain private. Failed map insertion destroys the newly allocated unadded
body; removal is guarded by `IsAdded` as required by Jolt's lifetime contract.
Quaternion normalization uses double intermediates for all finite nonzero
float norms. Box convex radius is capped by the smallest requested extent,
preserving the outer dimensions rather than enlarging small colliders.

### ECS-driven pose operation

`set_driven_transform` is the approved driven-pose operation: static bodies
apply the new position/rotation immediately before simulation, even if
no tick follows. Kinematic bodies retain the newest target and consume
it on the next fixed tick with Jolt's velocity-aware `MoveKinematic`
for duration 1/60 second; subsequent ticks hold that target. This is not
static teleport semantics for a kinematic body. Invalid pose rejects
before mutation; this operation on a dynamic body is rejected with
`std::invalid_argument`. Dynamic Transform is read-back only after
creation; live dynamic teleport is out of scope.

Pinned Jolt pose updates do not automatically wake other sleeping bodies
when a static support changes. T004 wakes moving bodies near the old/new
static bounds, expanded by the solver's speculative-contact distance; body
removal wakes bodies near the removed support too. Unchanged static poses
do not wake sleepers. This preserves upstream sleeping defaults while making
the approved driving/removal behavior observable after settling. Kinematic
targets use `MoveKinematic` every tick so completed moves hold their target.

### Fixed-step accumulator

Keep a double-precision seconds accumulator per backend; h = 1/60 second.
Reject negative/nonfinite frame delta without changing state. For zero,
add nothing. Otherwise add min(delta, 0.25 seconds); discard the excess
per call permanently. Run h-sized ticks while accepted accumulator time
permits (at most 15 ticks/call), subtracting h and retaining the fractional
remainder. Never update with raw frame delta or drop accepted remainder.
Use a numerically stable tick-boundary comparison; tests must establish
sub-tick accumulation and equivalent accepted-time partitions, not merely
N identical steps. No interpolation or cross-platform bitwise replay.

T004's boundary tolerance is only `h * 8 * double-epsilon`, below float delta
spacing near a tick. It absorbs double arithmetic roundoff, not whole float
steps or intentionally early simulation. Invalid deltas reject before any
accumulator/kinematic/world mutation; the accepted fractional remainder stays
per-world through clamped calls. Real-Jolt tests compare binary-exact time
partitions through free fall and contact, plus half-tick and remainder edges.

## ECS component layout

```cpp
struct RigidBody {
    physics::MotionType motion_type = physics::MotionType::Static;
    float mass = 1.0F;
    float friction = 0.5F;
    float restitution = 0.0F;
};
struct BoxCollider { core::Vec3 half_extents{0.5F, 0.5F, 0.5F}; };
struct SphereCollider { float radius = 0.5F; };
```

T001 approves these public component shapes and the ECS -> physics dependency.
No BodyHandle/BodyID is added to ECS or scene serialization. Only root
entities are supported: no Parent, or Parent with a null parent entity.
Render scale never modifies either collider shape.

## Sample-local sync ownership and frame algorithm (T005)

`PhysicsSync` is an instance owned by physics_demo for one registry/backend
pair, not file-static state. It owns a generation-aware Entity -> BodyHandle
map and the last body-configuration snapshot needed to recognize edits.
It is destroyed/reset before registry/backend replacement or destruction.
The backend does not know entities or include ECS headers.

Before each simulation call:

1. Remove bodies/mappings whose entity is dead/recycled, lacks Transform or
   RigidBody, lacks exactly one valid collider, or has a non-null Parent.
   Do not access absent components or write into recycled entity indices.
2. Enumerate eligible roots. Validate spec.md's shape/pose/parameter policy.
   For new eligible entities, create a body at current ECS pose. For changed
   motion/parameters/collider dimensions, destroy/recreate at current pose
   (dynamic velocity resets). Transform scale is not part of shape state.
3. For existing/new static/kinematic bodies, submit current ECS pose using
   `set_driven_transform`; dynamic bodies do not consume ECS pose edits.
4. Call `step(frame_delta_seconds)`; sub-tick calls may produce no Jolt update.
5. For still-live eligible dynamic entities only, read the latest simulated
   position/rotation back to Transform, preserving scale. No static/kinematic
   write-back, and no assignment of world poses into parent-relative children.

Reset/teardown destroys every mapped body and clears the map; restoring a
removed component creates a fresh body at the then-current ECS pose. No
body ID is written back into a component. Scene/registry replacement must
reset the sync owner first; generation counters alone are not sufficient
across different registries.

T005 implementation (2026-10-13): sample-local `PhysicsSync` holds fixed
registry/backend references, is noncopyable/nonmovable, and owns an unordered
map keyed by complete Entity index/generation. Direct smallest existing sparse
pool iteration avoids View's per-frame candidate snapshot allocation; map
nodes allocate only when a new eligible identity appears. Physical snapshots
exclude pose/scale; unused static/kinematic mass compares float representations
so an unchanged NaN does not cause recreation every frame. All valid finite
nonzero quaternion norms remain eligible; normalization belongs to the backend.
Invalid frame delta rejects before reconciliation. Creation/map-insertion and
recreation failures preserve body ownership without swallowing backend errors.
Tests compile this sample-local source directly; T006 adds the runnable sample,
not a reusable engine sync system. Local acceptance and retained failures/
advisory review are owned by T005's ledger; source/receipt delivery is observed.


## Sample geometry

Reuse procedural cube registration and existing AssetManager/MeshRenderer
render-sync, unchanged. For a cube authored with full unit side length,
choose floor collider half-extents (5, 0.25, 5) meters and visual scale
(10, 0.5, 10), and box half-extents (0.5, 0.5, 0.5) with visual scale (1,1,1).
Check the actual procedural cube bounds during T006 and adjust **both
explicitly** if needed; scaling the render mesh does not scale colliders.
Place a small grid/stack above the floor and let real simulation settle it.

T006 selected implementation (2026-10-13): floor center y=-0.25 places its
top at y=0; 27 unit boxes form a 3x3 grid of three-high stacks, horizontally
spaced1.4m with initial center heights1.5+1.5*layer. Distinct layer colors and
a fixed camera make fall/contact/settling visible. Reuse scene_demo's shaders
and existing rendering/depth-resize/push-constant/asset-resolution path; roots
use translate*rotation*scale after PhysicsSync.step. Direct MeshRenderer pool
iteration avoids View snapshots; no hierarchy propagation or new engine API.
The sync owner ends/resets before its registry/backend; GPU drains before
sample resources are destroyed. Acceptance evidence remains in T006, not
inferred from this design.

Self-demo from repository root after `cmake --preset msvc-debug` and
`cmake --build --preset msvc-debug`:
`build/msvc-debug/samples/physics_demo/physics_demo.exe`. Expect a gray floor
and27 colored boxes visibly falling into nine three-high stacks. Close the
window or press Escape. The sample enables Vulkan/synchronization validation
and needs a real supported GPU plus installed SDK validation layers; inspect
the full console log through shutdown. Other presets use their corresponding
build path; Debug/Release do not change the approved fixed-step behavior.
No scene persistence, reset UI or playable character controller is included.

## Behavioral validation

CPU-only tests use the real Jolt backend, no GPU or mock echo:

- Resting height for a dynamic box on a static floor within stated tolerance.
- Sub-tick partition: one h/2 call does not move a body; a second completes
  one tick. Two frame-delta partitions with the same accepted elapsed time
  yield equivalent dynamic transforms within numerical tolerance, with no
  driven edits in between. Exercise fractional remainder over several frames.
- Large delta: 1 second has the same result as 0.25 seconds; zero delta
  afterward cannot catch up discarded time. Invalid delta leaves state/time
  unchanged and is rejected, not silently accepted.
- Sync lifetime: delete/remove required components, advance with a probe
  body through the old collider location, and observe no ghost contact;
  reuse the entity index with a new generation without stale pose write-back.
  Reset/replacement must remove old collision bodies. Restored eligibility
  creates a fresh body, not an old handle association.
- Shape boundary: both colliders, no collider, and invalid dimensions yield
  no body/no collision; corrected input becomes eligible. Render scale edits
  do not alter collision height. This is behavior, not default-field copying.
- Driving: moving a static floor changes where a falling body collides;
  a kinematic platform reaches its ECS target on a fixed tick and affects
  collision, while ECS pose remains authoritative. Dynamic read-back preserves
  render scale. Root-to-child reparenting removes the simulation body.

Exact tolerances/scenes belong to T004/T005 implementation evidence, not
invented test results here. These uncertain timestep/lifetime/ownership
boundaries justify regression tests; no component-default-only suite.

T006 requires the actual sample on real hardware: visible falling/collision/
settling, no unexplained Vulkan or synchronization-validation messages,
clean shutdown, full-log evidence and a screenshot. Screenshot alone cannot
prove log cleanliness.

## Risks and convergence

Confirm Jolt package/target and any Jolt movement restrictions against the
installed backend during T002/T004. If approved API/policies cannot be
implemented, stop and amend spec/plan through approval, not a silent fallback.

T007 verifies no public API change to RHI/render-graph/materials and no
physics->ECS/RHI dependency, then performs former T008's code vs approved
spec/plan/tasks and applicable-DoD convergence, updating PROJECT_STATUS,
FEATURES F15xx and M15 rollups only from actual evidence. The human's
2026-10-13 request to finish the remaining milestone tasks in one PR combines
these bounded dependent review/documentation steps into one atomic T007;
tasks.md retains T008's original identity/acceptance provenance. No general
delivery-policy, architecture, roadmap or validation waiver is introduced.
Use one current-scope draft/Ready/protected-merge PR and evidence-0015-T007
under ADR-0015. Keep final [v]/publication and VALIDATION_PENDING closure
snapshots truthful until native terminal proof verifies late delivery. The
next ordinary task may refresh those verified facts; never a second closure
PR or direct main write. All already-approved requirements and Phase13a/13b
separation remain; no successor bundle or controller implementation here.
