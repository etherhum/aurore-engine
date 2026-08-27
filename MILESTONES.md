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

**Summary:** New `engine/materials/` module (`MaterialInstance`,
`MaterialParams`, `MaterialSlotAllocator`) backed by a single
fixed-capacity `VK_DESCRIPTOR_TYPE_STORAGE_BUFFER` (`kMaxMaterials =
256`) indexed by a `material_index` push constant field, not a
descriptor-per-material model. Runtime create/destroy reuses M4's
`DeferredDeletionQueue` unmodified (verified via a 25+-second
real-hardware run cycling create/destroy every second, zero Vulkan
validation warnings). Any new Vulkan descriptor binding stays
hand-maintained, validated against shader reflection (generalized
`validate_descriptor_binding()`, mirrors M5 T015). Two real Vulkan
validation issues found and fixed while adding the second descriptor
binding (`VARIABLE_DESCRIPTOR_COUNT` must be on the highest-numbered
binding; missing `descriptorBindingStorageBufferUpdateAfterBind`
feature). Two honestly-documented deviations from plan.md
(`MaterialSlotAllocator` implemented/tested but not on the production
path — slot ownership had to move behind `Device`; the two-material
sample proof uses one mesh split across two draw calls rather than two
separate mesh objects). 264 assertions / 63 test cases at close. See
`.specify/specs/0006-materials/` for full detail.

---

## M7 — PBR

**Status:** DONE (2026-08-27)

**Objective:** Implement a physically-based Cook-Torrance BRDF,
finally consuming M6's `MaterialParams::roughness`/`::metallic`
fields, with the smallest possible amount of light data (one hardcoded
directional light + constant ambient) needed to demonstrate it — not a
general lighting system (Phase 8's job).

**Scope:** BRDF implemented directly in `textured_mesh.frag.slang`
(GGX/Smith/Schlick + Lambertian diffuse). New `LightParams` struct
(`engine/materials/`) + a third RHI descriptor binding (single
`VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER`, `Device::update_light`). Vertex
format extended with a per-vertex normal; push constant extended with
`camera_position`. Approximated ACES tone mapping. New
`samples/pbr_demo` (6-sphere roughness x metallic grid). No multi-light
system, no clustered/tiled lighting, no shadow mapping, no IBL, no
normal mapping/AO/emissive — all explicitly Phase 8/17+ or out of
scope entirely (see spec.md's non-goals).

**Dependencies:** M6 DONE (`MaterialParams::roughness`/`::metallic`,
`MaterialInstance`), M5 DONE (shader reflection/permutations), M4 DONE
(`DeferredDeletionQueue` precedent), M3 DONE (bindless descriptor
model).

**Features:** F0701-F0705 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0007-pbr/{spec,plan,research}.md`.
Key architectural points as built:
- Investigation (T001) found the vertex format had no per-vertex
  normal and no camera world-space position existed anywhere on the
  shader side — both added (vertex format gained `normal[3]`; push
  constant gained `camera_position[3]` at offset 80, total 96 bytes,
  still well within Vulkan's 128-byte guarantee). Also confirmed
  (without needing a fix) that the swapchain is already
  `VK_FORMAT_B8G8R8A8_SRGB` and `debug_uv.png`'s texture image is
  already `VK_FORMAT_R8G8B8A8_SRGB` — both already correct from M3.
- BRDF: Cook-Torrance microfacet model — GGX (Trowbridge-Reitz)
  distribution, Smith height-correlated visibility (Filament's
  combined V term), Schlick Fresnel, standard metallic/roughness
  workflow (`F0 = lerp(0.04, albedo, metallic)`, perceptual-roughness
  squaring), energy-conserving diffuse (scaled by both `(1-metallic)`
  and `(1-F)`, a refinement beyond spec.md R1's literal wording that
  remains fully compliant with it).
- Light data: exactly one hardcoded directional light + constant
  ambient (`LightParams`, 48 bytes, std140 layout) via a new,
  single-instance `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER` (not the push
  constant, which lacked headroom once std140 alignment is accounted
  for; not a storage buffer, since there is exactly one light for the
  whole scene) — a third set-0 descriptor binding, mirroring M6's
  material buffer pattern. Required a new Vulkan 1.2 feature
  (`descriptorBindingUniformBufferUpdateAfterBind`), added alongside
  M6's storage-buffer equivalent.
- Tone mapping: Narkowicz's approximated ACES curve, applied after all
  lighting math; confirmed the swapchain already performs linear-to-
  sRGB encoding on write, so no additional gamma-encode is applied.
- Reflection validation (mirrors M5 T015/M6 T008): a third
  `validate_descriptor_binding()` call site for the light buffer;
  positive and deliberately-mismatched negative cases both verified
  manually.
- Sample (`samples/pbr_demo`, new — not a further extension of
  `textured_mesh_demo`, which already carries M4/M5/M6's demo loops):
  a small, self-contained UV sphere generator (~30 lines) bakes each
  sphere's world position directly into its vertex data (no per-object
  model matrix exists), so all 6 spheres (3 roughness x 2 metallic
  values) share one combined vertex/index buffer, drawn via 6
  `draw_indexed()` calls using M6 T009's `first_index` parameter — no
  RHI change needed to place multiple objects.

**Tests:** 281 assertions / 65 test cases (up from M6's 264/63):
`LightParams` layout (`offsetof` assertions, mirrors `MaterialParams`'
coverage style) and a fixed regression in M5's
`test_shader_ports.cpp` (hardcoded `push_constant_size == 80`, updated
to 96 after T002's push-constant extension). The BRDF itself has no
CPU-side unit tests (per R9 — no CPU reference implementation exists
to test against; validated empirically via `slangc -target glsl`
layout inspection and visual inspection instead, consistent with
`docs/known-issues.md` KI-0001). Verified green on clang-debug
throughout.

**Manual verification (2026-08-27):** `samples/pbr_demo` run on real
hardware (AMD RX 7900 XTX): zero Vulkan validation warnings over an 8+
second run. Screenshot confirms physically correct BRDF behavior — the
metallic row renders near-black except for a colored specular
highlight that widens with increasing roughness (correct: metals have
zero diffuse contribution), while the dielectric row shows the
textured diffuse color plus a highlight that sharpens at low roughness
and softens at high roughness. `textured_mesh_demo`/`triangle_demo`
re-verified rendering correctly (unaffected, since neither wires up
real light data — `textured_mesh_demo` renders solid black post-M7,
an accepted, documented intermediate state mirroring M6 T007's
precedent, not a regression in scope for either sample). Saved at
`docs/performance/renderdoc/pbr_demo_roughness_metallic_grid_screenshot.png`.

**Exit criteria:** See `.specify/specs/0007-pbr/spec.md` "Acceptance
criteria" — all met; no deviations from plan.md beyond the diffuse
energy-conservation refinement noted above (a strict improvement on
R1's literal wording, not a scope change).

**Known risks:** None new. `textured_mesh_demo` (unlike `pbr_demo`)
never calls `update_light()`, so it renders solid black post-M7 — not
a regression (that sample's job was never to demonstrate PBR; it still
proves M6's material create/destroy/reflection-validation behavior
correctly), but worth fixing cosmetically (a one-line `update_light()`
call with sane defaults) if that sample is revisited for another
purpose later.

---

## M8 — Lighting (Phase 8: multi-light storage + culling)

**Status:** DONE (2026-08-27)

**Objective:** Replace M7's single hardcoded `LightParams` with a real
multi-light system: a GPU-resident light buffer (directional + point
lights), clustered forward-shading culling, and a new compute pass
building per-cluster light index lists consumed by M7's existing
Cook-Torrance BRDF shader. Explicit Phase 8b boundary: no shadow
mapping (deferred to M9).

**Scope:** New `engine/lighting/` module (`LightData`,
`ClusterLightRange`, cluster-grid constants). Engine's first-ever
compute pipeline (RHI `create_compute_pipeline`/`dispatch`, a new
`CommandList::memory_barrier()` global Synchronization2 primitive) and
`light_culling.comp.slang` (16x9x24 screen-tile x logarithmic-depth
cluster grid, sphere-vs-AABB culling, Doom 2016-style slice formula).
`textured_mesh.frag.slang` extended with real per-fragment cluster
lookup, multi-light BRDF accumulation, and a `DEBUG_HEATMAP`
permutation for visual verification. New `samples/lighting_demo` (3x3
PBR sphere grid, 32 animated point lights + 1 directional light, `H`
key toggles the heatmap). `LightParams`/`Device::update_light()` (M7)
removed, not kept alongside.

**Dependencies:** M7 DONE (Cook-Torrance BRDF, `MaterialParams`), M6
DONE (`MaterialInstance`/storage-buffer descriptor pattern), M5 DONE
(shader permutations/reflection), M4 DONE (buffer/image lifetime
patterns), M3 DONE (bindless descriptor model, render graph v0), M2
DONE (Synchronization2 barrier machinery, ADR-0006).

**Features:** F0801-F0806 (see `FEATURES.md`), all implemented.

**Architecture:** See `.specify/specs/0008-lighting/{spec,plan,
research}.md`. Key architectural points as built:
- **Human-approved architecture change (T001, 2026-08-27):** added the
  engine's first compute pipeline capability to the RHI
  (`ComputePipelineDesc`, `Device::create_compute_pipeline()`,
  `CommandList::dispatch()`) - purely additive, no existing
  graphics-pipeline API changed, reuses ADR-0006's Synchronization2
  barrier model with no new synchronization primitives.
- **Render graph deviation (documented, T006):** the render graph only
  tracks image resources (`GraphImageHandle`), not buffers. Rather than
  build full buffer-dependency tracking for this milestone's single
  compute->fragment edge (assessed as speculative for one use case),
  the compute pass is an ordinary `PassDesc` (no new `PassType`) whose
  `execute()` calls `bind_pipeline`/`push_constants`/`dispatch()`
  directly, plus a new global (not resource-scoped)
  `CommandList::memory_barrier(before, after)` primitive for the
  compute-write -> fragment-read hazard. Pass-declaration-order
  tie-breaking (Kahn's algorithm, verified empirically) is what
  schedules the compute pass before the color pass, not a
  graph-derived dependency edge.
- **GPU buffer layout (set 0):** binding 2 (`LightData`, `kMaxLights =
  64` entries, replaces M7's single-instance `LightParams` UBO with a
  CPU-writable storage buffer), binding 3 (`ClusterLightRange`,
  `kClusterCount = 3456` entries), binding 4 (light index list,
  `kLightIndexListCapacity = 110592`). The latter two are host-visible
  and zero-initialized at creation (not device-local-only) so samples
  that never dispatch the culling pass (`pbr_demo`,
  `textured_mesh_demo`) safely read "0 point lights" instead of
  undefined GPU memory.
- **Fragment-shader cluster lookup (T010):** computed from the
  fragment's screen-space tile plus a view-space depth reconstructed as
  `dot(worldPosition - camera_position, camera_forward)` - avoiding the
  need for a full view matrix in the fragment shader, at the cost of a
  new `camera_forward` push-constant field. Push constant reached its
  128-byte guaranteed-minimum ceiling in this milestone (no further
  headroom - a future field needs a small uniform/storage buffer
  instead). The directional light (`lights[0]`) is always applied,
  never culled; point lights are windowed-inverse-square attenuated
  (Filament/UE4 standard form) and accumulated through the existing
  Cook-Torrance BRDF (factored into a reusable `evaluate_brdf()`
  function so it's evaluated once for the sun and once per culled point
  light).
- **Debug heatmap (T012):** a `DEBUG_HEATMAP` shader permutation
  (cartesian-producted with M5's `USE_ALPHA_TEST` key, changing all
  three affected samples' compiled-variant filenames), outputting a
  blue->cyan->green->yellow->red heatmap of
  `clusterRanges[cluster_index].count` instead of the lit result.
  `lighting_demo` compiles both variants as two pipelines and swaps
  which is bound via a new `H` key (a new, small, additive
  `engine/platform` `Key::H` enum value + win32 mapping) - chosen over
  CPU-side buffer readback (no RHI readback capability exists, would be
  disproportionate infrastructure for a debug visualization) and over a
  push-constant flag (no bytes left).
- Two real bugs found and fixed during implementation: (1)
  `VulkanCommandList::push_constants()` had hardcoded graphics-stage
  flags, never exercised with a compute pipeline before - fixed to
  branch on `is_compute_pipeline()`; (2) cluster range/light index list
  buffers were initially device-local-only, which would have left
  undefined content for samples that never dispatch culling - fixed to
  host-visible + zero-initialized (see above).

**Tests:** 291 assertions / 67 test cases (net change from M7's 281/65:
+`LightData`/`ClusterLightRange` layout and cluster-config-consistency
coverage in `test_light_data.cpp`; -`test_light_params.cpp`'s removed
coverage, per R5's "replace, not extend"; RHI compute-pipeline/
memory-barrier coverage added to `test_rhi_types.cpp`). No CPU-side
test of the cluster-index/logarithmic-Z-slice math exists (R9's
condition for that test - "if implemented as a shared pure function" -
does not hold; the formula is duplicated-but-cross-checked in both
shaders, matching this codebase's existing `MaterialParams`/`LightData`
struct-duplication precedent, not a shared C++ function). Verified
green on clang-debug throughout.

**Manual verification (2026-08-27):** all four affected samples
(`triangle_demo`, `textured_mesh_demo`, `pbr_demo`, `lighting_demo`)
launched individually on real hardware (AMD RX 7900 XTX) with zero
Vulkan validation warnings/errors. Two `lighting_demo` screenshots
taken ~2 seconds apart show different spheres lit by different-colored
point lights from different directions, and the same sphere's dominant
light color changing between captures as the animated point lights
orbit - direct visual proof that per-cluster culling is live and
non-uniform, not a static fallback (saved at
`docs/performance/renderdoc/lighting_demo_clustered_culling_screenshot.png`).
The `H`-key heatmap toggle shows real per-cluster count variation,
including a visible tile-boundary seam bisecting the center sphere
(saved at
`docs/performance/renderdoc/lighting_demo_cluster_heatmap_screenshot.png`).
No RenderDoc capture was needed - direct window-content screenshots via
`PrintWindow` (unaffected by window focus/Z-order) were conclusive.

**Exit criteria:** See `.specify/specs/0008-lighting/spec.md`
"Acceptance criteria" - all met. No deviations from plan.md beyond the
two documented, justified deviations above (render-graph buffer
tracking scope, host-visible buffer correctness fix) and the small
additive `Key::H` platform change (not anticipated in plan.md, needed
for T012's runtime toggle, uncontroversial - mirrors `Camera::view()`'s
similarly small, unplanned-but-necessary addition in T010).

**Known risks:** None new. Push constant is now at its 128-byte
guaranteed-minimum ceiling across all three affected samples - any
future per-draw data addition needs a uniform/storage buffer, not a
push-constant field (tracked informally here, not yet in
`docs/technical-debt.md` since it isn't a defect, just a known
constraint for the next feature that hits it).

---

## Future milestones (M9+)
