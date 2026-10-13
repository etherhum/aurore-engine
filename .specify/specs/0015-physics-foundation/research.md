# Research: 0015 - Physics Foundation (Phase 13a)

Status: APPROVED (2026-10-12) — T001 accepts the integration proposal supported here; ADR-0004 selects Jolt and ADR-0013 records integration. Historical draft clarified 2026-10-06; current source review is below. No implementation/runtime evidence claimed.

## Question 1: Confirming the physics backend

ADR-0004 (2026-08-18) already decided **Jolt Physics** (MIT license) as
this project's physics backend, behind a `PhysicsBackend` interface in
`engine/physics/` - mirrors `engine/rhi`'s existing Vulkan-abstraction
precedent (ADR-0003) exactly: gameplay/ECS code never includes a Jolt
header directly, only the abstract interface. This spec does not
reopen that decision - it only confirms the concrete integration
mechanics (vcpkg availability, API shape) needed to actually build
against it.

The pinned vcpkg `joltphysics` port is 5.6.0 (MIT), with only build-time
`vcpkg-cmake`/`vcpkg-cmake-config` dependencies. T002 inspected the portfile
at baseline `b81cab76` and the installed export: the package is **Jolt**,
with target **Jolt::Jolt**, not the draft's guessed `joltphysics` package.
`find_package(Jolt CONFIG REQUIRED)` configures successfully against the
actual installed port. Manifest and configured registry baselines agree;
vcpkg's existing duplicate-baseline warning is not a version change.

## Question 2: How does Jolt's own threading model interact with
`aurore::core::JobSystem`?

Jolt's `PhysicsSystem::Update()` requires a `JPH::JobSystem&` - an
interface with `CreateJob` (job + a dependency count), `QueueJob(s)`,
and `CreateBarrier`/`WaitForJobs` (wait on a **specific subset** of
jobs, not "wait for everything"). Jolt ships a reference
implementation, `JobSystemThreadPool`, and its own documentation
explicitly frames this as "an example implementation... it is expected
that when you integrate the physics engine into your own project
that you'll provide your own implementation of the JobSystem built on
top of whatever job system your project uses."

`aurore::core::JobSystem` (M1, spec 0001) is deliberately minimal - a
fixed-size worker pool with a plain FIFO queue, `submit()`, and a global
`wait_all()`; it has no per-job dependency or subset-barrier API.
**Correction (2026-10-12):** this does not prove that an adapter requires
changing core. Jolt tracks dependencies inside its jobs and provides
`JobSystemWithBarrier` for barrier implementation. A custom adapter would
still need correct allocation/reference lifetime, queueing/concurrency and
completion of any engine-queued wrappers after the Jolt barrier finishes.
No such adapter has been implemented or validated here. The independent
pool recommendation avoids that additional design/verification, rather
than relying on the earlier unsupported claim that adaptation is impossible.

**Recommendation:** use Jolt's own `JobSystemThreadPool` directly for
this milestone, not a custom adapter - the officially-documented reference
implementation avoids new adapter lifetime/scheduling work and leaves
`aurore::core::JobSystem` unchanged. The accepted T001 tradeoff: this
introduces a **second, independent thread pool** running alongside
`aurore::core::JobSystem` for the lifetime of the physics system - not
sharing worker threads, some CPU-core oversubscription is possible
under heavy simultaneous load from both systems. Explicitly approved on
2026-10-12 in T001; this is a threading tradeoff, not a default/no-op choice.

## Question 3: ECS component shape

Every surveyed engine's own ECS-physics integration (Godot 4.6's Jolt-
backed `RigidBody3D`, Unity's `Rigidbody`+`Collider` split, Unreal's
`UPrimitiveComponent`) separates "how this object moves/responds to
forces" (a body/motion concern) from "what shape it collides as" (a
collider/shape concern) - the same split this project's own
`Transform`/`MeshRenderer` precedent already established for
"where an entity is" vs. "what it looks like."

**Recommendation (approved in T001, 2026-10-12):** public `ecs::RigidBody`
stores motion type/mass/friction/restitution and depends on
`physics::MotionType`; `ecs::BoxCollider{half_extents}` and
`ecs::SphereCollider{radius}` describe shape separately. This is a real
component-public-API and ECS -> physics dependency change. M10/M14
precedents are motivation, not an approval waiver.

The approved sync owner is **sample-local**, consuming ECS and physics
without a physics -> ECS cycle. It holds the generation-aware
`Entity -> BodyHandle` map internally for one registry/backend pair;
no opaque body ID is written onto an entity/component or serialized.
This supersedes the draft's earlier opaque-ID-on-component suggestion.
Root-only eligibility avoids assigning world body poses into local child
Transforms. Box/Sphere are exclusive, dimensions in meters independent
of render scale; invalid shape input is rejected/excluded, not resolved
by precedence or silently clamped. See spec.md for the exact approved
validation and configuration-recreation policy.

Deletion, component removal, invalidity/reparenting, and registry reset
must destroy mapped bodies before stepping. Static poses are ECS-driven;
kinematic targets use velocity-aware movement on fixed ticks; dynamic
poses are read-back only after initial creation. Plan.md includes the approved
`set_driven_transform` operation missing from the original draft.
These are approved contracts, not observed engine behavior.

## Question 4: Phase 13 scope - what belongs in this first milestone?

`ROADMAP.md`'s vertical slice #5 ("Physics: playable character
controller") is scoped to the **end of Phase 13** - a real, substantial
feature (capsule collision, ground detection/snapping, slope handling,
jump, input-driven movement) that itself deserves its own scoped
milestone, not bundled with "get Jolt building and simulating a rigid
body at all" first. Following this project's own repeated precedent
(Phase 4/4b, 8/8b, 11a/11b, 12a/12b), this spec defines **Phase 13a -
Physics Foundation** (this milestone: `engine/physics` module,
`PhysicsBackend` abstraction over Jolt, `RigidBody`/`BoxCollider`/
`SphereCollider` ECS components, a physics-sync step, one sample
demonstrating dynamic boxes falling onto a static floor) with **Phase
13b - Character Controller** (not yet spec'd, approved as the next physics
milestone). The human approved this split/scheduling on 2026-10-12 in T001;
precedent did not supply approval. Vertical slice #5 still requires a character
controller and is not satisfied by a falling-boxes demonstration.

## Question 5: Fixed-step and sync lifetime evidence

Jolt's fixed-step example motivates h = 1/60 second, but repeatedly
passing h alone cannot validate an engine frame-delta accumulator.
Approved T001 policy: retain fractional accepted time, clamp each positive
frame delta to 0.25 seconds (at most 15 ticks/call), discard excess with
no catch-up debt, reject negative/nonfinite deltas without state mutation.
No interpolation or cross-platform bitwise determinism is promised.
The clamp is the human-approved T001 policy, not a Jolt mandate.

Use real CPU-only simulation to compare equivalent accepted-time
partitions and large-delta/zero-delta behavior. Sync lifetime/ownership
needs observable ghost-collision and recycled-entity checks, plus
static/kinematic motion influencing contacts. Default-field assertions
cannot establish those contracts; spec/plan/tasks replace them with
uncertain-edge behavioral validation proposals.

## Sources consulted (priority order per AGENTS.md Section 6)

1. Jolt Physics official documentation
   (jrouwe.github.io/JoltPhysicsDocs) and official repository
   (github.com/jrouwe/JoltPhysics, `HelloWorld/HelloWorld.cpp`) - the
   canonical integration example this research is based on.
2. vcpkg port manifest (`joltphysics/vcpkg.json`) - authoritative for
   this project's actual dependency-resolution mechanism.
3. This project's own ADR-0004 (physics backend decision) and spec
   0001-platform-layer's plan.md (job system v0 scope/deferral
   rationale) - prior, already-authoritative decisions this spec builds
   on rather than re-litigates.
4. Credible community integration write-ups (a 2026 Jolt Physics
   integration guide) - used only to cross-check the official
   HelloWorld example's currency, not as a primary source.

## T001 source review (2026-10-12)

Read-only review at repository base `55b331f`; no dependency/backend smoke
or benchmark was executed. Official upstream `master` documentation was
read for this decision, not verified against the eventual pinned package:

- [Jolt JobSystem](https://github.com/jrouwe/JoltPhysics/blob/master/Jolt/Core/JobSystem.h):
  dependencies are tracked internally; subset barriers must not be replaced
  by unrelated global waits, and engine-queued wrapper lifetime may extend
  beyond barrier completion.
- [JobSystemWithBarrier](https://github.com/jrouwe/JoltPhysics/blob/master/Jolt/Core/JobSystemWithBarrier.h):
  Jolt supplies barrier functionality for custom scheduler integrations.
- [BodyInterface](https://github.com/jrouwe/JoltPhysics/blob/master/Jolt/Physics/Body/BodyInterface.h):
  RemoveBody precedes DestroyBody; MoveKinematic sets velocity to reach the
  target pose over a supplied duration. These support the proposed lifetime
  and driving contracts, not proof of the engine implementation.
- [Current core API](../../../engine/core/include/aurore/core/jobs/job_system.hpp)
  and [implementation](../../../engine/core/src/job_system.cpp) confirm
  FIFO submit/global wait and default hardware-concurrency worker count.
  The second-pool oversubscription risk remains explicit and unmeasured.

## T002 package/source review (2026-10-12)

- [Pinned portfile](https://github.com/microsoft/vcpkg/blob/b81cab76a175645e047601da8f982ad86bff1cc3/ports/joltphysics/portfile.cmake): static Jolt library, dynamic CRT matches x64-windows; CMake export fixup names Jolt. No optional renderer/profiler/RTTI feature requested.
- [Jolt 5.6.0 HelloWorld](https://github.com/jrouwe/JoltPhysics/blob/v5.6.0/HelloWorld/HelloWorld.cpp): Jolt.h must precede all other Jolt headers; register default allocator, create factory, register types; release runtime objects before UnregisterTypes/factory destruction.
- Actual first MSVC/Clang builds exposed alphabetic include sorting before Jolt.h. The existing formatter prerequisite-header category now includes Jolt.h; no warnings or tests are suppressed. Initial throwaway DEFER/add_subdirectory hook also failed because CMake disallows deferred subdirectory creation; corrected the local-only hook, not project behavior.
- Runtime integration/quality results and durable source/input/output evidence belong to T002 in tasks.md, not these source expectations.
- Real clang-asan smoke subsequently failed linking Jolt.lib: annotate_string differs between instrumented project code and the ordinary prebuilt static Jolt. [Microsoft STL/ASan guidance](https://learn.microsoft.com/en-us/cpp/sanitizers/error-container-overflow) requires matching annotations; repository policy forbids disabling them.
- [Jolt 5.6.0 build](https://github.com/jrouwe/JoltPhysics/blob/v5.6.0/Build/CMakeLists.txt) has an instrumented ReleaseASAN configuration, demonstrating upstream sanitizer support, not proof that this Windows Debug consumer links/runs it. [vcpkg triplet variables](https://learn.microsoft.com/en-us/vcpkg/users/triplets) support chainloaded toolchains and compiler/config flags with ABI-tracked package builds.
- Human disposition (2026-10-12): exact selection "Approve vcpkg ASan variant", receipt in T002. Implement the same official pinned port with a clang-asan-only overlay triplet, using official `PORT` per-port customization and chainloaded matched consumer compiler; keep other port settings and ordinary presets unchanged. Compiler selection/chainload participate in ABI tracking. Direct non-vcpkg source consumption and annotation suppression were not selected.
- Compiler-probe failures: `VCPKG_ROOT_DIR` is unavailable in chainloaded detection; deriving from `CMAKE_TOOLCHAIN_FILE` fixes top-level detection but fails nested try_compile where that variable is absent. Final design passes the exact root computed before project() with ABI-tracked environment, alongside the compiler; uses `VCPKG_LOAD_VCVARS_ENV=ON` because chainload otherwise disables SDK environment loading. Both raw failures retained; no compiler/ABI probe skipped.
- The next compiler ABI probe reached compilation but defaulted to /MDd, which LLVM ASan rejects. Use [CMAKE_TRY_COMPILE_CONFIGURATION](https://cmake.org/cmake/help/latest/variable/CMAKE_TRY_COMPILE_CONFIGURATION.html)=Release for the actual /MD Release dependency. This selects a supported probe configuration, not CMAKE_CXX_COMPILER_WORKS or a skipped compiler/ABI check; consumer Debug policy is unchanged.

## T004 pinned backend source review (2026-10-13)

- [Jolt 5.6.0 HelloWorld](https://github.com/jrouwe/JoltPhysics/blob/v5.6.0/HelloWorld/HelloWorld.cpp) and actual installed BodyInterface/BodyCreationSettings/PhysicsSystem contracts establish two-layer filtering, workspace/jobs/solver initialization, shape/mass settings, remove-before-destroy and fixed-duration MoveKinematic. Upstream example capacities are reversible private choices, not engine performance requirements.
- [Pinned BodyInterface implementation](https://github.com/jrouwe/JoltPhysics/blob/v5.6.0/Jolt/Physics/Body/BodyInterface.cpp) does not wake other sleepers for a static pose update. Wake nearby moving bodies on actual support edits/removal, preserving upstream sleeping defaults; real settling/relocated-support regression and standalone smoke exercise the consumer-visible effect.
- Process-global registration is shared through serialized counted leases while each backend retains private solver/body/pool state. Monotonic opaque identities avoid Jolt's finite recycled-ID sequence aliasing; no public ID format or threading guarantee is added.
- Numerical validation uses double quaternion intermediates and a double-epsilon-scale tick boundary, not float-sized early ticks. Real-Jolt binary-exact partition, clamp/remainder, invalid-input, contact/driving and lifecycle outcomes belong to T004's task evidence. No new backend/dependency/architecture choice or measured performance claim is introduced.
