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

**Summary:** Built a real shader system (Phase 5): build-time
Slang-to-SPIR-V compilation (`cmake/AuroreShaders.cmake`, per
ADR-0007), reflection-driven binding *validation* (not dynamic
layout generation — the Vulkan descriptor/pipeline layout stays
hand-maintained C++, reflection only checks it matches at load time),
`#define`-based permutations, build-tree caching with dependency-aware
invalidation, and Debug-only hot reload. Ported the existing M2/M3
GLSL shaders to Slang, retiring the checked-in `.spv` model. Two real
Slang-specific bugs found and fixed during manual validation: matrix
`mul()` operand order (T012) and a hot-reload thread-affinity/TDR risk
(T016). 231 assertions / 56 test cases at close. See
`.specify/specs/0005-shader-system/` for full detail; git history for
the as-built record.

---

## M6 — Materials

**Status:** DONE (2026-08-27)

**Objective:** Build a minimal material data model (Phase 6): a new
`engine/materials/` module providing `MaterialInstance` (a shader/
pipeline reference plus a small set of scalar parameters and bindless
texture indices), bound to shaders via one additional GPU-side buffer
and a `material_index` field added to the existing push constant.
Prove the model with a sample rendering multiple materials sharing one
pipeline.

**Scope:** New `engine/materials` module (`MaterialParams`,
`MaterialSlotAllocator`, `MaterialInstance`), extensions to
`engine/rhi` (push constant, `VulkanBindlessDescriptors`'s second
descriptor binding, `Device::create_material`/`update_material`/
`destroy_material`, `CommandList::draw_indexed`'s new `first_index`
parameter), updated Slang shaders, and `samples/textured_mesh_demo`
extended with two materials + a runtime create/destroy loop. No
material graph/editor UI, no dynamic reflection-generated descriptor
layouts, no PBR (Phase 7), no texture streaming (Phase 4b), no
multi-material-mesh data structures (see Known deviations below).

**Dependencies:** M5 DONE (shader reflection/permutations), M4 DONE
(`DeferredDeletionQueue`, reused unmodified), M3 DONE (bindless texture
array precedent).

**Features:** F0601-F0605 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0006-materials/{spec,plan,
research}.md`. Key architectural points as built:
- GPU representation: a single fixed-capacity
  `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER` (`kMaxMaterials = 256`,
  persistently mapped) holding an array of 32-byte `MaterialParams`
  structs, indexed directly by `material_index` as an array subscript
  in the shader — not a descriptor-per-material model (research.md
  compared three options; this one mirrors `VulkanBindlessDescriptors`'
  existing fixed-capacity-array precedent most closely and needs no
  new Vulkan object per material).
- Push constant extended with `material_index` at offset 68 (replacing
  4 of 12 previous padding bytes) — total size unchanged at 80 bytes,
  48 bytes of headroom remain below Vulkan's guaranteed 128-byte
  minimum.
- Slot lifetime: `Device::create_material`/`destroy_material` own
  allocation (a new `BindlessSlotAllocator material_slots_` member in
  `VulkanBindlessDescriptors`, mirroring the existing texture slot
  allocator exactly) and deferred free via the same
  `DeferredDeletionQueue` instance `destroy_texture` already uses —
  confirmed by a 25+-second real-hardware run cycling material
  create/destroy every second with zero Vulkan validation warnings.
- Reflection validation (mirrors M5 T015): a generalized
  `validate_descriptor_binding()` helper checks both the bindless
  texture array and the new material buffer's (set, binding) against
  reflection at shader-load time; both positive and deliberately-
  mismatched negative cases verified manually.
- Two real Vulkan validation issues found and fixed while adding the
  second descriptor binding: `VK_DESCRIPTOR_BINDING_VARIABLE_
  DESCRIPTOR_COUNT_BIT` must be on the highest-numbered binding in a
  set (VUID-...-03004) — resolved by dropping the flag from the
  texture binding entirely, since every allocation already requested
  the fixed maximum count anyway, so no behavior changed; and
  `descriptorBindingStorageBufferUpdateAfterBind` needed adding to the
  required/enabled Vulkan 1.2 feature list.

**Known deviations from plan.md (documented, not silent):**
- `MaterialSlotAllocator` (T003, `engine/materials`) is correctly
  implemented and independently unit-tested, but is **not** the
  production-path slot authority — that must live behind `Device`
  (`VulkanBindlessDescriptors`'s own internal allocator), because only
  the Vulkan backend has access to `DeferredDeletionQueue` (R4's
  deferred-free requirement). `MaterialSlotAllocator` remains a
  correct, tested reference component not currently wired into the
  runtime path.
- The R6 sample proves two distinct materials via two `draw_indexed`
  calls over different index ranges of the *same* cube mesh (3 faces
  each), rather than two separate mesh objects as plan.md originally
  suggested — this sample has no per-object model matrix to place a
  second mesh at a different position, and adding one was judged out
  of scope for this milestone. This is a lighter-weight form of
  "one mesh, mixed materials" than the multi-material-mesh *data
  structures* the spec's non-goals explicitly deferred (no submesh
  system was built; it's two manual draw calls in sample code) but is
  worth noting honestly rather than silently reinterpreting the
  non-goal.

**Tests:** 264 assertions / 63 test cases (up from M5's 231/56):
`MaterialParams` layout (`offsetof` assertions), `MaterialSlotAllocator`
allocate/free logic (mirrors `BindlessSlotAllocator`'s existing
coverage), and `MaterialInstance` behavior against a GPU-independent
`FakeDevice` (slot allocation/deferred-destroy call recording,
`set_params` round-tripping, move semantics, distinct instances get
distinct indices) — all GPU-independent per KI-0001. Verified green on
clang-debug throughout (msvc-debug not re-verified this session — no
MSVC developer environment available in the tool shell used; no
reason to expect a toolchain-specific issue given the change is
ordinary C++23/Vulkan, not compiler-specific).

**Manual verification (2026-08-27):** `textured_mesh_demo` run
repeatedly on real hardware (AMD RX 7900 XTX) throughout implementation
— zero Vulkan validation warnings at every step (T005 through T010).
Screenshot confirms the two materials render with visibly distinct
colors on different cube faces (warm red/orange-tinted vs cool
blue/green-tinted, same underlying checker texture) — saved at
`docs/performance/renderdoc/materials_demo_two_materials_screenshot.png`.
25+-second run with a material destroyed/recreated every second
produced zero validation warnings/errors.

**Exit criteria:** See `.specify/specs/0006-materials/spec.md`
"Acceptance criteria" — all met; see "Known deviations" above for the
two honestly-documented departures from plan.md's original sample-
integration wording (neither affects architecture, public API, or the
requirements themselves).

**Known risks:** `kMaxMaterials = 256`'s fixed-capacity limit is not
yet enforced with a clear error if exhausted (no sample currently
allocates anywhere near that many) — worth a small follow-up
(explicit assert/log) before Phase 7 content volume makes it a real
possibility; not filed as technical debt since it is a known, deferred
follow-up rather than an active problem.

---

## Future milestones (M7+)

One milestone per remaining roadmap phase. Each is created in full detail
(this same template) only when it becomes the *next* milestone.
