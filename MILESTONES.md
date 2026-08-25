# Aurore Engine — Milestones

Each milestone below follows the required shape: objective, scope,
dependencies, features, architecture notes, tests, benchmarks, exit
criteria / Definition of Done, known risks. A milestone is DONE only when
its exit criteria are satisfied (Constitution Section 6 applies on top of
the exit criteria below).

Only **M0** is detailed in full right now; later milestones get this same
treatment when they become current, per the "don't pretend to know every
future decision" rule in `ROADMAP.md`.

---

## M0 — Project Foundation

**Status:** DONE (2026-08-18)

**Objective:** Stand up the repository, documentation system, tooling, and
CI so that engine implementation can begin on solid ground.

**Scope:** No engine/gameplay/rendering code. Only: docs, ADRs, CMake/vcpkg
skeleton (empty buildable "hello" target(s) per module directory), CI
skeleton, environment diagnostic script, quality tooling config
(clang-format, clang-tidy), first real spec for M1.

**Dependencies:** None (this is the root).

**Features:** See `FEATURES.md` IDs `F0001`-`F0010`.

**Architecture:** See ADR-0001, ADR-0002, ADR-0005. No renderer/ECS/etc.
architecture is decided yet beyond what those ADRs cover.

**Tests:** CI must successfully configure + build the empty skeleton with
both MSVC and Clang, Debug and Release.

**Benchmarks:** N/A at this stage.

**Exit criteria:**
- [x] Repository created on GitHub (private), pushed.
- [x] Constitution, AGENTS.md, ROADMAP, MILESTONES, FEATURES, STATUS exist.
- [x] ADR-0001..0005 accepted.
- [x] CMake + CMakePresets + vcpkg.json configure cleanly on Windows
      (verified: configure, build, and ctest all succeed with MSVC).
- [x] `scripts/verify_environment.ps1` passes on the dev machine (all
      PASS after installing/wiring Vulkan SDK, Clang, RenderDoc).
- [x] CI workflow runs on GitHub Actions (build matrix: MSVC/Clang x
      Debug/Release) and is green. — verified green 2026-08-18 (run 32147713431).
- [x] clang-format + clang-tidy configured (present in repo; CI enforces
      formatting, local runs pending toolchain PATH refresh).
- [x] First spec for M1 (Platform Layer) exists under `.specify/specs/`.

**Known risks:** GitHub Actions Windows runners may lack the Vulkan SDK by
default — must be installed/cached in the workflow; verified during CI
setup, tracked in `docs/known-issues.md` if problematic.

---

## M1 — Platform Layer

**Status:** DONE (2026-08-18)

**Objective:** Establish window/input/logging/allocators/job-system
foundations required before any Vulkan/rendering work can begin.

**Scope:** `engine/core` (logging, frame allocator, tracked allocator, job
system v0), `engine/platform` (Window/Win32Window, InputSystem,
Application loop), a sample app, unit tests, and a job-system benchmark.
No rendering/Vulkan code (Phase 2).

**Dependencies:** M0 DONE.

**Features:** F0101-F0106 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0001-platform-layer/spec.md` and
`plan.md`. Key decisions (both required human approval per AGENTS.md):
job system v0 is a simple thread pool (no dependency graph/work-stealing,
deferred to a future ADR once real workloads exist); logging uses spdlog
rather than an in-house logger.

**Tests:** 12 Catch2 tests covering FrameAllocator, TrackedAllocator,
JobSystem, and InputSystem — all passing on MSVC and Clang, Debug and
Release (see `tests/`).

**Benchmarks:** `benchmarks/aurore_bench_job_system` — array-sum, 8 chunks
across N hardware threads vs single-threaded. Baseline recorded in
`docs/performance/job-system-baseline.json` (measured speedup: ~3.4x on
the dev machine at time of writing).

**Exit criteria:**
- [x] Window opens, stays responsive, and closes cleanly (verified via
      `samples/platform_demo`).
- [x] Input state (keys + mouse) observable each frame via polling.
- [x] Log messages appear in console with level/category/timestamp
      (spdlog default pattern).
- [x] A trivial per-frame job executes correctly and measurably faster
      than single-threaded (benchmark baseline recorded).
- [x] Frame allocator resets every frame; tracked allocator correctly
      reports live allocations/leaks in Debug builds (unit-tested).
- [x] All 12 unit tests passing with MSVC and Clang, Debug and Release.
- [x] Convergence check performed against spec/plan/tasks.

**Known risks:** None currently blocking. `TrackedAllocator` diagnostics
are Debug-only by design (no-op bookkeeping in Release) — documented in
its header, not a defect.

---

## M2 — Vulkan RHI

**Status:** DONE (2026-08-25)

**Objective:** Implement the first Vulkan backend behind an RHI
abstraction, culminating in the project's first vertical slice:
Window -> Vulkan -> Triangle.

**Scope:** `engine/rhi` (Vulkan-free public interface), `engine/rhi/vulkan`
(instance, device, swapchain, per-frame sync, Synchronization2 barriers,
VMA-backed resources, graphics pipeline via dynamic rendering),
`samples/triangle_demo`, unit tests for GPU-independent RHI logic.

**Dependencies:** M1 DONE.

**Features:** F0201-F0208 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0002-vulkan-rhi/spec.md` and
`plan.md`. Key decisions (both required human approval per AGENTS.md,
confirmed 2026-08-25): adopt VMA for GPU memory allocation (Q1);
swapchain recreation/resize is in scope for M2 (Q2). ADR-0006 (Render
Graph owns synchronization) governs the RHI's synchronization design —
the RHI exposes only thin, raw Synchronization2 primitives.

**Tests:** `test_rhi_types.cpp` — 42 assertions covering handle/type
correctness and barrier-description translation logic, all passing on
MSVC and Clang, Debug and Release. GPU-dependent behavior (instance,
device, swapchain, rendering) is not covered by CI (no real GPU on
GitHub Actions Windows runners — see `docs/known-issues.md` KI-0001) and
was instead verified manually.

**Manual verification (2026-08-25):** `samples/triangle_demo` run on
real hardware (AMD RX 7900 XTX): window opens, triangle renders via
dynamic rendering, resize handled via swapchain recreation, zero Vulkan
validation warnings, clean shutdown with no leaked objects reported.
RenderDoc successfully captured a frame:
`docs/performance/renderdoc/triangle_demo_frame1257.rdc`.

**Exit criteria:**
- [x] `samples/triangle_demo` opens a window and renders a triangle via
      Vulkan, using the M1 `Application` loop.
- [x] Resizing the window does not crash and continues rendering
      correctly (swapchain recreation verified).
- [x] Closing the window shuts down cleanly with zero Vulkan validation
      errors/warnings and zero leaked objects reported.
- [x] RenderDoc successfully captures a frame of this sample.
- [x] Unit tests cover what is reasonably testable without a GPU in CI;
      GPU-dependent code validated manually (documented limitation).

**Known risks:** None currently blocking. GPU-dependent code is not
covered by CI (no real GPU on GitHub Actions Windows runners); relies
on manual verification per rendering feature going forward (documented
in `docs/known-issues.md` KI-0001).

---

## Future milestones (M3+)

One milestone per remaining roadmap phase. Each is created in full detail
(this same template) only when it becomes the *next* milestone.
