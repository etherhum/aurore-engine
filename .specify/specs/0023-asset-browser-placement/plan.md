# Plan: 0023 - Asset browser and placement

Status: VALIDATION_PENDING (2026-11-09; M21 closes when PR#138 is verified MERGED; was IN_PROGRESS from 2026-11-06) — T000 (research, the human's architecture approval and [ADR-0022](../../../docs/decisions/ADR-0022-asset-browser-placement.md)) is delivered (PR#131); T001 (the catalog API, the browsing model and the Assets panel) is delivered (PR#132); T002 (the transient preview loading) is delivered (PR#133); T003 (the preview renderer, thumbnail cache and previews in the Assets window) is delivered (PR#134); T004 (the drag/drop placement and material drop) is delivered (PR#135); T005 (the live acceptance and the measurements) is delivered (PR#136); T005a (the preview slot reserve, approved 2026-11-09 after the convergence review) is delivered (PR#137); T006 (the convergence and the M22 handoff) is validated awaiting delivery on PR#138 and start in order after the predecessor's delivery is verified. T000 re-split the draft: T002 is now the transient preview loading and T003 the preview renderer, cache and UI (the draft's T002 and T003 swapped); R1-R10 are preserved. The design below is approved as recorded in ADR-0022 and the tasks receipt.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-11-05 source baseline, the consequences inherited from M20 and the unselected alternatives. This bundle was prepared by 0022:T007's handoff duty from the approved M21 reservation; Main owns global-document integration.

It builds on delivered contracts: the scene renderer and tabs of [ADR-0020](../../../docs/decisions/ADR-0020-editor-lit-scene-rendering.md) (one frame state, device-global lights/shadow map/clusters, one shadowed view per frame, `R8G8B8A8_SRGB` targets with an entity-id attachment), the asset kinds, resident caches and caps of [ADR-0021](../../../docs/decisions/ADR-0021-textured-pbr-material-assets.md) (no unload, 256 materials, 1024 textures), the project catalog, sidecar identity and import of [ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) and [ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md), the history and hierarchy contracts of [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md), and picking/selection of [ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md).

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected. M20's terminal delivery (the PR that carries 0022:T007 and this bundle) must be verified first.
3. Create the ordinary owned **0023:T000** branch; reconcile only observed M20 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the unselected options per area; T000 re-verifies them against the then-current source). Each item below is one decision area of the spec's Architecture approval boundary:

- **Catalog browsing model.** What the browser lists (`CatalogEntry` is id, relative path and kind), display names, search and kind filters, rescan or change detection (the catalog is built once at startup today), how a model's primitives appear, engine API versus editor-side index, sidecar compatibility.
- **Preview rendering.** A second `SceneRenderer` (its own pipelines and instance buffers) versus per-view state in one renderer; the device-global light, shadow-cascade and cluster state that a second view would overwrite; the entity-id attachment every lit pipeline requires; the preview scene, lighting rig and framing (`frame_entity`); unshadowed previews; any public RHI/API change (ADR-0003 gate) and every `Device` implementer and fake it touches; KI-0003's out-of-graph offscreen exception; KI-0004's 128 B push constant (previews must fit `material_index`).
- **Thumbnail cache.** In memory only or on disk (and where, if on disk, without touching sidecars), resolution, on-demand versus background rendering, invalidation when an asset changes, eviction, the ImGui descriptor pool (16 sets today) and `wait_idle` on image recreation.
- **Resident lifetime under previews.** Whether `AssetManager` gets unload or reference counting, transient material slots for previews, the preview budget against the 256/1024 caps (the editor already holds 2 materials and 1 texture), texture previews through ImGui without a bindless slot, destruction through the deferred deletion queue (TD-0002 resolved), the KI-0010 and ADR-0021 section 8 revisit.
- **Placement rule.** Position from a cursor ray against a ground plane, a hit entity (the id-target texel) or the orbit target; orientation, scale, parent (the selection today), snapping; a ray/unproject helper that does not exist; the Vulkan Y-flip in `core::perspective`; the default entity components a placed mesh needs (`DemoColor`, `MeshRenderer`, `MaterialRef`).
- **Drag/drop.** The ImGui payload type beside `AURORE_HIERARCHY_ENTITY`, the viewport drop target in both tabs, `admit_viewport_pick` while a payload is active, dropping a material on an entity, OS-level file drops (none today).
- **Import scope.** Whether the glTF material/image import ADR-0021 left unscheduled joins M21, and browser-driven import (default: no, each needs its own approval).
- **Panel and extraction.** The dock slot and default layout, the Inspector's narrowness and status-line persistence left by M20, extraction from `editor/main.cpp` (983 lines) and the ImGui-free logic split.
- **Content, validation, measurement.** A project with many assets (the Sandbox holds 2 meshes, 3 materials and 18 textures), the CPU test contract, the live protocol, the regression policy (three lit samples, both tabs, M20 materials), and the measurement scenarios as unmeasured hypotheses with real later scenarios (`docs/performance/textured-material-baseline.md` is the comparison baseline; TD-0007 lists the gaps).
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0017/0018/0019/0020/0021. Keep generic engine APIs free of editor concepts. Give every mutation and resource exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area, in plain product terms (the human asked for plain-language explanations in 0020-0022 and delegated some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate:** T001-T005 cannot start until T000's actual architecture approval, plan amendments, concrete affected-file/read-set lists and behavioral test contracts are recorded and T000 delivery is verified. No source implementation or prototype belongs to T000.

**T000 outcome (2026-11-06):** the gate is satisfied by the human's recorded approval (ADR-0022) and T000's verified delivery (PR#131). A needed RHI change, dependency, sidecar or scene-schema change, or a second ownership model found later returns to human disposition; nothing outside ADR-0022 is approved.

## Implementation boundaries (approved by ADR-0022; T000 re-split)

Behavioral test contract common to all tasks: CPU tests are ImGui-free and use `CountingDevice`/`NullDevice` (a temp project with generated sidecars for catalog cases); a fake that detects an unknown or repeated destroy is required for the lifetime cases; permanent tests cover behavior and boundaries (empty project, one kind, hundreds of entries, ASCII case folding and non-ASCII exactness, degenerate rays, cap and failure paths, single undo step with selection), never wiring or constants.

### T001 — Catalog API, browsing model and the browser panel
`AssetCatalog::revision()` and the cached path-sorted all-kinds view, `AssetManager` rescan (replaces the catalog, keeps resident caches, keeps the old catalog and reports when the directory is missing), the ImGui-free `editor/asset_browser.*` (stem display names, AND-token case-insensitive path search, kind filter, selected `AssetId` cleared when it vanishes, path ordering), the "Assets" panel (list only, Refresh button), the bottom strip in the fresh dock layout, the View-menu toggle and the CPU tests; no previews and no placement. Migrate every `entries_of_kind` caller that benefits. Touch points: `engine/assets/{asset_catalog,asset_manager}.*`, `editor/{asset_browser,asset_browser_panel,dock_layout,menu_bar,main}.*`, `tests/{test_asset_catalog,test_editor_asset_browser}.cpp`. Acceptance (behavior): listing, ordering, filter and search on an empty project, one kind and hundreds of entries; revision changes on `add` and on rescan; a rescan keeps resident assets and a vanished selection clears. V-GUI 1.

### T002 — Transient preview loading (re-split: was the draft's T003 lifetime)
An RAII `AssetManager` preview scope that decodes and uploads textures, a material slot or mesh buffers outside the resident caches, reuses a resident asset when present, shares the decode/creation code with the resident path, enforces the budget (one transient load per frame, caps counted while alive and during the 2-frame deferral) with one diagnostic per asset on a failure or cap hit, and releases through the deferred queue at scope end. Touch points: `engine/assets/{asset_manager}.*`, `tests/{test_resident_assets,test_preview_loads}.cpp`, `tests/counting_device.hpp` (an unknown or repeated destroy is detected). Acceptance (behavior): residency unchanged by a preview, resident assets reused, cap and failure paths leave caches and slots unchanged, no leak or double destroy on scope end or on a throwing load (TD-0005 pattern), KI-0010 updated. Validation: V-CODE with sanitizer; a throwaway real-GPU smoke of a transient material and texture scope with validation on.

### T003 — Preview renderer, thumbnail cache and UI (re-split: was the draft's T002)
A second `SceneRenderer` (`entity_id_output = false`, unshadowed) with the additive no-light-upload and no-culling options, the preview-rig instance flag in `shaders/textured_mesh.frag.slang` and `scene_logic.hpp`, the session-only built-in sphere and quad, the pure `fit_sphere` extracted from `frame_selection.cpp`, the preview owner (request queue, one render per frame, 256-entry LRU, 128 x 128 thumbnails, one shared depth image, a 256 x 256 pane, ImGui descriptor sets with the pool raised and a 2-frame deferred removal, placeholders), the thumbnail tiles and preview pane in the Assets panel and the CPU tests of the request/cache/invalidation/eviction logic. Touch points: `engine/scene_renderer/*`, `shaders/textured_mesh.frag.slang`, `editor/{asset_preview,asset_browser_panel,builtin_assets,frame_selection,main,viewport_panel}.*`, `tests/{test_scene_renderer,test_scene_renderer_frame,test_editor_frame_selection,test_editor_thumbnail_cache,test_editor_model_preview,test_editor_preview_geometry,test_editor_preview_state}.cpp` (the device-free preview policy was extracted into `editor/preview_state.*` by 0023:T006). Acceptance (behavior): the scene's lights, cascades, clusters and the three lit samples are unchanged by a preview, the placeholder shows while pending or failed, eviction and invalidation (material edit, rescan, project change) work, no GPU resource or ImGui set leaks on failure, resize, minimize or teardown. Validation: V-CODE with sanitizer, an affected-sample smoke on real validation-enabled hardware, V-GUI 2 and 5.

### T004 — Drag/drop placement and material drop
The `AURORE_ASSET` payload (source tile with an ID, targets on both tab images before the gizmo, requests handled after the panels), the ImGui-free ray (`glm::unProject`, depth 0..1) and drop-rule helper, the cataloged-mesh placement helper split from `import_model` (`resolve`, `find`, `find_nodes`, `build_model_snapshot`, replaced root translation, scene-root parent, `insert_subtree`), the hover marker from `AcceptPeekOnly`, the material drop through the id-target texel and the existing `assign_material`, and the CPU tests. Touch points: `editor/{placement,asset_import,asset_browser_panel,viewport_panel,viewport_pick,main}.*`, `tests/test_editor_{placement,asset_import,viewport_pick}.cpp`. Acceptance (behavior): rays (centre, corners, Y flip, degenerate), the plane/orbit-distance rule, created components, one undo step with selection, failure paths that change nothing, the material drop admission, the unchanged hierarchy reparent drag/drop and the new entity's missing `WorldTransform` for one frame. V-GUI 3 and 4.

### T005 — Live acceptance
The complete live matrix below with real logs, a throwaway generated project with hundreds of assets, the approved measurements and the required behavioral regressions. Bounded corrections only; no new mechanism.

### T006 — Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M22 (0024 HDR skylight) bundle with its own research/approval first task. The handoff carries what M21 leaves for M22 (floating-point texture paths, cubemap and prefilter resources against the caps and the preview budget, the one-shadowed-view and device-global light-state limits, an environment asset kind in the browser, the preview environment for metals, TD-0008).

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

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (GPU-resource ownership, preview lifetime, an RHI change and the descriptor pool are such risks; the Windows ASan exception-cleanup pattern of TD-0005 applies to any new throwing code), recording the reason. Full current-head protected CI still runs the six presets, Tidy, Format and mandatory state/scope/gate. Add behavioral tests for the CPU-testable parts; source scans, constant/default assertions or mocks do not prove behavior. GUI-only behavior is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Browse and search: the Sandbox project (and a generated project with hundreds of assets) lists meshes, materials and textures; text search and kind filters narrow the list; selection works; an empty project and a project with one kind behave.
2. Previews: material, mesh and texture thumbnails and the preview pane render from the real renderer, show the placeholder while pending or failed, stay within the approved budget, and leave the scene's own rendering, lights and the sun's shadow unchanged in both tabs.
3. Placement: dragging a mesh into the Viewport and into the Renderer tab creates one selected entity where the approved rule says; one Undo removes it and Redo restores it; an unresolved asset places nothing and reports once; the hierarchy's reparent drag/drop still works and is not affected.
4. Persistence: save, quit, relaunch with the same `--project`, load: the same placements with the same references and shading.
5. Regression (in each tab): picking while no drag is active and the pick admission during a drag, gizmos, framing, orbit, import, duplicate, undo/redo, the menus, M20 material authoring, lights and shadows, resize, three minimize/restore cycles per tab and display-scale behavior as the M16-M20 matrices; the existing lit samples run; caps and a preview-heavy session fail or recover with a diagnostic and no leak.
6. Measurement: the approved scenarios (preview cost per asset, descriptor and resident-asset consumption, catalog size), recorded with the exact environment (only what is actually measured).

Expected: all R1-R8 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, reviewed head, merge commit, CI run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
