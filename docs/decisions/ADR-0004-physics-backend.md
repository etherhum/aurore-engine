# ADR-0004: Physics backend

Status: ACCEPTED (2026-08-18)

## Context

Aurore needs rigid-body/character physics behind a `Physics Interface ->
Physics Backend` abstraction (constitution requires backend-swappable
design, no direct engine coupling to a specific physics SDK).

## Problem

Which physics backend should Aurore start with?

## Options

- **NVIDIA PhysX 5** — BSD-3, mature, huge feature set (soft bodies,
  cloth, GPU acceleration via CUDA — NVIDIA-only), used by Unreal/Unity.
  Downsides for us: task/threading model considered less ergonomic by
  multiple engine developers, GPU acceleration is NVIDIA-only (our dev GPU
  is an AMD RX 7900 XTX, so that specific advantage does not apply here),
  historically less active standalone SDK availability outside Omniverse
  for a period.
- **Jolt Physics** — MIT license, modern C++ (matches our C++23 codebase
  style far more naturally), designed from the ground up for
  multi-threading, actively developed, became Godot 4.6's *default* 3D
  physics engine in 2026 replacing its own physics, used in shipped AAA
  titles (Horizon Forbidden West and other Guerrilla Games titles).
  Downsides: smaller feature set than PhysX (no built-in cloth/soft-body/
  destruction), thinner official documentation (compensated by an active
  maintainer and readable source).
- **Bullet** — community consensus (multiple 2026 sources) treats it as
  effectively unmaintained for C++ game use outside PyBullet/robotics;
  rejected.

## Decision

Initial physics backend: **Jolt Physics**, behind a `PhysicsBackend`
interface in `engine/physics/`. License (MIT) is fully compatible with a
private repo now and a future public/portfolio release. Modern
multithreaded-by-design API fits our job-system-based architecture
(Section 9 of the original project brief) better than PhysX's task model.

Advanced features Jolt lacks today (cloth, destruction, GPU soft bodies)
are explicitly out of scope until a milestone needs them; if/when needed,
they are evaluated as separate backend or supplementary-library decisions,
not assumed to require replacing Jolt.

## Consequences

- Physics module built against Jolt's API initially; the `PhysicsBackend`
  interface exists specifically so this can change without touching
  gameplay code.
- No GPU-accelerated physics initially (Jolt is CPU-only); acceptable per
  constitution priorities (architecture/correctness over feature breadth).

## Rejected alternatives

PhysX rejected primarily due to threading-model ergonomics mismatch with
our planned job system and because its standout feature (CUDA GPU physics)
is not usable on our primary AMD development GPU. Bullet rejected as
effectively unmaintained for this use case.

## Future reconsideration criteria

Revisit if Aurore needs destruction/cloth/soft-body simulation at a level
Jolt cannot reasonably provide even via supplementary libraries, or if
Jolt's single-pile scaling limitation (noted by its own maintainer, partly
addressed already) becomes a measured bottleneck.

## Amendment (2026-12-22): Jolt 5.7.0

The human chose to move from Jolt 5.6.0 to 5.7.0 rather than patch 5.6.0, because MSVC 14.52 breaks
the simulation of 5.6.0 ([KI-0025](../known-issues.md)).

- **Source:** the pinned vcpkg baseline has no 5.7.0. `vcpkg-overlays/joltphysics` copies the port at vcpkg
  commit `2f42d24513a18cc81fdbd99ccd74a3cc5dae93bb`, so no other dependency moves. One line differs: that port
  builds a DLL for x64-windows, and the overlay keeps the static library of ADR-0013. Remove the overlay when
  `builtin-baseline` provides 5.7.0 and a static build.
- **Debug switch:** Jolt's package now turns on `JPH_DEBUG` for its Debug library. `clang-ubsan` is a Debug build
  that links the Release library, and CMake's `$<CONFIG:Debug>` matches it too (policy CMP0199).
  `engine/physics/CMakeLists.txt` removes the switch in that case.
- **Adapter:** Jolt creates jobs in batches through the new `JobSystem::CreateJobs`. `JoltJobs` implements
  it on the engine pool. The Jolt-free `PhysicsBackend` interface does not change.
- **Behavior:** the simulation is always deterministic now; the engine never turned that off. Upstream fixes
  change some results slightly. Aurore saves no Jolt binary state, so the changed formats do not affect it.
- **Speed (Apple M2 Pro, Release, 5.6.0 and 5.7.0 alternated):** 1,000 falling boxes take 1.30 to 1.53 ms per
  tick before and 1.22 to 1.51 ms after (medians of six runs each). `aurore_bench_physics_forest` shows no
  measurable difference. The Windows baseline was not measured again.
