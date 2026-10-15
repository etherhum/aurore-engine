# Tasks: 0020 - Project assets and static import

Status: DRAFT (2026-10-15) — PREPARED, not started. Prepared by 0019:T007 from the approved M18 reservation; T000-T005 are pending. No implementation, prototype or design approval exists; T000 must research the design and obtain explicit human approval.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are six ordered tasks T000-T005. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research project-assets/static-import architecture and obtain explicit human approval.
  Depends on: 0019:T007
  Requirements: spec.md R1-R9 and Architecture approval boundary; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) product scope; accepted ADR-0003/0009/0010/0011/0017/0018 constraints.
  Scope: source/official-reference research (glTF 2.0 specification, tinygltf, peer-engine import/catalog behavior with URLs and access dates), a concrete option comparison/recommendation per decision area (catalog format/location/ownership and sidecar relation; built-in content identity and procedural ids; importer scope, vertex layout and its renderer/pipeline consequences, diagnostics model; editor import entry point, file selection and undo integration; scene resolution and missing-asset policy), behavioral/lifetime contract, exact approval receipt and faithful owning plan/task/ADR amendments (ADR-0011 at least). No source/test implementation, prototype, dependency integration, fake measurements or execution of T001 in this invocation.
  Read: common read set; plan Fresh-session recovery/T000 decision packet and Conditional implementation boundaries; research.md; `engine/assets` sources/tests, `engine/scene/src/component_serialization.cpp`, `editor/main.cpp`, `editor/scene_io_panel.*`, `editor/entity_ops.*`, `editor/edit_history.*`, `editor/viewport_panel.*`, `shaders/editor_viewport.*`, `samples/*` `MeshAsset` consumers, `assets/README.md`; ADR-0003/0009/0010/0011/0017/0018; KI-0010; 0014 spec/tasks for the original import contract; 0019 T000-T006 delivered evidence. Focused current-path read set, not a historical task scan.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; concrete affected files/interfaces/ownership and any ADR amendments are enumerated; any new dependency (for example a native file dialog) is called out as its own approval; the human's actual explicit approval of each material choice (and exact dates/accepted/rejected scope/source) is recorded; spec/plan/task read sets and behavioral test contracts for T001-T003 are reconciled without erasing IDs or criteria; the fixture set and its licenses are specified.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result. No engine or GUI test pass is claimed.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned documentation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the project asset catalog and resolution core.
  Depends on: T000
  Requirements: spec.md R1-R3, R7-R8; approved T000 catalog/built-in/resolution policy; ADR-0011 and any approved amendment.
  Scope: only the approved catalog format and ownership, UUID-to-path resolution through `AssetManager`, built-in content identity, the missing/stale/lost-sidecar policy and their diagnostics, with CPU behavioral tests. Migrate affected callers without shims. No importer change, editor UI or unrelated scene-schema change.
  Read: common read set; T000 receipt and the approved ADR amendment; `engine/assets/*`, `tests/test_asset_*`, `engine/scene` load path as the approved resolution design requires; `editor/main.cpp` asset loading.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum catalog save/load round-trip, relative-path resolution after the project moves, a saved `MeshRenderer` reference resolving without manual preloading, built-in ids stable across processes, and each approved failure policy (missing file, lost sidecar, stale id) demonstrated by behavior without crash or silent wrong mesh.
  Validation: V-CODE with the above behavioral tests (applicable sanitizer checks for asset lifetime risk, recorded with reason); no GUI claim without V-GUI.
  Approval gate: T000 approval and verified delivery required; stop for a catalog/schema/ownership change not approved.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the static glTF importer.
  Depends on: T001
  Requirements: spec.md R4-R5, R7-R8; approved T000 importer scope, vertex layout and diagnostics model; ADR-0003/0011 constraints.
  Scope: only the approved importer behavior (node transforms, needed primitives, all index types, NORMAL/TEXCOORD_0, the approved `MeshAsset` layout) and every approved unsupported-input diagnostic, with committed licensed fixtures of independently known geometry, and the migration of every `MeshAsset` consumer the layout touches (or the approved split). No materials/textures, animation or editor UI.
  Read: common read set; T000 receipt; `engine/assets/src/gltf_mesh_importer.cpp`, `mesh_asset.hpp`, `asset_manager.*`, `assets/README.md`, `shaders/editor_viewport.*`, `editor/main.cpp` pipeline/vertex setup, `editor/viewport_panel.*`, `samples/*` consumers.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum importer output equals independently computed positions/normals/UVs/indices/bounds for each fixture, node transforms and multiple primitives behave as approved, every unsupported class yields its specific diagnostic and no partial silent import, and failures leak no GPU buffer.
  Validation: V-CODE with the above behavioral tests plus applicable sanitizer checks (resource lifetime); an editor smoke of the changed vertex path if the layout changes; no GUI claim without V-GUI.
  Approval gate: T000 approval and verified delivery required; any renderer/pipeline/shader or public API change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement the editor import action and scene resolution wiring.
  Depends on: T002
  Requirements: spec.md R2, R6-R8; approved T000 entry point, file selection, undo integration and resolution policy.
  Scope: only the approved editor import action and its error presentation, scene-load resolution wiring through the catalog, undo/redo integration of an import/placement, and removal of the hardcoded asset loading in `editor/main.cpp` per the approved design, with CPU behavioral tests for the non-ImGui parts. Migrate every affected call site; remove obsolete paths. No new history model or unrelated editor redesign.
  Read: common read set; T000 receipt; T001/T002 contracts; `editor/main.cpp`, `editor/scene_io_panel.*`, `editor/entity_ops.*`, `editor/edit_history.*`, `editor/selection_state.*`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum an import creates an undoable entity referencing the catalog id, a failed import changes nothing and reports the cause, a saved scene reloads and resolves the same mesh with no manual preloading, and selection/history/scene-epoch contracts hold.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 1-3 with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; stop for newly needed model/ownership/public-API/dependency change rather than infer permission.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Prove complete real-editor import and persistence acceptance.
  Depends on: T003
  Requirements: spec.md R1-R8, especially R8; T000 approved behavior and measurement policy; T001-T003 delivered implementation.
  Scope: actual full live GUI/log matrix, required behavioral regressions and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; T000 approved contract/receipt; T001-T003 evidence and current affected paths; native developer/runtime/validation procedure.
  Acceptance: all six V-GUI scenarios and R1-R7 outcomes pass on the actual editor/hardware with the approved fixtures, including M16/M17 regression, with full logs clean except explicitly expected failed-import/failed-resolution diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behavior or missing-scenario disposition require actual human approval. Failure blocks acceptance rather than narrowing tests.
  Evidence: pending; retain requirement-to-scenario/test mapping, fixture provenance, commands/dates/revisions/environment/GPU-driver/display scale, observed results and complete logs, independent review and delivery record.
  PR: pending actual owned acceptance PR; declare real number/URL before final CI.
  Publication: pending; feature closure remains T005 even after this task's verified acceptance.

- [ ] T005 — Converge M18 and prepare the next approved M19 bundle.
  Depends on: T004
  Requirements: spec.md R10 and Feature exit criteria; all R1-R8 acceptance; constitution applicable DoD; ADR-0016 and the owning MILESTONES M19 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, meaningful human self-demo, and preparation of the real next bundle from the approved M19 / Phase 12c-lit reservation as a documentation-only handoff with its own first research/human architecture task. No M19 engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; complete delivered 0020 spec/plan, task evidence and research/accepted ADRs; actual affected code/tests and T004 live evidence; constitution DoD; approved M19 scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; task template and recovery/delivery protocol; the delivered 0019 T007 handoff (this bundle) as the pattern.
  Acceptance: no missing R1-R8 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M18 delivery and the selected next bundle; the next bundle is complete/readable/recoverable with a deterministic first research/approval task, not a nonexistent link or blanket approval; exact real-editor demo instructions without promising unbuilt features.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; run V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M19 reservation determines successor identity/scope; new M19 renderer/module/API designs remain future explicit human approvals. No product stage is inferred and no M19 task executes here.
  Evidence: pending; record dated requirement-to-code/test/live/ADR/DoD mapping, review dispositions, demo instructions, successor read set/task handoff and final commands/results.
  PR: pending actual owned convergence/handoff PR; declare real number/URL before final CI.
  Publication: pending until MERGED; M18 is not COMPLETE until all required convergence/DoD and verified terminal delivery exist.
