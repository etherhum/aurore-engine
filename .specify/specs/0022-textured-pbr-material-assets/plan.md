# Plan: 0022 - Textured PBR material assets

Status: IN_PROGRESS (2026-11-03) — T000 (research, the human's architecture approval and [ADR-0021](../../../docs/decisions/ADR-0021-textured-pbr-material-assets.md)) is delivered (PR#122); T001 (the additive RHI texture path) is delivered (PR#123); T002 (material and texture assets, the catalog and the licensed content) is delivered (PR#124); T003 (the tangent basis and the mesh attribute layout) is delivered (PR#125); T003a (the GPU material layout and the renderer binding) is delivered (PR#126); T004 (scene persistence and the assignment model) is delivered (PR#127); T005 (editor material authoring) is delivered (PR#128); T006 (the live acceptance) is delivered (PR#129); T007 (the convergence and the M21 handoff) is validated awaiting delivery on PR#130; the design below is approved as recorded in ADR-0021 and the tasks receipt; each later task starts only after its predecessor's delivery is verified. M19/0021 terminal delivery was verified (PR#121).

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-11-02 source baseline, the inherited M19 consequences and the unselected alternatives. This bundle was prepared by 0021:T007's handoff duty from the approved M20 reservation; Main owns global-document integration.

It builds on delivered contracts: the scene renderer and tabs of [ADR-0020](../../../docs/decisions/ADR-0020-editor-lit-scene-rendering.md) (three vertex streams, per-draw material and bindless indices in the 128 B push constant, `R8G8B8A8_SRGB` colour targets with linear shader output, the session-only default material, `DemoColor`), the project catalog, sidecar identity and mesh/attribute layout of [ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) and [ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md), the additive scene-entry pattern of [ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md) (`Name`, `Light`), the history contracts of [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md) (`LightEdit` as the value-edit precedent), picking ([ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)), the RHI layering of [ADR-0003](../../../docs/decisions/ADR-0003-renderer-rhi-abstraction.md), and `engine/materials`, `engine/rhi` (bindless textures and material storage), `shaders/textured_mesh.*`, `engine/assets`, `engine/scene` and `editor/`.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected. M19's terminal delivery (the PR that carries 0021:T007 and this bundle) must be verified first.
3. Create the ordinary owned **0022:T000** branch; reconcile only observed M19 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one, and each later task follows only after its predecessor's verified delivery.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the unselected options per area; T000 re-verifies them against the then-current source):

- **Asset identity and form.** What a material asset and a texture asset are on disk, how the catalog distinguishes kinds, sidecar schema compatibility for existing projects, and where the asset code lives (`engine/assets` versus a new module and its dependency rules).
- **Texture colour-space role.** Where the role lives (sidecar, material slot, file), reuse of one image as colour and data, and the failure behavior.
- **RHI texture path.** Format and colour-space selection (`_SRGB` versus `_UNORM` views), mip levels and their generation, creation from file versus memory, sampler policy (shared with a raised `maxLod`, anisotropy, per-texture), the synchronous staging upload, every `Device` implementer a change touches (`VulkanDevice` and the three test fakes) and the ADR-0003 public-API gate.
- **GPU material layout and binding.** The `MaterialParams` ABI (32 B today, kept by hand in the C++ struct, the Slang mirror and `kMaterialParamsStride`), texture slots and fallbacks, the caps (256 materials, 1024 textures) and their failure behavior, the push-constant limit (KI-0004) and whether a per-draw field or permutation is needed, with a reflection-offset test for every new struct.
- **Tangent basis.** Source (importer, wider attribute record or third stream, shader derivation), the mesh-format consequences for ADR-0019, mirrored transforms and meshes without UVs or tangents.
- **Assignment and schema.** Entity-level versus per-primitive assignment, the scene representation (additive optional entry, scene version stays 1), the fate of `MeshRenderer::material`, `DemoColor` and the default material, unresolved-reference behavior and old-scene compatibility.
- **Importer.** Whether glTF materials, textures and images are imported (and how images are copied and licensed) or only assigned in the editor; the "ignored" warning's future.
- **Lifetime and ownership.** Who owns textures, material records and bindless slots, when they are destroyed, the no-unload cache (KI-0010), TD-0002 and failure/teardown behavior.
- **Authoring and history.** Inspector surface without an asset browser, what the unlit Viewport tab shows, the history entry type with drag coalescing, byte accounting and handle rewriting (ADR-0018 caps), duplicate/delete behavior.
- **Content, validation and measurement.** Licensed rock/wood/metal maps and their records, the CPU test contract, shader port/reflection checks, the live protocol, regression policy for the three lit samples and M19's tabs, and the measurement scenarios as unmeasured hypotheses with real later scenarios (the M19 timestamp method is the comparison baseline).
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0009/0011/0017/0018/0019/0020. Keep generic engine APIs free of editor concepts. Give every mutation and resource exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area, in plain product terms (the human asked for plain-language explanations and delegated some engineering choices to "what a real engine like Unity or Unreal does" in 0020 and 0021; record each answer exactly).

**Gate:** T001-T006 cannot start until T000's actual architecture approval, plan amendments, concrete affected-file/read-set lists and behavioral test contracts are recorded and T000 delivery is verified. No source implementation or prototype belongs to T000. **Satisfied (2026-11-03):** the approval, the amendments and the contracts are in ADR-0021 and the tasks; T000 delivery was verified (PR#122) before T001 started.

## Implementation boundaries (approved by T000; ADR-0021 is authoritative)

The decomposition below is the approved one: T000 re-split the draft's T003 into T003 and T003a (0021 was re-split into T001/T001a by its T000). A change returns to human disposition.

### T001 — RHI texture path (mips, colour-space role, creation)

The approved texture creation/format/mip/sampler path with its Vulkan implementation, every `Device` fake, CPU tests and a throwaway real-GPU smoke; no asset, shader or editor change. Candidate touch points: `engine/rhi/include/aurore/rhi/*`, `engine/rhi/vulkan/src/vulkan_resources.*`, `vulkan_device.cpp`, `vulkan_descriptors.*`, `tests/`.

### T002 — Material and texture assets and the catalog

The approved asset kinds, on-disk forms, sidecar/catalog changes, loading, validation of invalid files and the CPU tests; no scene or editor change. Candidate touch points: `engine/assets/**` (or the approved module), `projects/Sandbox`, `tests/`.

### T003 — Tangent basis and the mesh attribute layout

Import-time MikkTSpace (or a supplied glTF `TANGENT`) into the 36 B attribute record with the `mikktspace` vcpkg dependency, every producer/consumer of the layout and the vertex-shader tangent input; the fragment shader does not consume it, so nothing renders differently. Touch points: `vcpkg.json`, `engine/assets` importer/mesh, `engine/scene_renderer`, `shaders/textured_mesh.vert.slang`, `editor/{builtin_cube,light_marker}.*`, `samples/lighting_demo`, `tests/`.

### T003a — GPU material layout and the renderer binding

The 64 B `MaterialParams` and its Slang mirror and stride, the five runtime-branched map slots with neutral fallbacks (no new permutation), the unlit base-colour path, the frame-synchronized `update_material`, caps diagnostics and the new `materials` reflection test; the editor keeps the default material and the live proof is a throwaway assignment. Touch points: `engine/materials`, `engine/scene_renderer`, `shaders/textured_mesh.frag.slang`, `engine/rhi/vulkan/src/vulkan_descriptors.*`, `tests/`.

### T004 — Scene persistence and assignment model

The approved assignment representation, its serialization (round-trip, absent entries, old files, unresolved references), the `DemoColor` and default-material rule and the CPU tests; no editor UI beyond what tests need. Candidate touch points: `engine/ecs`, `engine/scene/src/component_serialization.cpp`, `editor/scene_draws.*`, `tests/`.

### T005 — Editor material authoring

The Inspector surface, assignment and basic editing with undo/redo and selection integration, the unlit Viewport behavior and the importer behavior T000 chose. Candidate touch points: `editor/inspector_panel.*`, `editor/edit_history.*`, `editor/entity_ops.*`, `editor/asset_import.*`, `editor/main.cpp`, `tests/`.

### T006 — Live acceptance

The complete live matrix below with real logs, the approved measurements and the required behavioral regressions. Bounded corrections only; no new mechanism.

### T007 — Convergence and next reservation

Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M21 (0023 asset browser and placement) bundle with its own research/approval first task. The handoff must carry what M20 leaves for M21 (the asset kinds a browser lists, preview/thumbnail rendering through the scene renderer and its one-shadowed-view limit, the material and texture lifetime under many previews).

## Validation protocols

These are required future execution commands/scenarios, **not results observed by this preparation**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/tool/evidence stays pending.

### V-DOC — Documentation and readiness

From the repository root, after integration/reconciliation:

```powershell
pwsh -NoProfile -File scripts/test_project_state.ps1
pwsh -NoProfile -File scripts/test_ci_change_scope.ps1
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
```

Expect native zero exits, passing fixtures and consistent selected-task/dependency/approval/checkpoint state. Review local Markdown targets and cross-document IDs/stage order against their owners. Obtain actual current-head documentary CI scope/state/quality-gate; engine/analysis/format jobs are NOT APPLICABLE/skipped only for a truly documentation-only delta.

### V-CODE — Behavioral and applicable quality checks

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (GPU-resource ownership, texture lifetime, shader permutations and an RHI change are such risks; an RHI change also affects the Vulkan backend and every sample, so broaden to the samples that use it), recording the reason. Full current-head protected CI still runs the six presets, Tidy, Format and mandatory state/scope/gate. Add behavioral tests for the CPU-testable parts; source scans, constant/default assertions or mocks do not prove behavior. GUI-only and shader-output behavior is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Textured shading (Renderer tab): a licensed asset with all five maps shows base colour, normal-mapped relief that responds to the light direction, roughness and metallic variation and AO; each map toggled off falls back to its neutral value; a mirrored node still shades correctly; the Viewport tab keeps its approved unlit behavior; switching tabs keeps the same camera and selection.
2. Colour space and mips: a colour map and a data map made from the same image look different as designed (base colour decoded as sRGB, data linear); a minified surface shows no shimmering from missing mips; a data map used as colour or the reverse is a visible, understood difference, not a crash.
3. Authoring: assign, change and clear a material and its maps from the Inspector on an entity and on a primitive of an imported model (as approved); one Undo per gesture and Redo restore the assignment exactly; rename, select, duplicate and delete carry the assignment per the approved rule.
4. Persistence: save, quit, relaunch with the same `--project`, load: the same assignments and the same shading; an older scene without materials loads unchanged; an unresolved texture or material reference draws the documented fallback, is reported once and does not stop the rest; no GPU slot, index or pointer appears in the scene file.
5. Regression (in each tab): picking, gizmos, framing, orbit, import, duplicate, undo/redo, File/Edit/Create menus, lights and the sun's shadows on textured meshes, resize, three minimize/restore cycles with either tab selected and display-scale behavior as the M16-M19 matrices; the existing lit samples run as the approved regression policy requires; texture and material caps fail with a diagnostic.
6. Measurement: the approved GPU-time and memory scenarios, recorded with the exact environment (only what is actually measured).

Expected: all R1-R8 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, reviewed head, merge commit, CI run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
