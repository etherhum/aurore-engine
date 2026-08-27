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

## M3 — Rendering Foundation

**Status:** DONE (2026-08-25)

**Objective:** Build a render graph v0 on top of the M2 RHI, adopt a
bindless (Descriptor Indexing) descriptor model, add minimal texture
loading, and render the project's first textured mesh (a cube) with a
basic camera — reaching the midpoint of vertical slice 2.

**Scope:** `engine/render_graph` (new), `engine/rhi` (extended:
descriptor indexing, texture upload, device-feature verification),
`engine/core` (minimal Camera + hand-rolled math type), `samples/
textured_mesh_demo`.

**Dependencies:** M2 DONE.

**Features:** F0301-F0307 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0003-rendering-foundation/spec.md`
and `plan.md`. Key decisions (human approval, 2026-08-25): adopt
stb_image for texture loading (Q1); classic Descriptor Indexing, Vulkan
1.2 core, not the newer `VK_EXT_descriptor_heap` (Q2, NVIDIA-only
today); first textured mesh is a cube (Q3). Implements the RHI/Render
Graph synchronization split decided in ADR-0006: the render graph
performs topological sort and derives the full barrier schedule at
compile time; the RHI stays a thin primitive layer. One deliberate,
documented scope simplification: the swapchain's own present-barrier
hand-off is still placed by the RHI's `VulkanDevice::render_frame`
(unchanged from M2), not yet by the graph itself — see plan.md "as
built" for the rationale and the trigger for revisiting it.

**Tests:** `test_render_graph.cpp` (new) — 4 GPU-independent tests
covering topological sort/reordering, no-redundant-barrier, the actual
M3 two-pass scenario, and declaration-order tie-breaking.
`test_rhi_types.cpp` extended with bindless-slot-allocator and new
barrier-state tests. All passing (116 assertions / 22 test cases
total) on MSVC, Debug. GPU-dependent behavior (descriptor set,
texture upload, render graph execution against a real swapchain) is
not covered by CI (KI-0001) and was verified manually.

**Manual verification (2026-08-25):** `samples/textured_mesh_demo` run
on real hardware (AMD RX 7900 XTX): cube renders with the UV-checker
debug texture correctly mapped per face, correct perspective and depth
occlusion between faces, zero Vulkan validation warnings, clean
shutdown. RenderDoc frame capture succeeded:
`docs/performance/renderdoc/textured_mesh_demo_frame2322.rdc`.
`samples/triangle_demo` (M2) re-verified with no regression.

**Exit criteria:**
- [x] `samples/textured_mesh_demo` opens a window and renders a single
      textured, hardcoded cube via the render graph, using the M1
      `Application` loop.
- [x] The render graph correctly sequences at least two passes
      (color+depth, then present) with barriers fully derived by the
      graph's compile step for the color+depth pass — no manual
      barrier placement in sample/gameplay-level code (the swapchain's
      own present hand-off remains RHI-owned, per the documented
      scope simplification above).
- [x] Closing the window shuts down cleanly with zero Vulkan validation
      errors/warnings and zero leaked objects reported.
- [x] RenderDoc successfully captures a frame; the bindless descriptor
      set and loaded texture are correctly bound (confirmed visually
      via the rendered cube's correct UV-checker texturing).
- [x] Device feature verification (R5) checks required Vulkan 1.2/1.3
      features via `vkGetPhysicalDeviceFeatures2` before device
      creation, with clear fatal logging on any missing feature.
- [x] Unit tests cover what is reasonably testable without a GPU in CI;
      GPU-dependent code validated manually (documented limitation).

**Known risks:** TD-0002 (bindless descriptor slot reuse vs in-flight
command buffers) — inert today (M3 never frees a texture at runtime),
will need addressing before Phase 6 (materials) starts creating/
destroying textures dynamically. GPU-dependent code remains uncovered
by CI (KI-0001), unchanged risk profile from M2.

---

## M4 — Resource Lifetime Correctness

**Status:** DONE (2026-08-26)

**Summary:** Fixed TD-0002 with a generic, Vulkan-free
`DeferredDeletionQueue` (`engine/rhi/vulkan/src/vulkan_deletion_queue.hpp`)
gating `destroy_texture`/`destroy_buffer`/`destroy_image`/`destroy_pipeline`
behind fence-gated, per-frame-slot deferred deletion — flushed once per
frame at the existing in-flight-fence safe point, and unconditionally at
`Device::wait_idle()`. Verified with 5 new GPU-independent unit tests
(131/27 total at the time) and manual GPU-load testing (repeated texture
destroy/recreate while rendering — bindless slots correctly alternate,
zero validation warnings). See `.specify/specs/0004-resource-lifetime-
correctness/` for full detail; git history for the as-built record.

---

## M5 — Shader System

**Status:** DONE (2026-08-27)

**Objective:** Build a real shader system (Phase 5): a build-time
Slang-to-SPIR-V compilation pipeline, reflection-driven descriptor
layout generation, `#define`-based permutations, build-tree caching
with dependency-aware invalidation, and Debug-only hot reload. Port
the existing M2/M3 GLSL shaders to Slang and retire the checked-in
`.spv` model.

**Scope:** New `engine/shader_system` module (compiler wrapper,
reflection parsing, permutation enumeration, cache, hot-reload
watcher), new `cmake/AuroreShaders.cmake` build integration, updates to
`samples/triangle_demo` and `samples/textured_mesh_demo` to consume it,
plus a named bindless-descriptor-binding contract in `engine/rhi`
(`aurore::rhi::kBindlessDescriptorSet/kBindlessDescriptorBinding`). No
material system (Phase 6), no PBR (Phase 7/8), no runtime Slang
compiler linkage in the shipped engine (offline `slangc` only, per
ADR-0007/research.md).

**Dependencies:** M4 DONE.

**Features:** F0501-F0506 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0005-shader-system/{spec,plan,
research}.md` and ADR-0007 (shading language choice: Slang,
human-approved 2026-08-26). Key architectural points as built:
- `cmake/AuroreShaders.cmake`'s `aurore_compile_shaders()` compiles
  `.slang` sources to build-tree SPIR-V + reflection JSON via `slangc`,
  with permutation support (sibling `<shader>.slang.json` metadata,
  cartesian product enumeration, alphabetical-by-key-name order — CMake's
  own `string(JSON MEMBER ...)` does not preserve declaration order,
  discovered and documented during T009) and correct incremental-build
  dependency tracking (`-depfile` consumed as a Ninja `DEPFILE`,
  `CMAKE_CONFIGURE_DEPENDS` on permutation metadata).
- `engine/shader_system` (no RHI dependency, R6): `compiled_shader.hpp`/
  `reflection.hpp` (public types, no Slang types leak through),
  `reflection_json.cpp` (parses `slangc -reflection-json`, including
  unwrapping unbounded/bindless resource arrays — a real bug found
  while porting `textured_mesh.frag.slang`, T010), `permutation.hpp/.cpp`
  (deterministic cartesian-product enumeration), `shader_compiler.cpp`
  (Win32 `CreateProcessW`-based synchronous `slangc` subprocess wrapper,
  used by hot reload), `shader_cache.hpp/.cpp` (content-hash + compiler-
  flags cache key, used by hot reload), `hot_reload_watcher.hpp/.cpp`
  (Debug-only, gated by `AURORE_SHADER_HOT_RELOAD_ENABLED`).
- Matrix convention: `-matrix-layout-row-major` (Slang's flag naming is
  the *opposite* of SPIR-V/GLSL terminology) produces the `ColMajor`
  SPIR-V decoration matching `glm::mat4`'s memory layout — but a second,
  independent gotcha was found during manual validation (T012): Slang's
  `mul(matrix, vector)` compiles to `vector * matrix` regardless of
  source argument order, requiring `mul(vector, matrix)` in source to
  get the intended `matrix * vector`. Both findings are documented in
  research.md as a practical takeaway for any future Slang matrix code
  in this codebase.
- Reflection is wired into a real correctness check, not just parsed
  and discarded: `samples/textured_mesh_demo` validates its fragment
  shader's bindless texture array reflection (set/binding) against
  `aurore::rhi::kBindlessDescriptorSet/kBindlessDescriptorBinding` at
  startup, throwing with a clear diagnostic on mismatch instead of
  silently mis-rendering (verified both the matching and
  deliberately-mismatched cases manually).
- Hot reload (T008/T016): initially implemented performing
  recompilation on whatever thread calls `poll()` (matching the
  original plan.md wording), but manual validation found this could
  stall frame presentation long enough on a failing compile to risk
  Windows' GPU driver TDR (Timeout Detection and Recovery) resetting
  the device — observed as a delayed, unrelated-looking
  `VK_ERROR_OUT_OF_DEVICE_MEMORY`. Fixed by moving actual recompilation
  onto the dedicated background watcher thread; `poll()` (main/render
  thread) now only drains an already-completed-reloads queue — fast,
  no subprocess spawn, no frame-stall risk. Re-verified clean on real
  hardware after the fix.

**Tests:** 231 assertions / 56 test cases (up from M4's 131/27),
GPU/`slangc`-subprocess-independent portions run in CI (permutation
enumeration, cache invalidation logic, reflection-JSON parsing against
frozen fixtures including the bindless-array-unwrapping regression);
shader-compiler tests that invoke the real `slangc` (not a GPU
dependency, already a repo-wide build requirement) also run in CI.
Visual/hot-reload/RenderDoc-adjacent validation is manual, per the
same GPU-in-CI limitation as M2-M4 (`docs/known-issues.md` KI-0001).
Verified green on both clang-debug and msvc-debug throughout.

**Manual verification (2026-08-27):** Both samples run on real
hardware (AMD RX 7900 XTX): `triangle_demo` and `textured_mesh_demo`
render identically to their pre-Slang-port baselines (after fixing the
`mul()` operand-order bug, T012), zero Vulkan validation warnings.
Hot reload validated end-to-end on `textured_mesh_demo` (T016):
successful shader edit swaps the pipeline and changes the rendered
output without restarting the sample; a deliberately-broken shader
logs an error and leaves the previous pipeline rendering correctly,
confirmed to no longer crash after the TDR-risk fix above.

**Exit criteria:** See `.specify/specs/0005-shader-system/spec.md`
"Acceptance criteria" — all met, with one documented, deliberate scope
note: the "touching an imported/shared Slang module correctly
invalidates every shader that imports it" criterion exercises a
generic mechanism (`slangc -depfile` -> Ninja `DEPFILE`) that is
verified to work mechanically, but none of Aurore's four current
shaders actually use Slang's `import` statement yet (no shared modules
exist to import) — revisit with a concrete cross-shader import test
once Phase 6/7 shaders actually share modules.

**Known risks:** Slang compiler stability was flagged as a real, if
secondary, concern in Khronos's 2026 Real-Time Shading Ecosystem
Survey (crashes/ICEs reported by some production users); mitigated by
Aurore's offline-only compilation model (a compiler crash is a build
failure, not a runtime one) and a documented fallback to GLSL per
shader if needed (ADR-0007 Consequences). Two real, non-hypothetical
Slang-specific correctness gotchas were found and fixed during this
milestone (matrix `mul()` operand order; hot-reload thread-affinity/
TDR risk) — both are now documented in research.md and MILESTONES.md
as concrete precedent for future Slang shader work in this codebase.

---

## Future milestones (M6+)

One milestone per remaining roadmap phase. Each is created in full detail
(this same template) only when it becomes the *next* milestone.
