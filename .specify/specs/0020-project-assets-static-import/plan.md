# Plan: 0020 - Project assets and static import

Status: DRAFT (2026-10-15) — PREPARED, not started. Nothing here is approved design: it is the execution frame and the T000 decision packet. T001-T003 cannot start until T000's actual architecture approval is recorded and its delivery verified.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-10-15 source baseline and unselected alternatives. This bundle was prepared by 0019:T007's handoff duty from the approved M18 reservation; Main owns global-document integration.

It builds on delivered contracts: `AssetId` + `.meta.json` sidecar identity, `AssetManager` (in-memory `AssetId -> MeshAsset` cache, `register_procedural_mesh`, path-based `load_mesh`), `MeshAsset` with `MeshBounds` ([ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md) and its 2026-10-15 amendment), `MeshRenderer` (`AssetId` + `first_index`), the scene serialization contract ([ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md)), the single `SelectionState`/viewport picking contract ([ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)) and the editor-local `EditHistory`/`entity_ops` ([ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md)). It must not weaken them.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected. M17's terminal delivery (the PR that carries 0019:T006/T007 and this bundle) must be verified first.
3. Create the ordinary owned **0020:T000** branch; reconcile only observed M17 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only first-incomplete **0020:T000**: research, present options, record the human decision. If no decision is available, stay at T000 with its exact unanswered questions. If approved now, finish/deliver T000 and stop; T001 belongs to a later `/next`.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses:

- **Catalog.** Compare a project-root catalog file (JSON listing `AssetId`, relative source path, importer/version, optional hash) versus a directory scan of sidecars versus an embedded/registry-in-scene approach; where it lives, who writes it (editor only or also tools), relocation and rename behavior, interplay with the existing `.meta.json` sidecar (authority, duplication, lost-sidecar recovery), and ADR-0011's "sidecar is persistent reference data" rule. Consider a project-root concept (today the editor uses `AURORE_ASSETS_DIR`).
- **Built-ins and procedural ids.** How the editor cube/`sphere.glb` get stable identity across launches (well-known UUIDs, catalog entries, generated-at-first-run) and what happens to the session-only ids that [KI-0010](../../../docs/known-issues.md#ki-0010--mesh-reference-resolution-is-session-scoped) records; legacy scene files that already contain stale procedural ids.
- **Importer scope and layout.** glTF node traversal and transform baking versus preserving hierarchy as entities; combining several primitives in one `MeshAsset` (slices via `first_index`, a per-slice count) versus several assets; indices of all types; NORMAL/TEXCOORD_0 availability and generation rules; the vertex layout and the consequence for the editor viewport pipeline/shaders (position-only today), the other `MeshAsset` consumers (samples, `ViewportPanel`, picking ID pass) and the RHI; the diagnostics model and the exact unsupported-feature list including required extensions.
- **Import entry point and file selection.** Menu/Hierarchy/Scene-panel action; path field versus native file dialog (a dependency approval if needed); copy-into-project versus reference-in-place; what an import creates (a catalog entry only, or also an entity) and how it integrates with `EditHistory`.
- **Scene resolution.** Lazy by id through the catalog versus eager scan at load; the missing/unresolvable policy and diagnostic; interaction with scene epochs, failed-load preservation and picking.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0009/0010/0011/0017/0018. Keep generic engine APIs free of editor concepts. Give every mutation and resource exactly one owner.
- Define cost expectations as unmeasured hypotheses and prescribe real measurement scenarios (import time and memory for a representative multi-primitive asset; catalog load time at 1000 entries; scene-load resolution cost). Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area.

**Gate:** T001-T003 cannot start until T000's actual architecture approval, plan amendments, concrete affected-file/read-set lists and behavioral test contracts are recorded and T000 delivery is verified. If an approved approach does not fit a bounded task, revise decomposition under the repository task protocol; do not hide new systems in a later task. No source implementation or prototype belongs to T000.

## Conditional implementation boundaries

Candidate decomposition; each section becomes binding only through T000's approval and may be re-split by it.

### T001 — Catalog and resolution core

The approved catalog format/ownership, UUID-to-path resolution through `AssetManager`, built-in content identity and the missing-asset policy, with CPU behavioral tests (round-trip, relative paths, relocation, lost sidecar, stale id, builtin stability). Candidate touch points: `engine/assets/*` (catalog type, `AssetManager`), `engine/scene` load path only if the approved resolution design needs it, `tests/`.

### T002 — Static glTF importer

The approved importer scope: node transforms, needed primitives, all index types, NORMAL/TEXCOORD_0, the approved `MeshAsset` layout and every unsupported-input diagnostic, against committed fixture assets with independently known geometry. Candidate touch points: `engine/assets/src/gltf_mesh_importer.cpp`, `mesh_asset.hpp`, fixtures under `assets/`, `tests/`; any vertex-layout consumer migration is part of this task or its own approved split.

### T003 — Editor import and scene resolution

The approved import action and resolution wiring in the editor, undo/redo integration of an import/placement, error presentation and migration of the hardcoded `sphere.glb`/cube loading in `editor/main.cpp`. Candidate touch points: `editor/main.cpp`, `editor/scene_io_panel.*` or a new panel (approved), `editor/entity_ops.*`/`edit_history.*`, `tests/`.

### T004 — Live acceptance

Execute the complete V-GUI matrix on real hardware with full logs plus required behavioral tests and applicable quality checks; bounded corrections to approved behavior only.

### T005 — Convergence and next reservation

Compare Code vs Spec vs Plan vs Tasks/ADRs and full applicable DoD; record the human self-demo; reconcile global documentation from observed evidence; prepare the real **0021-editor-lit-scene-rendering** bundle (M19 / Phase 12c-lit) from its approved reservation as a documentation-only handoff with its own research/approval first task, without implementing it and without inventing approval.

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

From the repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe` on real Vulkan hardware with validation enabled. Record revision, build, GPU/driver, OS, display scale, rendered extent and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix (exact fixtures and entry point per T000):

1. Import a non-hardcoded static opaque asset (a committed fixture with known geometry and a self-contained GLB), place it, verify the rendered shape, names, framing and picking on it.
2. Import a `.gltf` with external buffers and an asset with node transforms/multiple primitives; verify transforms and primitives.
3. Import each unsupported input class (skinned, animated, missing buffer, unsupported required extension, malformed): a specific diagnostic, editor still running, scene/history/selection unchanged.
4. Save, exit, relaunch, Load: the same mesh renders with no manual preloading; built-in content resolves too.
5. Lost sidecar / moved file / stale id per the approved policy: clear diagnostic, no crash, no silent wrong mesh.
6. Undo/redo of an import/placement and regression of M16/M17 behavior (selection, picking, naming, duplicate, framing, history).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failure diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, reviewed head, merge commit, CI run id) is folded in by the next ordinary task's PR, never a bookkeeping PR or direct main commit. No evidence release is published.
