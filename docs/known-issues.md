# Known Issues Registry

Reconciled: 2026-10-06 under the current user-authorized architectural audit.
Amended: 2026-10-09 — bounded viewport/graph and cache/GPU lifetime facts;
same approved reconciliation, no new runtime verification or feature scope.
Acceptance receipt: 2026-10-12 — human verification of M14's full live/cache
workflow and acceptance of missing historical pre-M15 captures; no new agent
runtime observation or future validation-policy change.
Severity levels: critical, high, medium, low. Entries distinguish verified
bugs, accepted limitations, architectural constraints, and validation gaps.
A pending proof is not a runtime bug; a prospective risk is not a reproduced
failure. Feature scope belongs in [ROADMAP](../ROADMAP.md) /
[FEATURES](../FEATURES.md), not automatically in this registry or debt.
[Architecture navigation](architecture/overview.md) links the owning decisions.

## KI-0001 — Local GPU coverage and CI limits

- **Classification / status / severity:** validation capability gap; OPEN; medium.
- **Owner:** rendering verification, [runner setup](setup/self-hosted-runner.md).
- **Local automation (0042:T007-T008):** the [agent procedure](../.agents/procedures/live-editor-check.md)
  runs selected comparisons during development and the full suite at milestone
  convergence. The twelve 1080p views cover sky, clouds, fog, clustered lights, materials,
  terrain and vegetation. The RX 7900 XTX reproduced them at zero RGB error.
  Editor UI, other GPUs and unrepresented scenarios need separate checks. CI
  verifies PNG headers and comparison logic. Service rendering remains unmeasured
  by decision (ADR-0040 Decision 7 amended 2026-12-17).
- GitHub-hosted Windows runners' lack of a real Vulkan GPU motivated manual
  verification. CI runs on those machines again
  ([ADR-0050](decisions/ADR-0050-hosted-ci-runners.md)); it does **not** establish automated instance/device,
  swapchain, rendering, interaction, or validation-layer coverage.
- **On a Mac (0049:T004):** the same views run on the M2 Pro, exactly against a Mac set (KI-0029 names two exceptions) and with the FLIP limit against
  the Windows set. The hosted Macs have no GPU with Metal 4 either, so this stays a local check.
- Hosted Macs have no Metal 4 (0048:T004), so the Metal backend has the same limit. The hidden `[gpu]` cases run by hand
  on both machines ([toolchain](setup/toolchain.md), [macOS](setup/macos.md#metal-backend)).
- [CI](../.github/workflows/ci.yml) build/CTest jobs alone are not evidence
  of a GPU scenario. A rendering feature still needs the real-hardware
  checks required by its spec before closure.
- 0024 (M22): the GPU environment filtering (`environment_*.comp.slang`) and the lit IBL shading cannot run in CI either; the CPU reference (`tests/test_environment_filtering.cpp`) pins the formulas, and the real-GPU comparison and the live matrix were recorded at 0024:T003 and 0024:T006.
- **Existing evidence:** M2's 2026-08-25 RX 7900 XTX triangle run and
  [RenderDoc capture](performance/renderdoc/triangle_demo_frame1257.rdc)
  remain historical evidence, not a pass for later features.
- **Scoped capability evidence (2026-10-14):** [0018:T003](../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks)
  exercises the real validation-enabled integer MRT/synchronous readback,
  repeated reuse and image recreation on RX7900XTX, not automated CI GPU or
  whole-editor picking acceptance. Actual staging is host coherent; the
  device exposes no host-visible noncoherent memory type, so no noncoherent
  execution coverage is asserted. Future suitable-hardware validation remains
  conditional on actual memory availability, not source inspection.
- **Real mesh-path evidence (2026-10-14):** [0018:T003a](../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks)
  exercises production ViewportPanel/shaders on real Vulkan hardware: actual
  procedural/imported/world/index/depth/clip/tie/hole IDs, old-texel reads,
  scene/generation/intent and image/submission lifetime boundaries. This is
  task-scoped GPU evidence, not a CI GPU harness or interactive mouse/DPI/layout
  acceptance. T004/T006 retain those scenarios; no noncoherent pass is inferred.
- **Revisit / exit:** local scripted coverage is established for those views.
  Revisit the remaining CI gap when contributors or platforms multiply or a
  missed regression justifies a GPU job. Require validation logs and explicit
  scenario coverage before claiming unattended runner support.

## KI-0002 — M14 live save-reload verification human-confirmed

- **Classification / status / severity:** historical validation gap; RESOLVED by
  human full-workflow acceptance on 2026-10-12; medium.
- **Owner:** [0014 tasks T011/T012](../.specify/specs/0014-asset-pipeline-foundation/tasks.md).
- T009's genuine import/render evidence remains historical. At the audit,
  live save/reload and repeated-load upload count were not established;
  component JSON checks and construction arguments were not substitutes.
- **Resolution:** the human selected **Full workflow manually verified**:
  import/render/save/reload, same mesh, clean Vulkan validation and repeated
  loading with only one upload. T011 retains the exact option/description.
  Missing historical captures are waived. No agent-witnessed run, raw log,
  runtime revision/preset/GPU/driver or saved-scene identity is fabricated.
- T012 records completed documentary delivery/CI and milestone closure. The human
  confirmation does not add cross-session procedural-ID resolution or
  automatic asset discovery; [ADR-0011](decisions/ADR-0011-asset-identity.md)
  retains the unchanged architecture and known limitations.

## KI-0003 — Out-of-graph swapchain and upload synchronization

- **Classification / status / severity:** bounded as-built synchronization exceptions; ACTIVE; medium.
- **Owner:** [ADR-0006](decisions/ADR-0006-render-graph-synchronization.md),
  including its historical approval boundary; viewport detail in
  [ADR-0010](decisions/ADR-0010-editor-architecture.md#viewport-deviation-and-approval-boundary).
- Device frame orchestration owns swapchain acquire/present transitions
  and binary semaphore/fence flow. Uploads own their transitions and
  copies outside graph execution. Since 0044:T005 `VulkanUploadService`
  batches them between two full memory barriers, submits the batch before
  the next frame, job or readback and signals a timeline semaphore; only a
  full staging ring makes an upload wait.
- **Closed: the viewport part.** Since 0045:T002 each editor view and each
  asset preview builds one render graph per frame with
  `SceneRenderer::add_passes` and imports its images, so neither places a
  transition ([ADR-0044](decisions/ADR-0044-graph-frame-pipeline.md)
  Decision 2). Since 0045:T009 no code of the renderer, the editor or the
  samples places a barrier by hand (`tests/test_graph_barriers.cpp`). Since
  0047:T013 the views and previews name their images by UI tokens, so a
  resize or a preview's retirement no longer waits for the device: the token
  ends at once and the device defers the image's destruction.
- **Named readback exception:** [ADR-0017](decisions/ADR-0017-viewport-picking.md)
  explicitly approves the bounded synchronous RG32 pixel transaction added
  in 0018:T003. Backend alone restores attachment/transfer state, establishes
  staging host visibility, waits for its submission and invalidates
  through VMA. The caller owns initial/write-reuse attachment transitions;
  no automatic state inference or general graph bypass is added.
- **Supported graph domain:** since 0045:T001 the graph handles repeated
  writes and reads, images by mip level and layer, buffers and transient
  resources, and it refuses cycles
  ([ADR-0006 amendment](decisions/ADR-0006-render-graph-synchronization.md#amendment-2026-12-19-graph-v2)).
  Async compute passes run on a second queue, with the waits the graph
  derives (0045:T005b).
- **Revisit:** frame-orchestration changes, graph swapchain imports/Present,
  multi-queue/asynchronous upload work, or access patterns outside that graph domain. Define a single
  owner and initial/final-state contract before removing/adding transitions;
  obtain approval for changed boundaries. No duplicate graph/RHI barriers
  or automatic migration is authorized.
- **Blocking compute jobs (0024:T001a, ADR-0023 sections 3 and 4):** `Device::run_compute_job` is a named synchronous exception like the pixel readback: the upload service records the caller's compute commands in its own command buffer, submits them on the graphics queue after the pending uploads and waits for them before returning, outside `render_frame` and the graph (a call while a frame records is refused). The caller owns every image transition and the resting state; the RHI tracks no state. `EnvironmentBuilder` records each job as a render graph of its own (0045:T009), and the sky's environment no longer uses jobs (0045:T008). It is used once per environment build, plus once for the BRDF lookup (0044:T006: 2.8 to 6.3 ms for a build on an RX 7900 XTX, Debug), adds no per-frame synchronisation owner and no frame-in-flight hazard, and is not a general compute-scheduling or graph-bypass policy; the same revisit conditions apply.

## KI-0004 — Push-constant headroom and hand-maintained layouts

- **Classification / status / severity:** renderer constraints; ACCEPTED; low.
- **Owner:** [0008 lighting](../.specify/specs/0008-lighting/spec.md),
  [ADR-0007](decisions/ADR-0007-shader-language.md).
- Since 0044:T002 each graphics pipeline declares its own `push_constant_size`, checked against
  the device limit, as compute pipelines do; the backend no longer fixes a 128-byte range or
  describes the renderer's layout. The lit shape (`LitPushConstants`, shaders/layouts/frame.slang) still
  fills the 128 bytes every device guarantees, so new per-draw fields there need an approved
  uniform/storage representation.
- **The hand-maintained layouts are gone (0044:T004, ADR-0043 Decision 3).** `shaders/layouts/*.slang`
  defines every shared record, push-constant block and cap; the build generates the C++ structs
  (`aurore/gpu_layouts/`) from slangc's reflection, and the Vulkan backend's strides use them. The
  "hand-maintained layout" entries below are history. Still kept by hand: the byte-addressed
  vegetation and grass records (their sizes are checked against the shared constants), the vertex
  streams and the float tuning constants.
- **Descriptor bindings are reflected (0044:T006-T008, ADR-0043 Decisions 2 and 5).** No shader
  numbers a resource: slangc assigns sets and bindings, reflection carries them and C++ binds by
  name. Only the bindless table's layout is an explicit C++ declaration. The binding numbers below
  are history.
- 0022:T003a added the 64 B `MaterialParams`, a fifth hand-maintained layout (the C++ struct,
  its Slang mirror, `kMaterialParamsStride` and a reflection-offset test). Per-draw material
  data travels as `material_index` in the existing push constant; the 128-byte shape is unchanged.
- 0024:T001/T003a added the 176 B `EnvironmentParams` (a sixth hand-maintained layout: the C++ struct, `environment_params.slang`, `kEnvironmentParamsStride`, a reflection-offset test), the device-global set-0 bindings 7-9 and the compute layout's second set (the environment build jobs). The push constants are unchanged.
- 0035:T001a added the 144 B `AtmosphereParams` (a seventh hand-maintained layout: `lighting::AtmosphereParams`, `atmosphere_params.slang`, `rhi::kAtmosphereParamsSize`, a reflection-offset test in `tests/test_shader_ports.cpp`) at the device-global set-0 binding 14 (ADR-0033 section 2). The push constants are unchanged.
- 0036:T002 bound the 64 B `FogParams` (an eighth hand-maintained layout: `lighting::FogParams`, its mirror in `shaders/fog_common.slang`, `rhi::kFogParamsSize`; the scene renderer validates the binding slots from reflection and `samples/atmosphere_check` compares the GPU volume with the CPU reference end to end) at the device-global set-0 binding 16, and the integrated fog volume at binding 15 (ADR-0034 section 1). Bindings 5, 6 and 9 (cascades, shadow map, environment record) are now also visible to compute. The post pass's 96 B push constants reuse two pads (`fog_flags`, `far_plane`). 0036:T002a filled the fog injection's push constants to the guaranteed 128 B (both cameras as view rays, the size, jitter, flags and noise drift in the spare components): new per-frame fog data needs a buffer, not a push constant. 0036:T002b used its last two pads for the camera's near and far planes (the cluster lookup of the point lights); the injection's push constants have no spare word left.
- 0035:T001b turned `EnvironmentParams`'s first pad into `ev100_offset` (the scene's EV100 minus 15, read by the lit and background shaders as the exposure, ADR-0033 section 5); the record stays 176 B and its reflection tests check the new field.
- 0044:T007 removed the set-0 bindings 2 to 14 (lights, clusters, shadows, environment, atmosphere):
  shaders read them through the reflected `frame` block. 0044:T008 removed the rest (materials, fog,
  terrain, vegetation) and the pass-input set.
- **Revisit:** a new per-draw payload.

## KI-0005 — Shadow bias is not cascade-scale aware

- **Classification / status / severity:** visual-quality limitation; RESOLVED by 0038:T005b (2026-12-11, PR#254 delivered; was ACCEPTED, low).
- **Owner:** [0009 shadows](../.specify/specs/0009-shadows/spec.md),
  [shader source](../shaders/lit_common.slang).
- Directional cascades used flat bias/normal-offset constants, not values
  scaled to each cascade's world-space texel size. Adequate at the
  delivered scene scale until M35.
- **Observed (2026-12-11, 0038:T005b):** the fixed 1.0 m normal offset moved every receiver above
  casters shorter than about 1 m, so the procedural grass (and the ferns) could not shadow the
  ground even once drawn into the cascades (a shadows-on/off pixel difference showed the tree and
  player shadows and no grass shadow).
- **Fix (2026-12-11, 0038:T005b, the human's disposition "Per-cascade texel offset"):
  `ShadowCascadeData::texel_world_size` (the framing sphere's diameter over the resolution,
  in a former padding word, 80 B kept) and a normal offset of
  `kShadowNormalOffsetTexels` = 2 texels of the receiver's cascade in `lit_common.slang`; the
  depth bias was already per cascade (each cascade's NDC depth spans its own range). Observed live
  on the RX 7900 XTX with validation on: grass blade shadows on the ground, no acne on the default,
  terrain, sky, fog and vegetation scenes.
- **Revisit:** reopen if a scene shows acne or
  peter-panning at a cascade scale (then tune the texel multiple or add a per-cascade depth
  bias). The shadows of spots follow the same rule (`spot_shadow_offset`, 0025:T004): under a cone
  of about 150 degrees an inner corner shows faint teeth a few centimeters high, and a bias against
  them opens a gap at a character's heel. Shadows of point lights are deferred product scope.

## KI-0006 — Finite ECS generation counters

- **Classification / status / severity:** accepted handle-lifetime limitation; ACCEPTED; low.
- **Owner:** [ADR-0008](decisions/ADR-0008-ecs-storage.md),
  [0010 ECS](../.specify/specs/0010-ecs/spec.md),
  [entity source](../engine/ecs/include/aurore/ecs/entity.hpp).
- `uint32_t` generation values eventually wrap under extreme per-index
  recycling churn; stale-handle detection is not infinite-lifetime identity.
- **Revisit:** a measured long-lived workload approaches that boundary.
  Sparse-set query grouping/parallelism remains a measured-performance
  design option, not an existing bug or a promised optimization.

## KI-0007 — World transforms recompute every frame

- **Classification / status / severity:** accepted performance limitation; ACCEPTED; low.
- **Owner:** [ADR-0009](decisions/ADR-0009-scene-serialization-hierarchy.md),
  [0011 scene](../.specify/specs/0011-scene-system/spec.md),
  [propagation source](../engine/world/src/world_transform.cpp).
- Root/child traversal fully recomputes reachable Transform-bearing
  entities' WorldTransforms; there is no dirty/change-detection scheme.
- **Revisit:** profiling identifies propagation as a real scene workload
  bottleneck. No new benchmark or inferred performance regression is claimed.

## KI-0008 — Scene persistence boundaries

- **Classification / status / severity:** accepted persistence limitations; ACCEPTED; medium.
- **Owner:** [ADR-0009](decisions/ADR-0009-scene-serialization-hierarchy.md),
  [save/load source](../engine/scene_io/src/scene.cpp).
- Since 0042:T001 the format is version `6` and versions `1` to `5` are migrated in memory by
  chained pure, tested functions (ADR-0009's amendments; ADR-0033 section 6, ADR-0034 section 7,
  ADR-0035 section 5, ADR-0037 section 7, ADR-0040 Decision 4). Save as v6 to persist the generated
  GUIDs before editing the legacy JSON externally. A later schema change
  appends one more step; an older binary refuses a newer file rather than reading it. Terrain data
  (`.r16`/`.splat`) and vegetation instances (`.veg`) live in content-addressed sidecar files beside
  the scene, committed sidecars first and the scene file last (ADR-0009's 2026-12-17 amendment), so
  a failed or interrupted save leaves the previous scene loadable. A crash during a save may leave an
  unreferenced sidecar or a `<name>.<random>.tmp` file beside the scene; nothing removes such
  leftovers automatically. A scene file copied outside the editor shares the original's sidecars
  until it is saved under its own name: a later save of the original that changes that data
  removes the shared files, and the copy then loads without them (one warning).
- Save enumerates entities with `Transform`, not every entity in the
  Registry. Non-Transform/component-less entities are omitted; references
  to an omitted parent become roots. Adding a component serializer alone
  does not broaden this enumeration.
- Current registered fields include Transform, MeshRenderer, Name, Light and MaterialRef; derived
  WorldTransform is not serialized and no runtime pointer, slot or index is. An older binary ignores an unknown `MaterialRef` key and drops it on re-save (ADR-0021 section 6); a stored null id is treated as unusable. The scene also holds one optional root-level `environment` entry (ADR-0023 section 6, 0024:T004): an older binary ignores the key and drops it on re-save, a malformed value is cleared with one warning, and an asset that does not resolve is kept as data and re-saved. Version 2 adds the root `exposure` (always written) and the optional `sky` entries (ADR-0033 section 6), malformed values cleared with one warning. Version 3 adds the optional root `fog` entry (ADR-0034 section 7, 0036:T001a), cleared with one warning when malformed; version 1 and 2 files migrate on load.
- **Revisit:** retained saves need an actual schema change, or an approved
  consumer requires non-Transform entities/hierarchy persistence. Preserve
  existing formats until that design is approved.

## KI-0009 — Editor working scope

- **Classification / status / severity:** accepted authoring limitations; ACCEPTED; low.
- **Owner:** [ADR-0010](decisions/ADR-0010-editor-architecture.md),
  [0012 editor shell](../.specify/specs/0012-editor-shell/spec.md),
  [0013 inspector/gizmos](../.specify/specs/0013-editor-inspector-gizmos/spec.md).
- The editor is one window, one loaded Scene, and save/load through the
  File menu's OS dialogs. Selection/inspection is single-entity and
  the inspector edits Transform, Light and the Material of a mesh entity; Transform, Name, reparent, create, delete, Light and material assignment/value edits go through the undo/redo history (ADR-0018, 0021:T004, 0022:T005).
- DemoColor is editor/session-local and not serialized. Reload reattaches
  default RGB0.6/0.6/0.7; the resulting pale meshes are not lost texture assets. An entity with a resolved `MaterialRef` ignores `DemoColor` (its instance colour is white); `DemoColor` still tints only entities without a material reference (ADR-0021 section 6).
- **Human requests (2026-10-14, unscheduled):** native Windows Open/Save file
  dialogs and menu-bar Save/Load rather than typed Scene-panel paths. Product
  placement/native UI integration still need a bounded approved design/task;
  these requests do not expand 0018:T002 or authorize serialization changes.
- **Revisit:** a concrete authoring workflow needs additional capabilities;
  approve/schedule those features via the roadmap/catalog. Viewport picking,
  multiselect, naming, asset browser, and edit/play are not open runtime bugs
  merely because the delivered slice does not implement them.
- **Approved scheduling (2026-10-13):** [ADR-0016](decisions/ADR-0016-scene-authoring-priority.md)
  and the milestone queue schedule viewport selection/default layout first,
  then authoring essentials and the scene/visual workflow before controller.
  [0018](../.specify/specs/0018-editor-viewport-selection/spec.md) owns the
  first approved requirements and research/architecture gate; no UI fix or
  new runtime acceptance is claimed by this documentation.

## KI-0010 — Mesh-reference resolution is session-scoped

- **Classification / status / severity:** accepted persistence limitation; ACCEPTED; low (mitigated for the editor by M18/0020, 2026-10-16; the residual is session-scoped procedural ids; assets are unloaded since 0046:T005).
- **Owner:** [ADR-0011](decisions/ADR-0011-asset-identity.md),
  [ADR-0045](decisions/ADR-0045-jobs-physics-scale-asset-residency.md) Decision 4.
- File-backed UUIDs persist only with their sidecars. Lost/deleted sidecars
  mint new identity; restore the original when scenes must retain references.
- On scene load the [editor](../editor/asset_resolution.cpp) requests meshes and
  materials by id. The [database](../engine/assets/include/aurore/assets/asset_database.hpp)
  resolves file-backed ids through the project catalog. A failed mesh lookup
  keeps the entity and reference, reports the cause once and counts the missing
  mesh in the status line. The renderer skips meshes until they are resident.
- Material and texture references resolve after restart through the persisted
  material id and its texture references (0022:T002-T006). The built-in cube
  has a stable id. A procedural mesh with a freshly generated id remains
  session-only and can fail to draw after relaunch.
- Previews request residency handles directly (0046:T005-T006). They leave
  32 texture and 8 material slots for the scene (ADR-0022). The scene can
  still exhaust the tables by itself.
- **Approved scheduling (2026-10-13):** M18/project assets and M20/material
  assets in the [approved queue](../MILESTONES.md#approved-scene-authoring-queue-2026-10-13)
  must resolve authored mesh/material/texture references after restart.
  Catalog/import design is **approved** ([ADR-0019](decisions/ADR-0019-project-assets-static-import.md),
  2026-10-15: derived project catalog, built-in cube id, eager resolution that
  keeps unresolved references) and **delivered**: the engine side (`Project`,
  `AssetCatalog`, mesh resolution, the cube's fixed id) by 0020:T001
  (PR#104), the editor resolution (`--project`, `resolve_mesh_references`) by
  0020:T003 (PR#108), and the real-editor save/restart/reload acceptance (a
  saved scene resolved 9 mesh references with 0 unresolved in a moved project,
  and a lost sidecar, a deleted source and a legacy random cube id each gave
  one diagnostic per id with the references kept) by 0020:T004 (PR#110). The
  editor no longer depends on session-scoped ids; this entry stays ACCEPTED for
  what remains below.
- **Lifetime (0046:T005-T006):** the
  [ResidencyManager](../engine/residency/include/aurore/residency/residency_manager.hpp)
  owns every loaded texture, mesh buffer and material slot. Reference-counted
  handles keep an asset; one nobody references is evicted, least recently used
  first, when memory or texture slots reach the quality profile's budget, and
  loads again when asked for. [SceneAssets](../editor/scene_assets.hpp)
  keeps scene handles, built-ins and materials with unsaved edits. The
  1,024-texture limit is gone (the device table holds 16,384) and the material
  table holds 1,024; when assets in use fill it, the next material fails with a
  diagnostic. Built-in meshes stay owned by their creator.
  See [ADR-0003 ownership](decisions/ADR-0003-renderer-rhi-abstraction.md#resource-ownership-and-teardown).
- **Loading latency (0046:T008):** the editor waits for mesh and material decode
  during scene resolution. A large Debug load can exceed the automation client's
  response timeout even though the editor completes the request. Check the
  editor log for `Scene reloaded`, `Assets loaded` and unresolved counts before
  retrying. The upload budget limits bytes per update, not elapsed time.
  See the [load measurements](performance/residency-load-baseline.md).
- **Revisit:** cross-launch procedural content or general scene-asset
  resolution is required by an approved feature. Do not call a generated
  sidecar disposable or promise recovery that does not exist.

## KI-0011 — glTF import is a bounded geometry slice

- **Classification / status / severity:** accepted import limitation; ACCEPTED; low.
- **Owner:** [0014 assets](../.specify/specs/0014-asset-pipeline-foundation/spec.md),
  [importer source](../engine/assets/src/gltf_mesh_importer.cpp).
- Originally only the first mesh's first primitive was imported as static geometry.
  This was not full glTF scene/material/texture/skinning import.
  **Superseded (2026-10-16):** [ADR-0019](decisions/ADR-0019-project-assets-static-import.md)
  approved multi-primitive/node-hierarchy static import and it is delivered:
  the importer reads every primitive of the imported nodes' meshes and the node
  tree (0020:T002, PR#105), and `File > Import Mesh...` places the hierarchy as
  editable entities (0020:T003a, PR#109). Since 0054:T001 a model with one skin
  comes with its skeleton and clips ([ADR-0057](decisions/ADR-0057-skeletal-animation.md)).
  Materials and textures are ignored, and morph targets, several skins and
  animations without a skin are refused, each with a diagnostic.
- **Revisit:** real authored content needs more than that slice; schedule
  the requirement through the asset/animation roadmap, with format and
  ownership approval where needed. A limitation is not proof of malformed
  rendering for currently supported assets.

## KI-0012 — Historical pre-M15 captures waived

- **Classification / status / severity:** accepted historical validation gap;
  ACCEPTED; medium. No reproduced shader runtime bug is claimed.
- **Owner:** [0005 T012b/T017](../.specify/specs/0005-shader-system/tasks.md).
- T012 records real-GPU visual/validation and old-SPIR-V substitution checks,
  but the original RenderDoc baseline comparison was never performed.
- **Disposition (2026-10-09):** the human initially retained the requirement,
  then explicitly superseded that choice after reviewing the remaining work:
  “Pour M5 oui c'est bon j'accepte de renoncer”. Only the historical M5
  comparison is waived; the missing capture is not reported as passing proof.
- **Subsequent disposition (2026-10-12):** the human authorized completed
  status for manually checked pre-M15 milestones and accepted missing
  historical captures. [M8 T014/T015](../.specify/specs/0008-lighting/tasks.md)
  and [M9 T016/T017](../.specify/specs/0009-shadows/tasks.md) retain the
  compute-pass/buffer and shadow-pass/per-cascade capture waivers; screenshots
  are not relabeled as GPU pass/content inspection. M14's full live/cache
  workflow is separately human-confirmed in T011. No new capture is claimed.
- **Boundary:** pre-M15 closure is complete under the owning dated acceptance.
  Vulkan validation and future feature verification remain required; M15's
  approved T002 integration now exposes the separate sanitizer issue below.


## KI-0013 — Prebuilt Jolt static STL annotations conflict with ASan

- **Classification / status / severity:** dependency-build incompatibility;
  FIX_DELIVERED in source PR #67 and receipt PR #68 (2026-10-12); high.
- **Owner:** [0015:T002](../.specify/specs/0015-physics-foundation/tasks.md).
- **Observed:** Windows x64, LLVM 22.1.8/MSVC 19.51, pinned joltphysics 5.6.0;
  real clang-asan lifecycle smoke fails at link with annotate_string=1 in
  aurore_physics runtime versus 0 in Jolt.lib(BoxShape.cpp.obj). Ordinary
  tests that do not pull Jolt archive objects are not backend ASan proof.
- **Disposition (2026-10-12):** human selected "Approve vcpkg ASan variant";
  same pinned source, Jolt-only compiler/sanitizer settings, full annotations
  and checks. Real-Jolt ASan smoke and all 11 current-head source CI checks
  pass at e52e941/run38263287906; source merged at eea44eb in PR #67.
  Receipt PR #68 merged at 084cb113 after run38268441158's applicable checks;
  owning source/receipt delivery and cleanup are complete. This evidence-backed
  clerical correction replaces the stale pending-receipt wording, not runtime
  or historical validation evidence.
- **Exit:** real-Jolt ASan registration/shape/teardown smoke plus applicable
  full quality/CI checks pass using the approved build; retain raw receipts.
  [Microsoft's static-object annotation requirement](https://learn.microsoft.com/en-us/cpp/sanitizers/error-container-overflow) explains the mismatch.

## KI-0014 — Sensitive tool credential captured in task validation history

- **Classification / status / severity:** evidence-collection security incident;
  RESOLVED (2026-10-13); high incident; old bridge lifetime ended, approved
  clean source/receipt delivery and owned cleanup observed. Old history quarantined.
- **Owner:** [0015:T004](../.specify/specs/0015-physics-foundation/tasks.md).
- **Observed:** `developer-environment-bootstrap.log` inside the original
  `validation-evidence-t004-2026-10-13.zip` contained a full environment JSON,
  including `PI_TOOL_BRIDGE_TOKEN`. Archive first committed at `112ecf9`,
  pushed in reviewed source head `0796491` on private PR #75, not merged main.
  No token value is copied here. Original scope/lifetime was unverified;
  actual old-host shutdown/replacement is now observed below.
- **Mitigation observed:** PR #75 returned to draft, autoMergeRequest=null;
  Ready run38378320406 cancelled. Current archive rebuilt with only allowlisted
  non-secret toolchain setup metadata; CRC passes and the value is absent from
  every current ZIP member. Backend/test source and local acceptance unchanged.
  Current sanitation does not erase earlier Git commits or revoke a token.
- **Human disposition (2026-10-13):** explicit grouped-question answer
  **"Clean replacement branch"** approves closing owned PR #75, quarantining/
  preserving its old branch and publishing sanitized final content from main
  on a new owned branch with fresh full CI. No force-push or erasure claim.
  Old private PR/refs may retain blobs even after closure. Do not re-ask this
  approved history choice; actual credential invalidation/expiry remains required.
  The user did not know the credential and plans `/new`; neither is proof
  of revocation, bridge restart or expiry. Available native helper tools expose
  no credential-revocation action; determine real lifecycle/host action before
  asking for an unfamiliar-tool attestation or resuming publication.
- **Lifecycle recovery (2026-10-13):** installed OMP18.10.3 executable's
  `eval/py/tool-bridge.ts` creates one random UUID per loopback HTTP server
  and caches that server globally; no expiry/token rotation exists in that
  module. Current listener127.0.0.1:61983 is owned by original omp.exe PID22368,
  created10:51:38+02:00 before exposure. Non-dispatching POST `/v1/tool` with
  body `{}` returns403 for an incorrect bearer and400 for the current bearer
  (authentication accepted, required fields missing). This is not an old-token
  rejection test: the historical credential dump was never extracted.
  Sanitized static-source/hash/probe/native proof is versioned in the owning
  bundle's `security-recovery-t004-2026-10-13.zip`. No shutdown is observed.
- **Prior concrete host action (now completed):** exit the owning OMP host with
  double Ctrl+C. From an external PowerShell confirm PID22368 and the TCP
  listener on61983 are absent; retain that output, restart `omp --continue`
  from the repository root, then invoke `/next`. Recovery must inspect that
  shutdown proof and the new bridge lifetime before publication. This local
  tool-bridge bearer is not an Aurore or GitHub credential. Do not kill the
  running assistant process mid-handoff or claim `/new` revokes the token.
- **Verified shutdown/replacement (2026-10-13):** human confirms actual OMP
  restart. Native observation12:54:03+02:00 finds PID22368 and listener61983
  absent; new bridge127.0.0.1:50424 belongs to omp.exe PID19360, created
  12:53:21+02:00. The retained installed bridge source creates a new random
  UUID bearer in each server closure: old process/server termination ends
  that bearer authority. Historical token never extracted/submitted. PR #75
  is CLOSED/autoMergeRequest=null; old local/remote branch preserved/quarantined.
  Sanitized final content transferred onto feature/0015-jolt-backend-clean
  from observed main d4ae321 without old archive ancestry or force-push.
  Native lifecycle/transfer/current-source/smoke/quality evidence retained in
  the owning clean-publication-recovery-t004-2026-10-13.zip. Preserved private
  Git blobs are not claimed erased. Fresh full CI/source delivery now observed.
- **Clean source delivery (2026-10-13):** PR #76 is MERGED at8f7194e,
  exact reviewed74a93ff, after fresh full run38389162824 passes all11 jobs
  including protected quality-gate on tested merge20c6993. Unsafe112ecf9 is
  not an ancestor of the replacement source. Owned source local/remote
  branches absent; old branch remains preserved/quarantined. Full/source
  and earlier draft-event race proof are retained in the owning bundle's
  ci-evidence-38389162824.zip and ci-evidence-38387217692.zip. Documentary
  receipt CI/merge/proof and owned cleanup remain this same T004.
- **Exit observed (2026-10-13):** ended old bearer authority plus approved
  clean history delivered in source PR #76 (8f7194e) and documentary receipt
  PR #77 (67d202e). Receipt run38391140145 passes scope/state/quality-gate;
  engine checks explicitly NOT APPLICABLE, not passing tests. Raw native
  proof in ci-evidence-38391140145.zip; both owned source/receipt branches
  absent and clean main fast-forwarded. No force-push/private-blob erasure
  claim. Late documentary completion bookkeeping remains pinned to T004
  until its own CI/merge/cleanup; no T005 work in this invocation.

## KI-0015 — Editor minimize creates a zero-extent swapchain with validation errors

- **Classification / status / severity:** reproduced pre-existing editor/device lifecycle bug; RESOLVED (2026-10-14; delivered through M16 close-out PR#93, merged 8696fff3, native receipt `evidence-0018-T007` verified 2026-10-15); medium. Not introduced by 0018.
- **Owner:** [0018 T006](../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks) bounded correction; Vulkan backend swapchain/frame context and editor frame loop.
- **Observed (2026-10-14, 0018:T004 branch, Windows x64, RX7900XTX driver2.0.395/API1.4.349, validation=true):** minimizing the editor window makes `main.cpp` call `Device::resize_swapchain(0, 0)`; the log shows `vkCreateSwapchainKHR(): imageExtent (width = 0, height = 0) is invalid` (VUID-VkSwapchainCreateInfoKHR-imageExtent-01689), `swapchain created (extent=0x0)`, then repeated `vkCmdBeginRendering` zero renderArea and `vkCmdSetViewport` zero width errors. Restore recreates a 1184x661 swapchain and picking works again; the process exits0 with a normal teardown.
- ADR-0017's picking path already treated a minimized/zero-size window as unavailable (no spurious deselect); the defect was the separate swapchain/frame orchestration. **Resolution:** `VulkanSwapchain::recreate` returns `bool` and skips while the surface's current extent is zero; `VulkanDevice` keeps its needs-recreation request and `render_frame` returns `false` before touching the in-flight fence while deferred; the fence reset moved after a successful acquire (this also removes a latent never-submitted-fence deadlock found in review); the editor frame loop skips resize/render while minimized. Re-verified live: three minimize/restore cycles, resizes and picks give zero validation lines, no hang, clean exit. Not covered: starting the editor already minimized (initial swapchain creation is unguarded). Exact evidence in the 0018 T006 ledger and `validation-evidence-m16-closeout-2026-10-14.zip`.

## KI-0016 — Hierarchy drag-drop can create parent cycles

- **Classification / status / severity:** source-derived latent editor/scene defect, not reproduced live; RESOLVED (2026-10-15 in 0019:T005, PR#101 — delivery is recorded by the next ordinary task); medium.
- **Owner:** [0019:T005](../.specify/specs/0019-editor-authoring-essentials/tasks.md#atomic-tasks) reparent history entry (approved design in [ADR-0018](decisions/ADR-0018-editor-authoring-essentials.md)); the cycle check belongs to that reparent operation, not a separate fix.
- **Observed by source reading (2026-10-15, baseline `8696fff3`):** `editor/hierarchy_panel.cpp` guards drag-drop only against dropping an entity onto itself (`dragged != entity`); `Scene::set_parent` asserts `child != parent` but has no ancestor check. Dropping an ancestor onto one of its descendants therefore creates a `Parent` cycle. `propagate_world_transforms` visits only entities without a `Parent` (roots) and their `Children`, and the Hierarchy lists only entities without a `Parent`, so the cycled subtree becomes unreachable (it vanishes from the Hierarchy and gets no `WorldTransform` update) rather than looping. A saved scene would persist the cycle. The earlier 0019 research note claiming an ancestor-cycle guard existed was wrong and is corrected there.
- Not claimed: a live reproduction of the original defect. **Resolution:** `EditHistory::reparent` (the only reparent path; Hierarchy drag-drop calls it) refuses a drop onto the entity itself or any of its descendants, onto an invalid entity, and records nothing when refused; `Scene::set_parent` is unchanged (no engine/scene API change). Verified behaviorally (`[editor][history]` reparent refusals, a parent-cycle walk guard in capture/destroy/frame) and live (dragging an entity onto its own child leaves the tree unchanged and records no undo entry). The defensive visited-set guards added for the cycle stay as protection against a hand-edited scene file that already contains one; loading such a file is not otherwise handled.

## KI-0017 — `ShadowCascadeData` shader layout stride is 96, the CPU writes 80

- **Classification / status / severity:** reproduced by reflection (never observed as a separate visible artifact); RESOLVED (2026-11-02 by 0021:T005, PR#119 merged at `33b3b638`); medium (cascades 1-3 of every shadowed view read wrong data).
- **Owner:** [0021:T005](../.specify/specs/0021-editor-lit-scene-rendering/tasks.md#atomic-tasks) (the editor's directional shadows), which fixed it before relying on the cascades.
- **Observed (2026-10-23, 0021:T004 branch):** slangc's reflection JSON for `shaders/textured_mesh.frag.slang` (`ENABLE_SHADOWS=1`) puts `ShadowCascadeData::_pad` (a `float3`) at offset 80, so the `shadowCascades` element stride is 96, while `aurore::shadows::ShadowCascadeData` is 80 bytes (`static_assert`) and the device buffer is written with that stride. Cascade 0 is read correctly; cascades 1-3 are read from offsets 96, 192 and 288 of the CPU data. The same defect in `LightData` was fixed by 0021:T004 (three scalar pads, regression test in `tests/test_shader_ports.cpp`).
- **Resolution (2026-11-02):** `float3 _pad` replaced by three scalar pads in `shaders/textured_mesh.frag.slang`; `tests/test_shader_ports.cpp` compiles the `ENABLE_SHADOWS=1` fragment shader and checks the reflected `view_projection`, `far_split_depth` and last-pad offsets against `offsetof(ShadowCascadeData, ...)` (mutation: restoring the `float3` fails it). `lighting_demo` ran with validation on and its `G` shadow toggle worked; no before/after pixel comparison exists (its point lights animate and no pre-fix capture was kept). The delivery line is in the 0021 ledger.
- **Class closed (0044:T004, 2026-12-18):** the C++ record is now generated from the shader's own declaration, with a check on every offset and size, so the two sides can no longer differ.

## KI-0018 — M19 renderer/editor residual hazards found by the convergence review

- **M43 follow-up:** [0044:T001](../.specify/specs/0044-backend-neutral-rhi/tasks.md) resolves the first two historical hazards (RHI-12). Buffer uploads check bounds before copying and flush mapped writes. SceneRenderer sizes its instance ring from the device frame count. 0044:T002 resolves the third (RHI-9): when recording or submission throws, `render_frame` submits the queued uploads with an empty frame, presents it and rethrows, so the next frame completes; a lost device throws `rhi::DeviceLostError`. The dropped frame's commands never run, so a caller that keeps image states across frames must restore them; the editor still exits on such an exception.
- **Classification / status / severity:** source-derived limitations and latent hazards, none reproduced live (the live matrix never hit them); the three RHI hazards are RESOLVED (M43, above), the editor light-feed and test-coverage items are ACCEPTED pending a later task that touches the same code; low.
- **Owner:** [0021:T007](../.specify/specs/0021-editor-lit-scene-rendering/tasks.md#atomic-tasks) (found by its independent convergence review, 2026-11-02); the code belongs to `engine/scene_renderer`, `engine/rhi/vulkan` and `editor/`.
- **Hazards (each verified in source on 2026-11-02):**
  - `VulkanResourceManager::upload_buffer_data` for `MemoryUsage::CpuToGpu` maps, copies and unmaps with no `vmaFlushAllocation` and no `offset + size` bound check against the buffer (`engine/rhi/vulkan/src/vulkan_resources.cpp`). The scene renderer's instance buffers are its first real user; it is harmless on host-coherent memory (the RX 7900 XTX used here) but `AUTO_PREFER_HOST` does not guarantee coherence on every device.
  - `SceneRenderer::kInstanceSlots = 2` is not tied by a `static_assert` to `VulkanFrameContext::kMaxFramesInFlight` (the device exposes no frame count): raising the frames in flight would silently race the instance buffers. The light/cascade staging slots are tied.
  - An exception thrown inside the `render_frame` callback (for example `bind_vertex_buffers` on a non-live handle, or instance-buffer growth failing) leaves the slot's in-flight fence reset; the editor does not catch it, so it terminates rather than hangs today.
  - A directional light's direction is the normalised -Z column of its world matrix, so a negative `scale.z` flips it although ADR-0020 says "scale ignored" (the marker uses the same rule; the marker test mirrors only X).
  - The light feed is collected before the panels, undo and scene load run in the frame, so an Inspector light edit shows one frame late and, on the frame a scene is loaded, the new scene's draws pair with the previous scene's lights and `sun_casts_shadows` (transient, cosmetic).
  - `last_skipped_draws` and `last_light_warning` are not reset when a scene is replaced, so loading a scene with identical ignored-light text logs no new warning ("once per change" as designed).
  - Untested boundaries: instance-buffer growth beyond the default 1024 draws (CPU and live), parsed JSON `null` and out-of-range intensity/range in the light loader (an in-memory NaN and a colour overflow are tested), and `EditHistory`'s byte budget is an estimate (`components.dump().size()`).
  - **0022 status (2026-11-05):** M20 did not resolve any of the hazards above: `upload_buffer_data` for `CpuToGpu` still has no flush or bounds check, `kInstanceSlots` is still not tied to `kMaxFramesInFlight`, and the growth beyond 1024 draws stays untested; 0022's `MaterialEdit` entries add no bytes beyond the entry itself to `EditHistory`'s estimated budget.
  - **M23 status (0025:T008, 2026-12-29):** the three hazards of the light feed remain. The rule of the negative `scale.z` now also turns a spot, with its marker, outline and framing (`light_direction` in `editor/light_feed.*`), so what is drawn and what is lit agree. The untested boundaries are unchanged.
- **Revisit:** the first task that changes the RHI upload path, the frames-in-flight count, the renderer's instance buffers or the light feed (M20/0022:T001 and T003 are the likely ones), or any report of flickering instance data on another GPU. Do not fix opportunistically inside an unrelated task.

## KI-0019 — Texture and material slot caps are unenforced, material writes are unsynchronized, staging copies are unflushed

- **Classification / status / severity:** source-derived latent hazards found by the 0022:T000 research, none reproduced live (no caller has approached a cap and the one in-flight material write never raced visibly); RESOLVED (0022:T001, PR#123: the caps, the staging flush and the sampler/anisotropy items; 0022:T003a, PR#126: the material-write synchronization); medium for the caps (an out-of-range write was undefined behavior), low for the rest.
- **Owner:** [0022:T001](../.specify/specs/0022-textured-pbr-material-assets/tasks.md#atomic-tasks) (slot caps, texture staging flush, sampler/anisotropy) and [0022:T003a](../.specify/specs/0022-textured-pbr-material-assets/tasks.md#atomic-tasks) (material write synchronization); approved in [ADR-0021](decisions/ADR-0021-textured-pbr-material-assets.md) sections 3 and 4.
- **Hazards (each verified in source on 2026-11-03):**
  - `BindlessSlotAllocator::allocate` returns `next_slot_++` with no bound; `write_material` has no `slot < kMaxMaterials` (256) check (slot 256 writes past the mapped buffer) and `write_texture`/`create_texture_from_file` no `slot < kMaxTextures` (1024) check (`engine/rhi/vulkan/src/vulkan_descriptors.*`, `vulkan_device.cpp`).
  - `VulkanBindlessDescriptors::write_material` (`update_material`) is an immediate `memcpy` into persistently mapped memory, unlike lights and cascades which are queued to the next frame; editing a live material while a previous frame may read it can tear one frame's record (a texture index is a single aligned word, so the tear is a one-frame visual mix, not an invalid index) `[INFERENCE]`.
  - `create_texture_image` copies into the staging buffer with no `vmaFlushAllocation` (harmless on host-coherent memory, the RX 7900 XTX used here; `AUTO_PREFER_HOST` does not guarantee coherence), the same class as KI-0018's `CpuToGpu` upload.
  - `samplerAnisotropy` is neither verified nor enabled (`features2.features` is value-initialised) and the shared sampler clamps `maxLod` to 0, so mipmaps and anisotropic filtering cannot exist until the sampler policy of ADR-0021 lands. **Resolved by 0022:T001:** the optional feature is enabled when supported and the sampler is trilinear with an unbounded LOD range and `min(16, maxSamplerAnisotropy)` (logged at startup).
  - **Resolution of the slot-cap and staging items (0022:T001, 2026-11-03):** `BindlessSlotAllocator` is bounded (`kMaxTextures`/`kMaxMaterials`, `kInvalidBindlessIndex` on exhaustion), `write_texture`/`write_material` throw on an out-of-range slot, `create_texture`/`create_texture_from_file` return an invalid `Texture` and `create_material` throws after a logged error (verified on the RX 7900 XTX: 1024 live textures then a refusal, the 257th material throws after exactly 256), and the staging copy is flushed with `vmaFlushAllocation`.
  - **Resolution of the material-write item (0022:T003a, 2026-11-03):** `Device::update_material` is queued in `PendingMaterialUpdates` and copied by the GPU at the next frame start between the existing before/after barriers (the lights/cascades path); `create_material` still writes its fresh slot directly and `destroy_material` drops a queued record. The queue logic is CPU-tested; the copy itself was exercised on the RX 7900 XTX with validation on (the five-map material rewritten every frame for 6+ seconds, no validation message). No torn-record repro existed, so the race fix is proven by construction and the queue tests, not by an observed before/after.
  - **Remaining failure-path gap, fixed by 0022:T007 (2026-11-05):** the convergence review found that `create_texture_image` leaked the image, view, staging buffer, command pool and fence when a later Vulkan call threw (the caller could not recover them); a scope guard now releases them (a device-level failure cannot be provoked by the CPU test doubles, so the fix is proven by construction, the clang-asan run of the 549-case suite and a real-editor smoke, not by a failing-before test). The cap exhaustion itself logs at critical (material) or error (texture) level by design (0022:T006 exercised both).
- **Revisit:** none; reopen only on a report of a wrong or flickering material record.

## KI-0020 — No editor workflow registers a new environment image

- **Classification / status / severity:** accepted limitation of M22's delivered scope found by the 0024:T006 live acceptance; RESOLVED by MAINT-0028 (PR#149, File > Import Environment..., validated 2026-12-01; the entry stays as the record); was OPEN, medium for authoring (low for the acceptance of M22, which has no requirement for it).
- **Owner:** [0024](../.specify/specs/0024-hdr-skylight/tasks.md) T002 (`AssetManager::import_project_environment`) and MAINT-0028 (the fix); [ADR-0023](decisions/ADR-0023-hdr-skylight.md) section 2.
- **Fact (2026-12-01, verified live and in source):** the editor lists, previews and assigns environments that already have a sidecar (`"kind": "environment"`, importer `environment_hdr`), and the project Refresh button only reads existing sidecars. `AssetManager::import_project_environment` (decode first, write the sidecar, add the catalog entry) exists and is unit-tested, but no editor menu, drop or button calls it (the File menu has Import Mesh, Load Scene, Save Scene, Save Scene As and Quit, of which only Import Mesh imports, and texture import is reachable only from the material panel). A new `.hdr` copied into `Assets/` is therefore invisible until a sidecar is written by hand; the live acceptance used hand-written sidecars for its extra images (a bad file still gets a diagnostic when it is chosen, and the Poly Haven sample ships with its sidecar).
- **Impact:** a user cannot bring their own HDR into a project from the editor; R1 to R9 and the ADR-0023 decisions do not require it (T002's scope names the importer and the browser kind, not an import command), so it is not an M22 acceptance failure, and it is not fixed in T006 (a new editor mechanism is outside the task's bounded corrections).
- **Scheduling (2026-12-01, human, asked in 0024:T007):** a standalone small maintenance item, [MAINT-0028](../.specify/specs/0028-environment-import/tasks.md), runs right after M22 and before M23 T000 (own PR); this issue is resolved when it is delivered.
- **Resolution / exit:** a small editor action (an "Import Environment..." command or a drop of a `.hdr` file onto the Assets window) that calls `import_project_environment`, with its own task, MAINT-0028 (scheduled by the human on 2026-12-01).
- **Revisit:** none; reopen only on a report that the import command mishandles a file.

## KI-0021 — The fog volume is not created for a view wider or taller than 2048 px

- **Classification / status / severity:** defect of 0036:T002 (the froxel volume's sizing) found by the 0036:T002b live smoke; RESOLVED by 0036:T002c (delivered 2026-12-07, PR#225; was OPEN, high for M33's acceptance (the editor's Renderer tab loses the volumetric fog, its shafts and the point lights in it on a large view), scheduled as 0036:T002c.)
- **Owner:** [0036](../.specify/specs/0036-volumetric-fog/tasks.md) T002c; [ADR-0034](decisions/ADR-0034-volumetric-fog-hdr-post.md) sections 1 and 6, [ADR-0033](decisions/ADR-0033-physical-sky-atmosphere.md) section 2 (the RHI's 3D images).
- **Fact (2026-12-07, observed live on the RX 7900 XTX and in source):** the scene renderer sizes the fog volumes at ceil(render size / 8) per axis (`lighting::kFogVolumeTileSize`), but `rhi::kMaxVolumeExtent` caps every edge of a 3D image at 256, so a render wider or taller than 2048 px fails `create_sampled_image` ("a 3D image extent exceeds kMaxVolumeExtent"). The renderer retries the creation every frame (103,452 error lines in 3.5 minutes of a maximized editor) and the post pass falls back to the analytic height fog along the whole ray: no volumetric shadows (shafts) and no point lights in the fog. Below 2048 px everything works (the T002, T002a and T002b smokes ran in a smaller window, which is why it was not seen).
- **Impact:** on a large monitor the maximized editor shows a flat sun-and-sky fog instead of the M33 volumetric fog, and the log grows by about 500 lines per second.
- **Decision (2026-12-07, human, AskUserQuestion in 0036:T002b):** "Raise the limit (Recommended)": keep the fixed 8 px tiles and size the volume to the view, as Unreal does, raising the RHI's 3D-image edge limit to 2048 (the Vulkan guaranteed minimum of `maxImageDimension3D`), an ADR-0033 section 2 amendment; and "New task T002c (Recommended)": its own task after T002b and before T003. The fix also stops the per-frame retry (log the failure once).
- **Resolution / exit:** 0036:T002c delivered, with a live check of the maximized editor. Done (0036:T002c, 2026-12-07): `kMaxVolumeExtent` 2048, the Vulkan backend also checks the device's `maxImageDimension3D` (the specification guarantees only 256, so the decision's "Vulkan guaranteed minimum" was a misstatement: 2048 is what desktop drivers report, 8192 on the RX 7900 XTX), a refused size is logged once and not retried until the render size changes; the maximized editor (2200 px Renderer view, 275 x 136 x 128 volumes) showed the volumetric fog with the lamps in it and a clean log.
- **Revisit:** if the memory of the view-sized volumes (about 33 MB per RGBA16F volume at 4K, three volumes) becomes a problem.

## KI-0022 — The editor camera does not draw beyond 100 m

- **Classification / status / severity:** limitation found by the 0037:T002 live smoke; RESOLVED by 0037:T003d (delivered 2026-12-09, PR#239; was OPEN, medium for M34's acceptance (ADR-0035's default 513 m terrain and the planned `terrain_scene.json` are wider than the editor sees)).
- **Owner:** [0037](../.specify/specs/0037-terrain/tasks.md) T003d; `editor/main.cpp` (the orbit camera) and `core::Camera` (`far_plane` default 100 m).
- **Disposition (2026-12-09, human, recorded by 0037:T003c):** "Reverse-Z + shadow dist. (Recommended)", [ADR-0036](decisions/ADR-0036-reverse-z-view-range.md): reverse-Z depth for the main views with a multi-kilometer far plane, the sun cascades over a separate shadow distance (working 200 m), the cluster and background-fog ranges kept off the far plane, and an orbit range up to about 1 km; implemented by 0037:T003d before T004.
- **Fact (2026-12-07, observed live on the RX 7900 XTX and in source):** the editor's camera keeps `core::Camera`'s defaults (near 0.1 m, far 100 m) and the orbit distance is capped at 50 m, so a 1 km terrain 110 m below the camera was clipped to a sliver; the T002 live check used a 256 m terrain (0.25 m spacing) to see every LOD level inside 100 m. The cascade splits and the fog froxels also follow the camera's near/far range.
- **Impact:** a terrain larger than about 100 m is cut off at the far plane in the Viewport and Renderer tabs (the sky shows through behind it) and cannot be viewed whole from the orbit camera.
- **Resolution / exit:** a human disposition of the editor's view distance (for example a larger far plane with the depth precision and cascade-split consequences, or a terrain-aware range) before 0037:T004's live acceptance.
- **Fix (2026-12-09, 0037:T003d, PR [#239](https://github.com/etherhum/aurore-engine-archive/pull/239)):** implemented as ADR-0036 "As built" records. Observed live on the RX 7900 XTX with validation on: `terrain_scene.json`, and the same terrain resized to 1024 m, seen whole from the orbit camera at about 1 km with no clipping or z-fighting. Delivery verified by 0037:T004 (`scripts/verify_delivery.ps1 -Pr 239`).
- **Revisit:** closed 2026-12-09 (delivery verified); reopen if a larger view range or depth precision is needed (ADR-0036 reconsideration criteria).

## KI-0023 — Project paths outside the Windows code page

- **Status:** RESOLVED (2026-12-17, [0043:T006](../.specify/specs/0043-architecture-layering/tasks.md)). Observed during [0041:T008](../.specify/specs/0041-agent-harness/tasks.md) on Windows, MSVC Debug bf2c642.
- **Reproduction:** open a temporary Sandbox manifest with an empty Assets directory under a folder named with 150 copies of U+754C. On the test system the editor stopped at project opening with "No mapping for the Unicode character exists in the target multi-byte code page." The same setup with 150 euro signs reached the editor.
- **Workaround:** use a project path representable in the active code page. Keep scene paths within the separate 511-byte UTF-8 field limit.
- **Exit:** verify opening projects with names outside the active code page and exercise scene loading and saving within the field limit.
- **Resolution:** product code converts paths to and from text only through `core::to_utf8`, `to_generic_utf8` and `path_from_utf8` ([utf8.hpp](../engine/core/include/aurore/core/utf8.hpp)); stb_image and stb_image_write take UTF-8 file names (`STBI_WINDOWS_UTF8`); MSVC and clang-cl build with `/utf-8`; [check_path_strings.ps1](../scripts/check_path_strings.ps1), run by the Format check, rejects new `path.string()` and `generic_string()` calls outside tests; text becomes a path through `path_from_utf8` (scene sidecar names, shader intermediates, CMake directory macros). Verified live: the reproduction above opens its project, and a Sandbox copy under `%TEMP%\aurore-界面テスト` loads `vegetation_scene`, saves it as `copie-é界.json` with its three sidecars named `copie-é界.terrain.<hash>.r16`/`.splat` and `copie-é界.vegetation.<hash>.veg` on disk, reloads with an identical capture and imports a mesh; `[scene][save]` covers the same round trip. The 511-byte UTF-8 scene path field limit stays: the 150-character reproduction folder exceeds it, so scene files there are refused with that message.

## KI-0024 — A last plant type without plants binds past the instance buffer

- **Status:** RESOLVED (2026-12-20), was low. Found by the [0046:T003](../.specify/specs/0046-jobs-and-scale/tasks.md) live check on the RX 7900 XTX, MSVC Debug 8615437. The renderer is outside that task's scope.
- **Reproduction:** render a vegetation whose last plant type has parts but no stored instance, for example `vegetation_scene.json` with its "Small Tree" instances removed. Validation reports VUID-vkCmdBindVertexBuffers-pOffsets-00626 while it draws the last sun cascade.
- **Cause:** `build_vegetation_buffer` gives such a draw an empty slot range, so its offset equals the buffer size. The indirect draw has no instances and draws nothing.
- **Workaround:** remove the unused plant type or give it one plant.
- **Exit:** skip draws whose type has no instance in `vegetation_feature.cpp`, with a regression test and a clean validation log for the reproduction.
- **Resolution:** `VegetationFeature` skips the draws of plant types without instances in the lit and shadow passes ([regression test](../tests/test_vegetation_drawing.cpp)). The 50,000-tree scene that logged 10 validation errors replays with none on the RX 7900 XTX, and the grass, grass_low and foliage golden cases are unchanged.

## KI-0025 — Jolt 5.6.0 simulates wrongly when built with MSVC 14.52

- **Status:** fix in this change (2026-12-22), was high. Found by the first full CI run on hosted machines ([run 50924026106](https://github.com/etherhum/aurore-engine/actions/runs/50924026106), commit 1ffb6f41).
- **Reproduction:** build vcpkg's joltphysics 5.6.0 with MSVC 19.52.37032 and run the physics tests against its Release library. 24 tests fail in `clang-release` and in `clang-ubsan`: a unit box rests at about 0.67 m instead of 0.50 m. The same tests pass with MSVC 19.51.36252.
- **Cause:** with `/fp:fast`, MSVC 14.52 replaces -0.0f with 0.0f in Jolt's quaternion product and sign flips ([Jolt #2222](https://github.com/jrouwe/JoltPhysics/pull/2222)). The engine's own code is not involved.
- **Exit:** the five presets pass with Jolt 5.7.0, which contains the upstream fix ([ADR-0004](decisions/ADR-0004-physics-backend.md), amendment of 2026-12-22).

## KI-0026 — Push constants with a float3 have another layout in Metal

- **Status:** RESOLVED on 2026-12-23 by [0048:T001](../.specify/specs/0048-metal-backend/tasks.md), before any Metal draw. Found by [0047:T007](../.specify/specs/0047-cross-platform/tasks.md) on 2026-12-22, Slang 2026.13.1.
- **Cause:** slangc writes push constants to Metal with the native `float3`, which takes 16 bytes. SPIR-V and the C++ records give it 12, so the fields after it moved. The records of storage buffers use packed vectors and agree.
- **Fix:** the seven records use `PackedFloat3` ([packed.slang](../shaders/layouts/packed.slang)) with explicit pads. No C++ offset moved.
- **Guard:** [test_gpu_layouts.cpp](../tests/test_gpu_layouts.cpp) compares every Metal reflection with the C++ records, offsets and sizes: slangc's on Windows, the built libraries' on a Mac.

## KI-0027 — Relative mouse motion is accelerated on a Mac

- **Status:** accepted on 2026-12-24 (0049:T011). It has an effect since the editor runs on a Mac (0049:T002). Found by [0047:T009](../.specify/specs/0047-cross-platform/tasks.md) on 2026-12-22, SDL 3.4.12.
- **Cause:** in relative mode SDL reads AppKit's event deltas, which include the pointer acceleration of the system settings. Windows gives raw device counts (Raw Input, [ADR-0027](decisions/ADR-0027-input-actions.md) section 1).
- **Effect:** the same `sensitivity` turns the camera by another angle on each system, and on a Mac the angle also depends on the speed of the hand.
- **On a Mac (0049:T006):** `look` turns the camera and releases the mouse correctly. The angle was not compared with Windows: that needs the same hand and mouse on both machines.
- **On Windows (0049:T011):** the human turned the camera with a real mouse and, asked about the speed against the Mac, found it normal. No angle was measured.
- **Exit:** none planned. If the difference bothers someone later, read the motion from Apple's GameController framework (`GCMouse`) in the Mac backend.

## KI-0028 — sccache loses the headers of a cached Windows compile

- **Status:** worked around on 2026-12-23 ([0047:T015c](../.specify/specs/0047-cross-platform/tasks.md)), was high. sccache 0.20.1 has the defect, and the source of 0.21.0 and 0.22.0 has the same line.
- **Reproduction:** build `clang-analysis` twice from nothing with sccache, then compare `ninja -t deps`. With 470 cache hits, 468 of the 734 recorded objects have no header left (run 51211579219).
- **Cause:** in direct mode a hit skips the preprocessor. For `/showIncludes`, sccache then replaces the stored include lines with those of the skipped run: none.
- **Effect:** clang-tidy analyzed most units again on unchanged code, which made pull requests slow. On a second push, a finding that came from a changed header could also stay unseen: its units were not selected, or an older result was reused. The daily and manual runs analyze every unit and were not affected; run 51201741277 passed on the whole tree. In a local build, Ninja would not rebuild after a header change.
- **Workaround:** the Windows analysis jobs set `SCCACHE_DIRECT=false`. The same reproduction then gives 734 identical lists, and the cached build still takes about a minute (run 51214323126). `verify_quality.ps1` always analyzes a unit without recorded headers, and `test_verify_quality.ps1` covers it. The macOS build uses dependency files and is not affected.
- **Exit:** an sccache release that keeps the include lines in direct mode, proven by the reproduction above.

## KI-0029 — Three vegetation scenes do not repeat every pixel on a Mac

- **Status:** open, low, accepted with a limit by the human on 2026-12-24, with wider ones on 2026-12-26. Found by [0049:T004](../.specify/specs/0049-mac-editor/tasks.md) on the M2 Pro, macOS 27.3.1.
- **Effect:** `grass` and `foliage` differ from run to run, usually in 1 to 10 of 2 million pixels by 1 to 3 levels. Four of 80 foliage frames had some 65 pixels off by up to 8 levels, on the leaves of the same tree. Nothing is visible. The seven other cases repeat every byte, and so did `grass_low` in 40 frames.
- **Cause in `grass`:** the culling passes append blades and plants in the order in which the GPU's threads finish, and overlapping surfaces are then drawn in that order. With fixed slots, six runs were identical.
- **Not explained in `foliage`:** fixed slots did not remove its variation. It also stays when every pass waits for all earlier ones, when the CPU waits for each frame, and with pooled transient memory. Metal's validation reports nothing.
- **Since the plant versions (0050:T004, 2026-12-26):** the variation is wider and `grass_low` has it too. In 12 runs each, frame 8 takes two images: `grass_low` differs in 0 or 122 pixels (by up to 19 levels), `foliage` in 0 or about 245 (up to 14), `grass` in at most 4 (up to 2). For `grass_low`, 115 of the 122 are ground pixels next to a blade of grass; no blade or plant is misplaced. The next 39 frames were identical in 4 runs of `grass_low`. It needs both the grass and the plants in the main view, and stays without the shadows of either. A split of the frame by the GPU, which depends on the amount of geometry, would explain it; this is not proven.
- **With the plants that both hosts share (0050:T005a, 2026-12-26):** the same two images, in 5 runs of `grass_low` (0 or 124 pixels, up to 19 levels) and `foliage` (0 or 268, up to 14). `grass` has them too, in 17 runs: at most 3 pixels, or about 143 by up to 12 levels. All stay under the limits, which did not change.
- **With other editors on the GPU (0053:T011, 2026-12-27):** when two or more cases run at the same time, `particles_calm` takes three images: 0, 35 or 49 pixels, by up to 15 levels, over its limit of 8. The code before T011 does the same, and the view also varies without particles. Alone it gave the reference in 7 of 7 runs. Compare the cases one at a time, as `golden compare` does.
- **In the day scene (0055:T005, 2026-12-30):** one of three runs of `day_night` differed in 1 pixel by 1 level; `day_dawn` did not. The human accepted for both the limit of the particle cases, 50 pixels by 8 levels.
- **Limit:** on the Mac only ([suite.json](../tests/golden/suite.json), `metal`), `grass` allows 200 pixels, each by 16 levels, and `grass_low` and `foliage` 500 pixels by 32 levels. Faults planted on 2026-12-26 went past the wider limit: grass drawn 1% less far changed over 12,000 pixels by up to 82 levels or more, and a plant limit moved by 5% reached 132 levels or more (in `grass_low` in 259 pixels only).
- **Exit:** a cause and a fix in `foliage`, or a reproducible order of the instances. Investigate again if a run exceeds the limit. Never raise it to make a run pass.

## KI-0030 — Closing the editor loses unsaved work without a question

- **Status:** resolved by [0051:T007](../.specify/specs/0051-editor-ui/tasks.md) (2026-12-25), low for what is left. Found by [0049:T006](../.specify/specs/0049-mac-editor/tasks.md) on 2026-12-24.
- **Was:** the close button, Cmd+Q, Quit and Escape closed the editor at once, and New and Load replaced the scene. An unsaved scene left no trace.
- **Now:** the title and the status line mark unsaved work with `*`. Close, Quit, New and Load ask: Save, Don't Save, Cancel. Escape never quits. Automation gets a refusal unless it passes `discard`.
- **Left:** signing out of Windows ends the editor without the question (`WM_QUERYENDSESSION` is not handled). A crash loses what was not saved.

## KI-0031 — Loading a scene without a sky over the cloud scene ends the editor

- **Status:** resolved on 2026-12-27. Found by [0053:T001](../.specify/specs/0053-particles/tasks.md) on the same day, present since M36 (reproduced on `c751cef7`).
- **Was:** with `cloud_scene.json` open and drawn, loading `starter_scene.json` stopped the editor with "render graph: a handle does not belong to this graph". Work that was not saved was lost.
- **Cause:** under clouds the sky's light goes evenly from one environment to the next ("Sky light fade"). A frame without a sky imports no environment, but a fade under way still added its pass, with empty handles.
- **Now:** only a frame that the sky lights has the pass; the fade goes on when the sky is back. `tests/test_scene_renderer_clouds.cpp` covers it.

## KI-0032 — A running character ends about a millimetre apart on the two hosts

- **Status:** accepted by the human on 2026-12-28 ("Accept the drift"), low. Found by [0054:T009](../.specify/specs/0054-skeletal-animation/tasks.md) on the RX 7900 XTX.
- **Effect:** on the uneven ground of `particle_scene.json` the character of `character_run` stands about 1 mm aside after 48 ticks, and the camera follows it. The edges of the leaves then differ: the worst FLIP tile is 0.221, over the limit of 0.075. Each host repeats its own image exactly. On flat ground (`character_walk`, `character_jump`) and at rest (`character_idle`) the images stay under the limit.
- **Cause:** floating point in Jolt, which is built without its cross-platform mode. Skinning and drawing agree: with the start moved by 1.3 mm on Windows, the tile is 0.063. Debug and Release on the same PC differ too.
- **Limit:** `hosts_differ` in [suite.json](../tests/golden/suite.json) names this issue for `character_run`. On a Mac its FLIP value is reported and does not decide; the exact Mac set still does.
- **Exit:** `CROSS_PLATFORM_DETERMINISTIC` in the [Jolt overlay](../vcpkg-overlays/joltphysics/portfile.cmake), if replays must match between hosts. Tried on Windows: Debug and Release then draw the four character cases byte for byte alike, equal to today's Debug references, and `aurore_bench_physics_forest` shows no measurable cost. Not tried on a Mac.

## KI-0033 — The GPU timed out once in the editor on a Mac

- **Status:** open, seen once, not explained. Found by [0025:T001](../.specify/specs/0025-spotlights/tasks.md) on 2026-12-28 on the M2 Pro, `macos-debug`, `fog_scene`.
- **Effect:** the editor logged `The GPU failed, the device is lost` (`MTL4CommandQueueErrorDomain` error 1, a timeout) and ended, some 1,200 frames after its start and two seconds after a capture of its window, during an undo. Unsaved work is lost.
- **Not reproduced:** the same steps passed in 5 runs with a spot and in one with a point light, and 4,400 frames passed without them. Metal's API validation reported nothing. The change under test adds no pass, shader or buffer layout.
- **Revisit:** when it is seen again. Keep the editor's log and note what else used the GPU.

## KI-0034 — A dark scene with fog opens grey for a second and a half

- **Status:** resolved on 2026-12-30 by [0055:T003](../.specify/specs/0055-time-of-day/tasks.md), closed on 2027-01-02 when T006 renewed the Windows images. Found by [0025:T006](../.specify/specs/0025-spotlights/tasks.md) on 2026-12-29 on the M2 Pro.
- **Effect:** the first fog frame after a scene opened was lit by the ambient light of a scene without a sky (`kAmbientColor` in `fog_inject.comp.slang`), since the light of the computed sky was not there yet. The fog's history then kept it: at 1500 lux and EV 12 the sky started grey and took some 90 frames to reach its dark blue.
- **Solution:** the fog starts a new history when the light of an environment appears or when another hour or scene replaces it, and the first frame of a sky has no light of the sky instead of the constant one.
- **Golden images:** twelve cases with fog hold less of the first frame and have new images on both hosts. The cases of `spotlight_scene` still capture frame 150.
- **On Windows:** `spotlight_scene` opens dark from its first frame (mean level 44.2, and 44.5 at frame 150), and so does `day_scene` at midnight.
