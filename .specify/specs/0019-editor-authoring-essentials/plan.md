# Plan: 0019 - Editor authoring essentials

Status: VALIDATION_PENDING (2026-10-15) — T000-T005 delivered; T006 and T007 validated awaiting delivery (PR#102). The human approved the designs recorded in [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md) (receipt in the tasks ledger); the conditional boundaries below were the approved handoff and are now implemented and validated by each task's own evidence.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-10-14 source baseline and unselected alternatives. This bundle was prepared by 0018:T007's handoff duty from the approved M17 reservation; Main owns global-document integration, the execution-index row and verified M16 reconciliation.

This bundle builds on delivered 0018 contracts: the single main-owned `SelectionState` (full Entity, scene epoch, intent ordering; see [ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)), `load_scene_preserving_selection`, the editor-local viewport image/frame/pick admission, and the Hierarchy create/delete/reparent paths. It must not weaken them. Existing accepted contracts ([ADR-0008](../../../docs/decisions/ADR-0008-ecs-storage.md), [ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md), [ADR-0010](../../../docs/decisions/ADR-0010-editor-architecture.md), [ADR-0011](../../../docs/decisions/ADR-0011-asset-identity.md)) remain unless T000's approved amendment changes them.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec, and the selected task record. Follow the existing `/next` protocol and ADR-0015, not an unchecked historical-task scan.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch per the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-evidence-release-lifecycle) (ADR-0015 2026-10-15 amendment). A missing/unmerged predecessor keeps that task selected.
3. Create the ordinary owned **0019:T000** branch; reconcile only observed M16 `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only first-incomplete **0019:T000**. Research, present options and record the human decision. If no decision is available, stay at T000 with its exact unanswered questions. If approved now, finish/deliver T000 and stop; T001 belongs to a later `/next`.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official/peer-editor references rather than guesses:

- **Names.** Inventory entity creation sites (Hierarchy create/child create, scene load, `attach_default_renderables`-style helpers), the Hierarchy label (`Entity %u` today), Inspector layout, `ComponentTypeEntry` registry, `Scene::save/load`, `kSceneFileVersion`, and ADR-0009 JSON shape. Compare a dedicated name component versus other storage; optional field with unchanged version versus version bump/migration; length/empty/duplicate/Unicode policy; Hierarchy display fallback. Decide who owns validation.
- **Duplicate.** Define source-entity copy by serializable component set (reusing the component registry versus a separate copier); subtree versus single-entity duplicate; where the copy attaches; transform handling; `MeshRenderer` asset reference/`first_index`/material-pointer (non-serialized) handling; `RigidBody`/collider handling; naming of copies; resulting selection; Children/Parent integrity. Parent-child duplication is a required explicit human decision.
- **Undo/redo.** Compare command-based (inverse operations) versus snapshot-based (entity or scene state) histories; where history lives (editor-local, owner object, relation to `SelectionState`/Scene ownership in `main.cpp`); entity-ID stability (a deleted-and-restored entity versus a recreated one and what happens to handles/generations held by selection or commands); gizmo drag and Inspector scrub coalescing; capacity/memory bound; behavior on scene replacement/failed load/new edit after undo; naming/duplicate/reparent inclusion; asset-reference lifetime (assets are UUID-based and cached; no stored raw pointers).
- **Framing.** Compare retained CPU bounds on `MeshAsset`/`AssetManager` (importer and procedural registrations compute min/max), a derived/side table, GPU-based approaches and fixed builtin bounds; world-transform application (including nonuniform/reflected parent transforms), camera distance/FOV/near-far fit math, behavior for no-bounds entities, and consistency with orbit/pan/zoom and the picking snapshot. Memory and ownership consequences of any retained data are reported as hypotheses, not measurements.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0008/0009/0010/0011/0017. Keep generic engine APIs free of editor concepts. Give every mutation and every history entry exactly one owner.
- Define cost expectations as unmeasured hypotheses and prescribe real measurement scenarios. Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area.

**Gate:** T001-T005 cannot start until T000's actual architecture approval, plan amendments, concrete affected-file/read-set lists and behavioral test contracts are recorded and T000 delivery is verified. If an approved approach does not fit a bounded task, revise decomposition under the repository task protocol; do not hide new systems in a later task. No source implementation or prototype belongs to T000.

## Approved design (T000 receipt, 2026-10-15)

[ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md) owns the exact clauses; this plan records the execution consequences. Candidate paths below are now the concrete handoff: T001 `ecs::Name`/`normalize_name` + registry entry + Inspector/Hierarchy + text-input gating; T002 `MeshBounds` on `MeshAsset` + `frame_selection` + camera/`F`; T003 `entity_ops` (`EntitySnapshot`, create/delete/duplicate) + `Ctrl+D`/Duplicate; T004 `EditHistory` (value/structural entries, handle rewrite, 256 entries/~16 MiB, coalescing primitive, clear-on-successful-load); T005 integration of every editor mutation incl. reparent cycle refusal ([KI-0016](../../../docs/known-issues.md#ki-0016--hierarchy-drag-drop-can-create-parent-cycles)), shortcuts and Undo/Redo buttons. ADR-0009/0010/0011 carry the dated amendments. The decomposition T001-T005 and IDs are unchanged; if an approved clause does not fit a bounded task, revise decomposition under the repository task protocol rather than hiding scope. Measurement scenarios (snapshot bytes/time, large-subtree duplicate and delete-undo time, importer bounds cost, frame latency) are recorded later with real environments and no invented thresholds.

## Conditional implementation boundaries

All sections below implement the designs approved by T000's receipt (ADR-0018). File names are concrete handoff candidates grounded in the baseline; a clause change returns to human disposition.

### T001 — Persistent names

After verified T000 delivery, implement the approved name storage, scene serialization/version handling, Inspector edit and Hierarchy display. Candidate touch points: `engine/ecs/include/aurore/ecs/components.hpp` or `engine/scene/include/aurore/scene/hierarchy_components.hpp`, `engine/scene/src/component_serialization.cpp`, `engine/scene/src/scene.cpp`, `editor/hierarchy_panel.cpp`, `editor/inspector_panel.cpp`, scene tests. Behavior-test save/load round-trip, legacy files, invalid input, and that creation sites initialize names per approved policy. No duplicate, history or framing.

### T002 — Frame selection

Implement the approved bounds source and camera framing action (menu/key/button per approval, within existing input ownership rules from 0018). Candidate touch points: `assets` mesh bounds (only if approved), `editor/viewport_panel.*` camera state, `editor/main.cpp` command wiring. CPU behavioral tests for framing math (distance fit, nonuniform/reflected transforms, degenerate/empty bounds, stale/deleted selection no-op). No history, duplicate or picking change.

### T003 — Duplicate entity

Implement the approved duplicate policy end-to-end with shared selection update, using T001 names for copies as approved. Candidate touch points: `editor/hierarchy_panel.*`, a scene/ecs copy helper only if approved, `editor/main.cpp`. Behavior-test subtree/parent attachment, asset references, Children/Parent integrity, independence of copies, selection result and lifetime. No history integration yet (that is T005).

### T004 — Undo/redo core

Implement the approved history model, ownership, bound and clear rules as an editor-local (or approved-location) component with CPU behavioral tests for ordering, branching, capacity, coalescing primitives, entity-lifetime/epoch invalidation and failed-load preservation. No editing surface wiring beyond what the approved design requires for testing.

### T005 — Undo/redo edit integration

Wire create, delete (with child reparenting), transform (gizmo and Inspector), and any approved name/duplicate/reparent operations through the history, with shared-selection updates and keyboard/menu commands per approval. Candidate touch points: `editor/gizmo.*`, `editor/inspector_panel.*`, `editor/hierarchy_panel.*`, `editor/selection_state.*`, `editor/main.cpp`. Behavior-test undo/redo of each edit, delete-restore hierarchy/reference semantics, drag coalescing, scene replacement/failed load.

### T006 — Live acceptance

Execute the complete V-GUI matrix on real hardware with full logs plus required behavioral tests and applicable quality checks; bounded corrections to approved behavior only.

### T007 — Convergence and next reservation

Compare Code vs Spec vs Plan vs Tasks/ADRs and full applicable DoD; record the human self-demo; reconcile global documentation from observed evidence; prepare the real **0020-project-assets-static-import** bundle (M18 / Phase 12b-import) from its approved reservation as a documentation-only handoff with its own research/approval first task, without implementing it and without inventing approval. This is a preparation pattern only until 0019 delivery is verified.

## Validation protocols

These are required future execution commands/scenarios, **not results observed by this preparation**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/tool/evidence stays pending.

### V-DOC — Documentation and readiness

From repository root, after integration/reconciliation, run:

```powershell
pwsh -NoProfile -File scripts/test_project_state.ps1
pwsh -NoProfile -File scripts/test_ci_change_scope.ps1
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
```

Expect native zero exits, passing fixtures and consistent selected-task/dependency/approval/checkpoint state. Review local Markdown targets and cross-document IDs/stage order against their owners; add no wording/wiring/default tests. Obtain actual current-head documentary CI scope/state/quality-gate; engine/analysis/format jobs are NOT APPLICABLE/skipped only for a truly documentation-only delta.

### V-CODE — Behavioral and applicable quality checks

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks, recording the reason. Full current-head protected CI still runs the six presets, Tidy, Format and mandatory state/scope/gate. Also apply V-DOC. An omitted local command is not an executed check. Add behavioral tests for name round-trip/legacy load, duplicate semantics, framing math and history ordering/lifetime where CPU coverage is appropriate; source scans, constant/default assertions or mocks do not prove behavior. GUI-only behavior is V-GUI.

### V-GUI — Real editor scenarios and logs

From repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe` on real Vulkan hardware with validation enabled. Record revision, build, GPU/driver, OS, display scale, rendered extent and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Use builtin procedural content and the already supported imported-mesh path (no new import UI). Matrix:

1. Name entities, save, relaunch/reload; names persist in Hierarchy and Inspector. Load a scene file saved before names existed (per approved version policy). Exercise empty/long/duplicate-name input per approval.
2. Duplicate a root entity, a parent with children, and an entity with a mesh reference per the approved policy; verify hierarchy, references, transform, selection and independence of copies; save/reload the result.
3. Frame selection on a procedural mesh, an imported mesh, a transformed/parented/nonuniform entity and an entity without bounds; verify camera result and unchanged picking/gizmo/camera controls.
4. Undo/redo create, delete (parent with children), gizmo drag, Inspector transform edits, and any approved name/duplicate edits; verify ordering, one entry per drag, redo clearing after a new edit, bound behavior and shared selection/Hierarchy/Inspector/gizmo agreement.
5. Lifetime: delete then undo with slot reuse in between, successful scene load (potentially equal handles) with history/selection per approved policy, failed load leaves scene/history/selection valid; viewport picking still correct after undo/redo.
6. Regression of M16 behavior: viewport click selection, background deselect, input exclusion, resize/layout unchanged.

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate failed-load diagnostics are retained and identified. Report only measurements actually performed. A build, launch alone or screenshot is not this matrix.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendment) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-evidence-release-lifecycle). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes and approvals/reviews concisely. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, reviewed head, merge commit, CI run id) is folded in by the next ordinary task's PR, never a bookkeeping PR or direct main commit. No evidence release is published.
