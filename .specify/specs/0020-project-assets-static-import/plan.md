# Plan: 0020 - Project assets and static import

Status: VALIDATION_PENDING (2026-10-16) — T000 approved the design recorded in [ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) (delivered, PR#103); T001 (PR#104), T002 (PR#105), T002a (PR#106), T002b (PR#107), T003 (PR#108), T003a (PR#109) and T004 (PR#110) are delivered; T005 (convergence and the prepared M19 bundle) is validated awaiting delivery on sole PR#111. The execution boundaries below were the approved handoff and are all executed; nothing remains to start after T005.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-10-15 source baseline and unselected alternatives. This bundle was prepared by 0019:T007's handoff duty from the approved M18 reservation; Main owns global-document integration.

It builds on delivered contracts: `AssetId` + `.meta.json` sidecar identity, `AssetManager` (in-memory `AssetId -> MeshAsset` cache, `register_procedural_mesh`, path-based `load_mesh`), `MeshAsset` with `MeshBounds` ([ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md) and its 2026-10-15 amendment), `MeshRenderer` (`AssetId` + `first_index`), the scene serialization contract ([ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md)), the single `SelectionState`/viewport picking contract ([ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)) and the editor-local `EditHistory`/`entity_ops` ([ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md)). It must not weaken them.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected. M17's terminal delivery (the PR that carries 0019:T006/T007 and this bundle) must be verified first.
3. Create the ordinary owned **0020:T000** branch; reconcile only observed M17 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only first-incomplete **0020:T000**: research, present options, record the human decision. If no decision is available, stay at T000 with its exact unanswered questions. If approved now, finish/deliver T000 and stop; T001 belongs to a later `/next`.

## Approved design (T000 receipt, 2026-10-15)

[ADR-0019](../../../docs/decisions/ADR-0019-project-assets-static-import.md) owns the exact clauses; this plan records execution consequences. Summary: a **project is a folder** (`aurore.project.json`, `Assets/{Models,Scenes}`) opened one per process (`--project`, default committed `projects/Sandbox`); the **catalog is derived in memory from `*.meta.json` sidecars** (no new persistent file); the editor cube has a **fixed built-in `AssetId`**; an imported glTF is **one model asset** (one `MeshAsset`, sub-mesh table selected by `MeshRenderer.first_index`, separate normal/UV buffer beside the unchanged position stream, retained CPU node list) whose placement creates an **entity hierarchy in one undo step**; **OS open/save dialogs** (`engine/platform`) and a **File/Edit menu bar**; **eager resolution that keeps, logs once and counts unresolved references** and never fails a load; **project-authored CC0 fixtures**. No RHI, ECS-component, scene-schema or dependency change. Any change to a clause returns to human disposition.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## Execution boundaries (approved decomposition)

- **T001 — project, catalog, resolution core.** `engine/assets` (`Project`, `AssetCatalog`, `AssetManager::{resolve, register_builtin_mesh}`), cube built-in id, `projects/Sandbox/` move of `sphere.glb` + sidecar (same id), README/license, CPU tests with a counting fake `Device`.
- **T002 — importer.** `gltf_mesh_importer`, `mesh_asset.hpp` (`SubMesh`, `attribute_buffer`, `MeshAttributeVertex`, `ModelNode`, `find_sub_mesh`, `ImportError`), `ViewportPanel`/`frame_selection` migration, fixtures under `tests/fixtures/gltf/`, tests.
- **T002a — platform dialogs.** `engine/platform` `file_dialog.hpp` + Win32 implementation, ADR-0001 as-built note.
- **T002b — menu bar.** `editor/menu_bar.*` for existing commands (Load/Save/Save As/Quit; Undo/Redo/Duplicate/Frame Selected).
- **T003 — project wiring and resolution.** `--project`, default Sandbox, `asset_resolution.*`, Scene panel status, hardcoded `sphere.glb` load removed.
- **T003a — import action and placement.** `File > Import Mesh…`, `asset_import.*`, hierarchy instantiation as one `InsertEdit`.
- **T004 — live acceptance.** Complete V-GUI matrix with real logs; the OS dialog steps may need human-attested interaction if agent input into the dialog is unreliable (recorded as a pending prerequisite, never waived).
- **T005 — convergence and next reservation.** Code vs Spec vs Plan vs Tasks/ADRs and full DoD, self-demo, and the documentation-only 0021 (M19 / Phase 12c-lit) bundle with its own research/approval first task. The handoff must carry two approved-here consequences for M19: binding the `attribute_buffer` as a second vertex stream needs an ADR-0003 RHI gate, and enabling back-face culling needs a front-face flip for negative-determinant world transforms (imported mirrored nodes are plain negative-scale entities).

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

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (asset lifetime and GPU-resource ownership are such risks), recording the reason. Full current-head protected CI still runs the six presets, Tidy, Format and mandatory state/scope/gate. Add behavioral tests for catalog round-trip/resolution, importer geometry and every rejection; source scans, constant/default assertions or mocks do not prove behavior. GUI-only behavior is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled. Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix (fixtures per ADR-0019 section 7; imports through `File > Import Mesh…` and the OS dialog; if agent input into the OS dialog is unreliable the dialog steps need human-attested interaction, recorded as pending, never waived):

1. Import a self-contained project-authored GLB from outside the project (copied to `Assets/Models/<stem>/`): the entity subtree appears named, selected and framed with `F`; the rendered shape matches the fixture; names, picking, duplicate and framing work on the imported entities.
2. Import a `.gltf` with an external buffer and a model with nested node transforms, an instanced mesh and a multi-primitive node: the hierarchy, transforms and primitives are correct and editable; the sidecar and copied files exist in the project.
3. Import each unsupported input class (skinned, animated, missing buffer, unsupported required extension, malformed, non-triangle): a specific diagnostic in the status text and log, the editor keeps running, no files are copied and scene/history/selection are unchanged; a file with a camera imports with a warning.
4. Save the scene, exit, relaunch with the same `--project`, Load Scene…: the same meshes render with no manual preloading; the built-in cube and `sphere.glb` resolve too; the same project folder moved to another path resolves identically.
5. Lost sidecar / deleted source / stale id (and a legacy scene with an old random cube id): a clear diagnostic once per id, an unresolved count in the Scene panel, no crash, no silent wrong mesh, and a re-save keeps the unresolved references.
6. One Undo removes an entire imported hierarchy and Redo restores it; File/Edit menu items (Load, Save, Save As, Quit, Undo, Redo, Duplicate, Frame Selected) behave like the existing shortcuts/buttons; regression of M16/M17 behavior (selection, picking, naming, duplicate, framing, history, resize/minimize).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, reviewed head, merge commit, CI run id) is folded in by the next ordinary task's PR, never a bookkeeping PR or direct main commit. No evidence release is published.
