# Technical Debt Registry

Reconciled: 2026-10-06 under the current user-authorized architectural audit.
Amended: 2026-10-09 — preserve the resolved ownership decision while
indexing its viewport exception and historical authorization boundary.
Entries record deferred corrective work, its impact, evidence, and exit
trigger. Accepted architecture limits live in [known-issues](known-issues.md);
planned product scope lives in [ROADMAP](../ROADMAP.md) / [FEATURES](../FEATURES.md).
Capability/provenance gaps below are not reported as engine runtime bugs.

### M42 audit disposition

[ADR-0042](decisions/ADR-0042-layering-and-hygiene.md) decisions 6 and 10 resolve these
[audit](audit/2026-12-codebase-audit.md) findings or assign them to [M43](../.specify/specs/0044-backend-neutral-rhi/tasks.md).

| Finding | Disposition at 0043:T008 |
|---|---|
| ED-6 | Closed. Hierarchy Undo and Redo dispatch editor commands. Both actions finish the stroke and rebuild Play terrain. |
| CORE-15 | Closed. [Sidecar layouts](../engine/scene_io/include/aurore/scene_io/sidecars.hpp) specify raw little-endian heights, RGBA8 weights and versioned little-endian instances. Revisit Jolt determinism at Metal parity. |
| RHI-12, RHI-9 | Tracked in [KI-0018](known-issues.md#ki-0018--m19-renderereditor-residual-hazards-found-by-the-convergence-review). M43 T001 resolved upload bounds, flush and frame count; T002 resolved frame recovery and typed device loss. |
| RHI-17 | M43 T003 unifies ShaderStage. The generation pool was dropped because 64-bit IDs are never reused. |

### M43 audit disposition

[ADR-0043](decisions/ADR-0043-backend-neutral-rhi.md) and [0044](../.specify/specs/0044-backend-neutral-rhi/tasks.md) resolve these
[audit](audit/2026-12-codebase-audit.md) findings.

| Finding | Disposition at 0044:T009 |
|---|---|
| RHI-1, RHI-2, RHI-13 | Closed by T006 to T008. Feature state belongs to `SceneRenderer`; shaders declare parameter blocks that C++ binds by name. |
| RHI-3, RND-2, RHI-17 | Closed by T003: shader blobs resolved by name, one `ShaderStage`, and a Metal-source probe without failures. |
| RHI-4, RHI-9 | Closed by T002: push-constant size per pipeline, frames that survive an exception, typed device loss. |
| RHI-7, RHI-12 | Closed by T001: capabilities, frame count, bounds-checked and flushed uploads. |
| RHI-8 | T005 consolidated uploads. Compute jobs and readbacks still block their caller by contract. M45 uses the graphics queue. The dedicated transfer queue remains deferred under [ADR-0043 Decision 6](decisions/ADR-0043-backend-neutral-rhi.md), amended 2026-12-21. The Vulkan RHI owner should profile copy waits and frame-time tails during world partition streaming before introducing another queue. |
| RHI-10 | Partly closed. The bindless table is bounded by the device. The material, light, cluster and cascade caps have one definition (`shaders/layouts`) but stay compile-time constants; M44's quality profiles own the shadow resolution. |
| RHI-11 | Partly closed: memory budget (T001) and timings. Indirect-count draws, dispatch-indirect and a pipeline cache wait for a first caller (ADR-0043 Decision 10). |
| RHI-14 | Partly closed: the 680-line descriptor constructor is gone. 0052:T001 split `create_sampled_image`. `create_graphics_pipeline` (about 190 lines) is still long; split it when a task next changes it. |
| RHI-15, RND-3 | Closed by T004: GPU layouts and push constants are generated from Slang. |

### M44 audit disposition

[ADR-0044](decisions/ADR-0044-graph-frame-pipeline.md) and [0045](../.specify/specs/0045-graph-frame-pipeline/tasks.md) resolve these
[audit](audit/2026-12-codebase-audit.md) findings.

| Finding | Disposition at 0045:T009 |
|---|---|
| RND-1, RND-12 | Closed by T001 and T002: one graph per view for the editor, the previews and `lighting_demo`; a cycle throws; one default clear colour. |
| RHI-5 | Closed by T001, T005 and T009: the graph owns every barrier of the renderer, the editor and the samples, and derives the store operations. |
| RND-4 | Closed by T007: four quality profiles, switched live and kept per machine. |
| RND-5 | Closed by T006 for CPU culling. GPU-driven mesh culling needs its own ADR (ADR-0044 Decision 5). |
| RND-7 | Closed by T003 to T005 and T008: feature modules; `SceneRenderer` orchestrates. |
| RND-8 | Closed by T008: the sky's environment is built in the frame, over several frames. |
| RND-9 | Open by decision: `ViewDesc` separates the output size from the render size, but there is no render scale, TAA or upscaler (ADR-0044 Decision 6). |
| RHI-10 | The shadow map's size and the number of cascades follow the quality profile (T007). The material, light and cluster caps stay compile-time constants. |

---

### TD-0001 — Render Graph vs RHI synchronization ownership undecided

**Status: RESOLVED (2026-08-18) — see ADR-0006.**

- **Problem:** ADR-0003 intentionally deferred the exact split of
  responsibility for Vulkan synchronization (barriers, semaphores) between
  the future Render Graph and the RHI layer.
- **Resolution:** [ADR-0006](decisions/ADR-0006-render-graph-synchronization.md)
  decided the graph owns scheduling for declared graph resources while
  RHI exposes raw synchronization primitives. The 2026-10-06 reconciliation
  and 2026-10-09 correction bound existing swapchain, synchronous-upload,
  and editor-viewport paths; see
  [KI-0003](known-issues.md#ki-0003--out-of-graph-swapchain-and-upload-synchronization).
  The original ownership question remains resolved; it does not prove
  all current synchronization is graph-owned or promise general ping-pong /
  multi-queue scheduling. ADR-0006 preserves original intent, as-built
  evidence, and the distinction between approval of the offscreen RHI
  capability and unestablished separate historical bypass approval.
  Current approved reconciliation is not retroactive approval, nor a
  scheduled renderer migration.

---

### TD-0002 — Bindless descriptor slot reuse vs. in-flight command buffers

**Status: RESOLVED (2026-08-26) — see spec 0004
(`.specify/specs/0004-resource-lifetime-correctness/`).**

- **Problem:** `VulkanBindlessDescriptors::destroy_texture` (M3,
  `engine/rhi/vulkan/src/vulkan_descriptors.cpp`) froze a bindless slot
  index back to the allocator and destroyed the underlying image
  immediately, with no guarantee a previously-recorded, still in-flight
  command buffer wasn't still referencing it (GPU-level use-after-free
  risk). The same immediate-destroy hazard existed for
  `Device::destroy_buffer`/`destroy_image`/`destroy_pipeline`.
- **Resolution (M4):** a generic, Vulkan-free
  `DeferredDeletionQueue` (`engine/rhi/vulkan/src/
  vulkan_deletion_queue.hpp`) now gates all four destroy paths.
  Destroying a resource schedules its actual Vulkan destruction (and,
  for textures, its bindless slot free) instead of running it
  immediately; the queue is flushed once per frame at the existing
  per-frame in-flight-fence "safe point," and unconditionally at
  `Device::wait_idle()`. A resource becomes eligible for real
  destruction only after the frame slot that could have last
  referenced it has cycled back around (`kMaxFramesInFlight = 2`
  frame-advances), per the fence-gated per-frame-slot deferred-deletion
  pattern documented in spec 0004's research.md (grounded in official
  Vulkan documentation and a matching production fix in RetroArch).
  Verified empirically: `samples/textured_mesh_demo` extended to
  destroy+reload its texture on a fixed cadence while the render loop
  keeps running (not just at shutdown) — bindless slots correctly
  alternate/reuse, zero Vulkan validation warnings across many
  destroy/recreate cycles.

---

### TD-0003 — Analysis and sanitizer execution capability needs recorded proof

**Status: RESOLVED locally (2026-10-09). Classification: verification capability
debt, not a reproduced engine bug. CI publication evidence remains in 0016:T007.**

- **Problem / impact:** the ordinary compiler/test matrix does not establish
  a completed clang-tidy, AddressSanitizer, or UndefinedBehaviorSanitizer
  execution. New adapters/presets are configuration until actually exercised;
  do not backdate their introduction as historical milestone proof.
- **Owner / path:** [toolchain capability instructions](setup/toolchain.md),
  [quality adapter](../scripts/verify_quality.ps1), and [CMake presets](../CMakePresets.json).
- **Resolution / exit:** run analysis against its real compile database and
  run each supported sanitizer configuration. Record tool/runtime versions,
  exact command, scope, and pass/failure. If a check cannot run, record the
  concrete missing runtime/tool support and a revisit condition rather than
  claiming a pass or silently skipping it. A supported-but-not-run check is
  distinct from an unsupported platform capability.
- **Observed resolution:** MSVC/Clang Debug/Release and both Debug sanitizer
  builds/tests ran on Windows x64 VS19.51/LLVM22.1.8; sanitizer fault probes
  distinguish clean exit0 from detected heap-use-after-free / signed-overflow
  exit1. Real clang-analysis ran all configured families with the approved
  blocking/advisory classification. Commands/results and durable publication
  references belong to [0016 tasks](../.specify/specs/0016-development-protocol/tasks.md).
  This does not backdate old gates or establish GPU/UI correctness.
- **Revisit:** compiler/runtime/CI changes; retain independent rendering
  acceptance ([KI-0001](known-issues.md#ki-0001--local-gpu-coverage-and-ci-limits)).

---

### TD-0004 — Job-system baseline provenance

**Resolved 2026-12-20 by 0046:T001.** The new
[before/after measurements](performance/job-system-baseline.json) include
source revisions, CPU, compiler, preset, command, method and samples.
The old undated result remains in Git history. The sequential control
varied between binaries, so compare parallel timings directly.

### TD-0005 — Windows clang-cl ASan exception-cleanup compatibility workaround

**Status: TEMPORARY_WORKAROUND (2026-10-09). Severity: medium. Owner:
shader-system/toolchain; no loss of sanitizer coverage or exception contract.**

- **Observed:** LLVM22.1.8 / MSVC19.51 / Windowsx64 ASan passed 134/135
  tests but fast-failed on malformed reflection JSON. Native WinDbg observed
  two C++ throws then an AV during temporary-string cleanup in the reflection
  translation funclet. This is stronger than the original exit code; the
  precise upstream codegen defect is not established as a known fixed issue.
- **Original workaround (replaced 2026-12-21):** [reflection translation](../engine/shader_system/src/reflection_json.cpp)
  formats the same std::runtime_error in an ordinary, fully instrumented
  private frame, explicitly non-inlined only under Windows Clang ASan. Parsing,
  exception type/message and the original regression test are unchanged.
  The complete ASan suite then passed 135/135. An outlined-instrumentation
  comparison did not fix the failure and was removed; no annotation, test,
  ABI check or sanitizer check was disabled.
- **Evidence / exit:** 0016:T004b owns native stacks, before/after results and
  fault probes. On a matched LLVM/compiler-rt upgrade, reproduce the original
  inline form in an isolated build; remove this workaround only after the
  original malformed-JSON scenario, full suite and memory-fault probe pass.
- **Spread (2026-11-04/05, 0022:T005, PR#128):** the same "throw outside the catch handler"
  pattern affected texture import, texture and material resolution, editing and saving
  before the 0046 asset split (clang-asan `0xc0000409` on the first CI run of
  PR#128, fixed in `f1f377f`) as well as `project.cpp`. New code that must report a
  failure captures the message inside the handler and throws or returns after it.
- **Spread (2026-12-11, 0038:T004a, PR#250):** `simulation::PhysicsSync::create_tree_trunks`
  first undid its partial creation in a catch-and-rethrow; the clang-asan job failed it as
  `0xc0000409` on the first Ready run, and it now uses a scope guard like `EnvironmentBuilder`.
- **Spread (2026-12-21, first hosted CI run):** the non-inlined helper of the reflection parser was not enough with the
  newer compiler of the GitHub image. The parser now throws after its handler too, and the helper is gone.
- **Spread (2026-12-23, 0047:T018), closes the 0046:T008 follow-up:** three hidden GPU cases aborted in
  clang-asan as `stack-overflow`: two in `recover_frame`, called from a handler of `render_frame`, and one at the
  `throw;` of `VulkanUploadService::submit_and_wait`. A stack of 8 MB instead of 1 MB changed nothing, so the stack
  was not full. Both functions now keep the exception, leave the handler, then recover and rethrow. All ten
  `aurore_tests.exe "[gpu]"` cases pass in clang-asan. CI has no GPU and still does not run them. Other handlers in
  `engine/rhi/vulkan/src` clean up and rethrow inside the handler; no test reaches them, so apply the same change
  if one aborts.

### TD-0006 — Retained static-analysis advice needs scoped triage

**Status: OPEN (2026-10-09). Severity: low. Owner: quality and affected modules.**

- The first full analysis emitted 3,815 diagnostics with repeated header
  reports. The human approved an explicit blocking/advisory distinction,
  not blanket suppression or a declaration that every warning is harmless.
- All original families remain enabled. [.clang-tidy](../.clang-tidy) owns
  the blocking list; CI retains native advisory output with its revision/tool
  context. Review relevant advice when a module changes, especially before
  public API, layout, memory/threading or cost tradeoffs; do not mass-autofix
  enums, array APIs or signatures merely to satisfy a generic suggestion.
- Exit is evidence-backed module-local triage/disposition with applicable
  behavior/performance proof, not deleting the report or rewriting the policy
  without approval. This backlog does not weaken tests/sanitizers/format gates.


### TD-0007 — Editor lit-scene performance baseline is a one-off Debug sample

**Status: OPEN (2026-11-02). Classification: measurement coverage debt. Severity: low. Owner: editor/scene renderer ([0021](../.specify/specs/0021-editor-lit-scene-rendering/spec.md)).**

**Update (2026-12-04, 0029:T005):** M26 committed the first editor timing record, deliberately narrow: ADR-0026 section 8's one log line per Play session at Stop (bodies, frames, physics ticks, mean and maximum CPU frame time, Play copy time, Stop time; no per-frame log, no GPU timestamp, nothing outside Play). 0029:T004 recorded its figures (the T004 evidence and ADR-0026 convergence notes). The items below stay open for edit-mode, GPU and Release figures.

**Update (2026-12-03, 0026:T005):** M24's T004 could not take the approved collider-outline frame-cost measurement because the editor still has no committed frame-timing log; the human skipped it. The same hook would serve the M26 Play/Stop scenarios (T000 of 0029 decides whether a measurement mechanism is approved).

- **Problem / impact:** the only editor lit-scene figures are the
  [0021:T006 baseline](performance/editor-lit-scene-baseline.md): GPU timestamps of
  the whole recorded frame from a throwaway, uncommitted patch, in a Debug build with
  validation on and an idle-clock GPU, for three scenes. There is no committed
  measurement hook, no Release or validation-off figure, no driven-clock or
  repeatable-run figure, no CPU frame time (the draw collection, light feed,
  `SceneRenderer::begin_frame` and the ImGui frame build were outside what was
  timed) and no instance-buffer growth or many-texture scenario. The figures are not
  a portable performance promise and approve no budget.
- **Update (2026-11-05, 0022:T006):** the M20 trigger has fired. A second one-off
  baseline exists: [textured-material-baseline.md](performance/textured-material-baseline.md)
  (the same throwaway timestamp patch plus two sampler switches, Debug, validation on,
  a 2194x1331 image so it is not comparable with the M19 figures). Still open: no
  committed hook, no Release or locked-clock figure, no CPU frame time, no 2K-4K load
  time, no isolated shader cost, no third material set, no mesh-memory or material-buffer
  figure; M21 previews (many textures, several views) are the next natural trigger.
- **Update (2026-11-09, 0023:T005):** the M21 trigger has fired. A third one-off record exists:
  [asset-browser-baseline.md](performance/asset-browser-baseline.md) (the same throwaway
  timestamp patch plus a counter patch in `asset_preview.cpp` and a CPU timing test, Debug,
  validation on, a 1318x664 image, so not comparable with the earlier figures): the preview cost
  of a 1440-asset sweep, 15.81 MiB for the 256-entry cache, the transient slot reuse, the catalog
  scan and list-build times at 100/1000/5000 entries and a cap scenario. Still open, in addition to
  the items above: no committed hook, no Release or locked-clock figure, no frame-time
  distribution (240-frame means only), no isolated per-asset preview cost, no first-view latency
  and no real (non-tiny) asset sizes; a 5000-entry scan and list build costs about 1.6 s in Debug.
- **Resolution / exit:** a reviewed, approved measurement mechanism (a public RHI
  timestamp or profiler-marker call is an ADR-0003 gate, so it needs its own
  approval) and a repeatable protocol, taken in a Release configuration where the
  environment allows. Never infer a budget from the recorded numbers.
- **Reason deferred / trigger:** ADR-0020 §8 approved recording, not judging. Revisit
  when M20 adds per-draw texture sampling (the research file's measurement scenarios
  compare against this baseline) or when a frame-time regression is suspected.

### TD-0008 — Asset thumbnails have no disk cache (M21 approved decision)

- **Classification / status:** deliberate deferral; OPEN; low until measured.
- **Owner:** [ADR-0022](decisions/ADR-0022-asset-browser-placement.md) section 4 (0023:T000, approved 2026-11-06), 0023:T003.
- **Problem / impact:** thumbnails live in an in-memory LRU of 256 entries and are regenerated each session. A first view of a large catalog can incur decode, upload and preview rendering costs.
- **Revisit (0046:T008):** background decode is available. [Previews](../editor/asset_preview.cpp) now request residency handles and can reuse scene resources. The M21 transient-load measurements below predate that change. Measure first-view latency with the current path before proposing a disk cache. The M45 scene load measurements do not isolate thumbnail latency.
- **Update (2026-11-09, 0023:T005):** measured in a Debug build ([record](performance/asset-browser-baseline.md)): a sweep over 1440 assets rendered a preview on 5.7-7.8% of the frames, adding about 0.003 ms of GPU time to the frame mean and at most 0.026 ms of wall time over the vsync pace; the 256-entry cache costs 15.81 MiB. No first-view latency in isolation and no hitch distribution were captured, so the exit condition below has not fired; the catalog scan and the first list build (about 1.6 s at 5000 entries in Debug) are the larger first-session cost.
- **Resolution / exit:** a disk cache (a whole-image RHI readback, a PNG writer, a location beside the project that does not touch sidecars, an invalidation rule on content hash and preview version) approved as its own decision once 0023:T005's measurements show an unacceptable first-view latency or hitch, or background decode is approved.
- **Reason deferred / trigger:** a disk cache needs a public RHI change and a new file format (ADR-0003 and format gates); Unreal and Godot persist thumbnails, so the revisit is expected.

### TD-0009 — Latent items and untested boundaries left by the M21 convergence review

- **Classification / status:** accepted debt; OPEN; low (no current trigger, each is a latent or cosmetic item found by the independent convergence review of 0023 on 2026-11-09 and not fixed in 0023:T006).
- **Owner:** [0023:T006](../.specify/specs/0023-asset-browser-placement/tasks.md) (the review record); the first task that touches the named code; M22's preview environment (0024:T005) kept the preview isolated and did not address these items.
- **Items:**
  - `AssetPreview::clear()` retires up to 257 ImGui sets that stay allocated for 2 submitted frames; a future project change could overflow the pool (about 270). Add a `wait_idle()` plus an immediate release in `clear()` when a project change exists (today it runs only at teardown, which already waits).
  - `preview_rig_color` takes `normalize(cross(F, up))`, which is NaN when the camera looks along the Y axis; the current preview directions never do.
  - A material edit re-pends the preview pane even when the Assets window is closed, and a continuous edit keeps the pane and that material's thumbnail on the placeholder until it stops (the pane outranks every thumbnail).
  - The Refresh status line never clears, and its text names a rescan that no longer describes later imports.
  - `place_cataloged_mesh` places an already resident mesh even after its catalog entry or source is gone (`resolve` answers `AlreadyLoaded` first); unreachable from the UI today.
  - The "displayed image equals the submitted frame" gate of `ViewportPanel::drop_point_at` has no CPU test (the geometry it calls is tested).
  - Untested boundaries: a rescan keeping resident textures and materials (only a mesh is checked), `entries()` not being rebuilt at an unchanged revision, a count of "reported once" log lines, `place_cataloged_mesh` with a model without nodes (it throws after `resolve`, leaving the asset resident), a CPU round trip of a placed entity, the shader's `& 2u` against `kInstanceFlagPreviewRig`, and the preview renderer's instance-buffer growth (`instance_capacity` 64 while a model can have more draws; growth runs inside the `render_frame` callback, the KI-0018 hazard).
- **Update (2026-12-22, 0047:T012):** the editor's RHI UI renderer (`editor/ui`) names images by generation-checked tokens and binds each per frame, without a descriptor pool. The first item goes away when 0047:T013 moves `AssetPreview` to those tokens and removes the ImGui Vulkan backend.
- **Update (2026-12-22, 0047:T013):** the first item is resolved. `AssetPreview` and the views register UI tokens, a retired preview's token ends at once and its image goes through the device's deferred destruction; there is no pool to overflow and no delayed release queue.
- **Resolution / exit:** fix each with a behavioral test when the owning code is next changed; none blocks a feature.
- **Reason deferred / trigger:** bounded-scope convergence (no new mechanism in a closing task); each item needs a design choice or a device-level test seam that is not justified alone.

### TD-0010 — The processed environment has no disk cache (M22 approved decision)

- **Classification / status:** deliberate deferral; OPEN; low until measured.
- **Owner:** [ADR-0023](decisions/ADR-0023-hdr-skylight.md) section 3 (0024:T000, approved 2026-11-28), 0024:T003.
- **Problem / impact:** the GPU environment build (source cube chain, six prefiltered levels, the diffuse SH) runs again every time an environment is built: each project open, scene load and environment change decodes the `.hdr`, projects the 9 SH numbers on the CPU and runs about 15 blocking compute submissions. 0024:T003 measured it on the 1024 x 512 sample at about 6 ms of image creation, upload and jobs plus about 54 ms of CPU projection and packing in a Debug build, 9.5 ms and the same CPU time for the first build that also made the BRDF lookup (RX 7900 XTX, [ADR-0023 as-built](decisions/ADR-0023-hdr-skylight.md)); a 4096 x 2048 source (about 16 times the pixels) is an unmeasured hypothesis.
- **Resolution / exit:** an on-disk processed cache (the specular chain and the 9 coefficients beside the project, never in the sidecar, invalidated by the content hash and a build version) needs a whole-image RHI readback (an ADR-0003 gate) and a file format (a format gate), so it is its own decision, brought to the human only when a measured load time is unacceptable or the CPU projection becomes the bottleneck.
- **Reason deferred / trigger:** ADR-0023 section 3 approved building at load without a cache; the revisit trigger is a 4096-wide environment whose load stall is noticeable or the Release CPU projection exceeding a frame budget (not measured in Release).

### TD-0011 — Latent items and untested boundaries left by the M22 convergence review

- **Classification / status:** accepted debt; OPEN; low (no current trigger; each item was found by the 0024:T007 convergence review on 2026-12-01 and is not a defect of the delivered behaviour, which the live acceptance covered).
- **Owner:** [0024:T007](../.specify/specs/0024-hdr-skylight/tasks.md) (the review record); the first task that touches the named code.
- **Items:**
  - The background shader's id write ({0xFFFFFFFF, 0}, the null entity) has only a compile and reflection test; a wrong value was found live and fixed. A CPU test cannot read the target, so a future pick-path test seam or a live check keeps it covered.
  - Nothing checks on the CPU that the lit shader's and the background shader's yaw rotations agree (`environment_direction` is shared, so they cannot diverge today).
  - Resize, minimize and project-change release of the environment have no CPU test (the T006 soak covered minimize/restore; a project is opened once per process).
  - `assets::clamp_radiance_to_half_range`, `lighting::half_bits_to_float`, `lighting::equirect_uv` and `lighting::evaluate_diffuse_sh` have no product caller (tests and the CPU reference only); `EnvironmentState` keeps the decoded float image of the one resident environment (6 MiB at 1024 wide, 24 MiB at 2048 wide, measured) for the diffuse projection only.
  - `engine/lighting/src/light_data.cpp` was an empty scaffold from spec 0008. **Resolved by 0025:T002:** it holds the falloff of the lights.
  - Not measured: Release or clang timings, a 4096-wide environment, the thumbnail cost with an environment (waived), displays other than 100% scale.
- **Resolution / exit:** fix each with a behavioural test when the owning code is next changed; none blocks a feature. M23 changed `LightData`, the light shaders and the editor's light surface, but not the code of the open items (0025:T008).
- **Reason deferred / trigger:** bounded-scope convergence (no new mechanism in a closing task).

### TD-0012 — enkiTS 1.12 counts finished graph dependencies without acquiring

- **Classification / status:** accepted debt in a dependency; OPEN; low. Found by 0047:T005 on 2026-12-22 with ThreadSanitizer, which the Windows toolchain does not have.
- **Owner:** [0047:T005](../.specify/specs/0047-cross-platform/tasks.md); the next task that updates enkiTS.
- **Impact:** `TaskScheduler::TaskComplete` increments `m_DependenciesCompletedCount` with release order only (also on upstream's main branch that day). A graph node with several predecessors was therefore ordered only after the last one to finish, and an arm64 processor could show it stale data from the others. No wrong value was seen in 6.8 million joins on an M2 Pro, and no engine code runs such a graph yet.
- **Workaround:** `Pool::run` makes such a node acquire the completion of each predecessor first; a [test](../tests/test_job_system.cpp) covers it. ThreadSanitizer still reports `Dependency::ClearDependency` against the plain read of `m_DependenciesCount` in `TaskComplete`. That read precedes the release increment that leads to the write, so arm64 cannot reorder them.
- **Resolution / exit:** an enkiTS release that increments with `memory_order_acq_rel`; then remove the workaround and check again with ThreadSanitizer.
- **Reason deferred / trigger:** patching the port changes a dependency on every platform, which needs approval.

### TD-0013 — The RHI UI renderer records more slowly than ImGui's Vulkan backend

- **Classification / status:** CLOSED (2026-12-25, 0051:T012): the cost is Vulkan validation, not the renderer. In Release without the layer the new interface takes 0.032 ms of CPU a frame, its 16 `bind_group` calls 0.008 ms together, so a cache of groups is not worth a change of the RHI's lifetime rules. Figures: [editor UI baseline](performance/editor-ui-baseline.md#the-new-interface-m49--0051t012). The text below is the record of 0047:T013.
- **Owner:** [0047:T013](../.specify/specs/0047-cross-platform/tasks.md); closed by [0051:T012](../.specify/specs/0051-editor-ui/tasks.md).
- **Impact:** the editor's UI costs 0.20 ms of CPU a frame against 0.108 ms on the old backend; the GPU pass is unchanged (0.059 against 0.058 ms). Translation takes 0.03 ms and buffer writes 0.007 ms. The rest is recording: 9 `bind_group` calls a frame (the font atlas and the panels' images alternate) at about 9 µs each, since each validates the group and writes a fresh descriptor set from the frame's arena where the old backend bound persistent sets, plus about 3.6 µs per draw of checked command recording. Release figures were not measured.
- **Workaround:** none needed at this size: 0.1 ms of a Debug frame.
- **Resolution / exit:** reuse a written group for the same view within a frame (in the RHI's bind-group writer or a per-image cache in the renderer), then measure again in Debug and Release.
- **Reason deferred / trigger:** a cache of bind groups changes the RHI's descriptor lifetime contract (ADR-0043), which needs a decision; revisit if the UI draws many more images or the cost shows in a Release profile.
