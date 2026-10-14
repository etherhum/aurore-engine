# Tasks: 0019 - Editor authoring essentials

Status: DRAFT (2026-10-14) — PREPARED, not started. All eight tasks are pending. Product scope is approved by ADR-0016; technical design is NOT approved (T000 owns that human gate). Activation only after verified M16/0018 terminal delivery. No approval, validation or delivery is claimed.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are eight ordered tasks T000-T007. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native evidence duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the linked native toolchain publication procedure when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the prior declared native receipt/assets and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing receipt, approval or acceptance keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus current-head protected native delivery.

## Atomic tasks

- [ ] T000 — Research authoring-essentials architecture and obtain explicit human approval.
  Depends on: 0018:T007
  Requirements: spec.md R1-R9 and Architecture approval boundary; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) product scope; accepted ADR-0008/0009/0010/0011/0017 constraints.
  Scope: source/official-reference research, a concrete option comparison/recommendation per decision area (name storage and serialization/version policy; duplicate semantics including parent-child and asset references; undo/redo command/snapshot model, ownership, lifetime, memory bound and interaction with `SelectionState` and scene epochs; framing math and bounds source given GPU-only `MeshAsset`), behavioral/lifetime contract, exact approval receipt and faithful owning plan/task/ADR amendments. No source/test implementation, prototype, dependency integration, fake measurements or execution of T001 in this invocation.
  Read: common read set; plan Fresh-session recovery/T000 decision packet and Conditional implementation boundaries; research.md; editor main/hierarchy/inspector/gizmo/viewport/selection_state sources; ECS components/Registry/Entity, Scene (save/load/set_parent/clear_parent), component_serialization and `kSceneFileVersion`; MeshAsset/AssetManager/importer and procedural registrations; ADR-0008/0009/0010/0011/0017; M16 delivered evidence for the viewport/selection contracts. Focused current-path read set, not a historical task scan.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; concrete affected files/interfaces/ownership and any ADR amendments are enumerated; the human's actual explicit approval of each material choice (and exact dates/accepted/rejected scope/source) is recorded; spec/plan/task read sets and behavioral test contracts for T001-T005 are reconciled without erasing IDs or criteria. Parent-child duplication policy is explicitly decided or the task stays blocked.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result. No engine or GUI test pass is claimed.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record source baseline, research inputs, option packet, exact human receipt (date, selections, accepted/rejected scope), reconciled amendments, V-DOC outcomes and native delivery.
  PR: pending actual owned research/approval PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T000
  Publication: pending; declared destination is not published acceptance.

- [ ] T001 — Implement persistent entity names.
  Depends on: T000
  Requirements: spec.md R1-R2, R7-R8; approved T000 name storage/serialization/version policy; ADR-0009 serialization contract and any approved amendment.
  Scope: only the approved name storage, scene save/load/version handling, creation-site initialization, Inspector editing and Hierarchy display, with CPU behavioral tests. Migrate every existing creation site and Hierarchy label reader without shims. No duplicate, history, framing, asset-reference or unrelated serialization change.
  Read: common read set; T000 receipt and approved name design; ECS components, scene components/hierarchy_components, component_serialization, scene.cpp save/load, hierarchy_panel.cpp, inspector_panel.cpp, main.cpp creation/load paths; scene serialization tests and conventions.
  Acceptance: names round-trip through save/load; scene files predating names load per the approved version policy; empty/oversized/duplicate input behaves per approval without corrupting scene or Hierarchy; Hierarchy and Inspector read one source and never stale entities; entities without names show the approved fallback. Names never act as identity.
  Validation: V-CODE with behavioral round-trip/legacy/invalid-input tests plus actual V-GUI scenario 1 and a regression check of M16 behavior; clean inspected logs.
  Approval gate: T000 approval and verified delivery required; stop for any newly needed schema/public API/ownership change not approved.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T001
  Publication: pending; declared destination is not published acceptance.

- [ ] T002 — Implement frame selection.
  Depends on: T001
  Requirements: spec.md R4, R7-R8; approved T000 framing math and bounds source; ADR-0011/0017 constraints.
  Scope: the approved bounds source, framing computation, camera action and command surface for builtin and imported meshes. Migrate affected callers without shims. No duplicate, history, picking-mechanism change, import expansion or unrelated camera redesign.
  Read: common read set; T000 receipt and approved framing/bounds design; viewport_panel.hpp/.cpp camera state, main.cpp input/command order, world_transform, MeshRenderer/MeshAsset/AssetManager/importer and procedural registrations (only as the approved design requires); ADR-0017 frame/snapshot contract.
  Acceptance: framing fits imported and builtin entities including parent/nonuniform/reflected transforms; entities without bounds and invalid/deleted selection follow the approved defined behavior without crash; existing camera controls, gizmo and picking are unaffected; no stale or unsafe retained asset observer.
  Validation: V-CODE with behavioral framing-math/degenerate-case tests plus actual V-GUI scenario 3 and picking regression; record only measurements actually performed.
  Approval gate: T000 approval and verified delivery required; any retained-bounds memory/ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T002
  Publication: pending; declared destination is not published acceptance.

- [ ] T003 — Implement duplicate entity.
  Depends on: T002
  Requirements: spec.md R3, R7-R8; approved T000 duplicate and parent-child/asset-reference policy; ADR-0008/0009/0011 constraints.
  Scope: the approved duplicate operation, shared-selection result and naming of copies, with CPU behavioral tests. No history integration (T005), clipboard/prefab/cross-scene copy, collision authoring or new serialization beyond approval.
  Read: common read set; T000 receipt and approved duplicate policy; T001 name contract; hierarchy_panel.cpp create/delete/reparent paths, Scene set_parent/clear_parent and Children/Parent invariants, component registry, MeshRenderer/AssetId handling, selection_state, main.cpp.
  Acceptance: duplicating root, parent-with-children and mesh-referencing entities follows the approved policy exactly; Parent/Children stay consistent; copies are independent of originals; asset references and non-serialized fields behave as approved; resulting shared selection is correct; slot reuse and scene epoch cannot select a wrong entity; save/reload of duplicates works.
  Validation: V-CODE with behavioral tests for each approved case plus actual V-GUI scenario 2 with clean logs.
  Approval gate: T000 approval and verified delivery required; the parent-child policy must be the human-approved one, never inferred.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T003
  Publication: pending; declared destination is not published acceptance.

- [ ] T004 — Implement the undo/redo history core.
  Depends on: T003
  Requirements: spec.md R5, R7-R8; approved T000 history model, ownership, lifetime and memory bound; ADR-0008/0009/0010 constraints.
  Scope: the approved history component with ordering, redo branching, capacity/memory bound, coalescing primitive, and entity-lifetime/scene-epoch invalidation, with CPU behavioral tests. No wiring of editor surfaces beyond what testing the approved design requires; no persistent history on disk.
  Read: common read set; T000 receipt and approved history design; selection_state.hpp/.cpp, main.cpp scene ownership/swap, Scene/Registry lifetime contracts; existing test conventions and tests/CMakeLists.txt.
  Acceptance: undo/redo order, new edit after undo clearing redo, the approved bound/eviction, coalescing of one logical edit, invalidation on scene replacement and preservation on failed load, and no retained unsafe Registry/component/asset pointer are demonstrated by behavioral tests against the real implementation.
  Validation: V-CODE with the above behavioral tests and applicable sanitizer/memory checks (history lifetime risk) recorded with reason; no GUI claim without V-GUI.
  Approval gate: T000 approval and verified delivery required; changes to the approved model/ownership/bound return to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T004
  Publication: pending; declared destination is not published acceptance.

- [ ] T005 — Integrate undo/redo with create, delete, transform and approved edits.
  Depends on: T004
  Requirements: spec.md R5-R8; T000 approved integration/coalescing rules; T004 history core.
  Scope: record and apply create, delete (preserving child reparenting), gizmo and Inspector transform edits and any approved name/duplicate/reparent operations through the history; keyboard/menu surface per approval; shared-selection updates. Migrate every existing mutation call site; remove obsolete direct-mutation paths. No new history model, scene format or unrelated editor redesign.
  Read: common read set; T000 receipt; T004 contract; gizmo.hpp/.cpp, inspector_panel.hpp/.cpp, hierarchy_panel.hpp/.cpp delete/create/reparent code, selection_state, viewport_panel and viewport_pick integration points, main.cpp frame/command order.
  Acceptance: each covered edit undoes/redoes correctly with approved hierarchy/reference semantics; a gizmo drag or scrub is one logical entry; deleting then undoing with slot reuse in between cannot select or mutate a replacement entity; scene replacement/failed load follow the approved history policy; Hierarchy/Inspector/gizmo and viewport picking agree after every undo/redo.
  Validation: V-CODE with behavioral integration tests plus actual V-GUI scenarios 4-6 with clean inspected logs; applicable sanitizer checks for lifetime risk.
  Approval gate: T000 approval and verified delivery required; stop for newly needed model/ownership/public-API change rather than infer permission.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T005
  Publication: pending; declared destination is not published acceptance.

- [ ] T006 — Prove complete real-editor authoring acceptance.
  Depends on: T005
  Requirements: spec.md R1-R8, especially R8; T000 approved behavior and measurement policy; T001-T005 delivered implementation.
  Scope: actual full live GUI/log matrix, required behavioral regressions and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; T000 approved contract/receipt; T001-T005 evidence and current affected paths; native developer/runtime/validation procedure.
  Acceptance: all six V-GUI scenarios and R1-R7 outcomes pass on the actual editor/hardware with procedural and imported content, including M16 regression, with full logs clean except explicitly expected failed-load diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behavior or missing-scenario disposition require actual human approval. Failure blocks acceptance rather than narrowing tests.
  Evidence: pending; retain requirement-to-scenario/test mapping, fixture provenance, commands/dates/revisions/environment/GPU-driver/display scale, observed results and complete logs, independent review and publication proof.
  PR: pending actual owned acceptance PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T006
  Publication: pending; feature closure remains T007 even after this task's verified acceptance.

- [ ] T007 — Converge M17 and prepare the next approved M18 bundle.
  Depends on: T006
  Requirements: spec.md R10 and Feature exit criteria; all R1-R8 acceptance; constitution applicable DoD; ADR-0016 and the owning MILESTONES M18 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, meaningful human self-demo, and preparation of the real next bundle from the approved M18 / Phase 12b-import reservation as a documentation-only handoff with its own first research/human architecture task. No M18 engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; complete delivered 0019 spec/plan, task receipts and research/accepted ADRs; actual affected code/tests and T006 live/native evidence; constitution DoD; approved M18 scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; task template and recovery/publication protocol; the delivered 0018 T007 handoff as the pattern.
  Acceptance: no missing R1-R8 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M17 delivery and the selected next bundle; the next bundle is complete/readable/recoverable with a deterministic first research/approval task, not a nonexistent link or blanket approval; exact real-editor demo instructions without promising unbuilt features.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; run V-CODE/V-GUI only for new source changes or uncovered acceptance. Native T007 receipt/merge/cleanup/re-download proof must verify before successor readiness.
  Approval gate: the approved M18 reservation determines successor identity/scope; new M18 import ownership/catalog/schema designs remain future explicit human approvals. No product stage is inferred and no M18 task executes here.
  Evidence: pending; record dated requirement-to-code/test/live/ADR/DoD mapping, review dispositions, demo instructions, successor read set/task handoff, final commands/results and native terminal delivery.
  PR: pending actual owned convergence/handoff PR; declare real number/URL before final CI.
  Delivery evidence: https://github.com/etherhum/aurore-engine/releases/tag/evidence-0019-T007
  Publication: pending; M17 is not COMPLETE until all required convergence/DoD and verified terminal delivery exist.

## T000 architecture approval receipt

No approval has been given. This section stays empty until T000 records the actual human selections, exact date, accepted/rejected scope and source per decision area (names, duplicate, history, framing). Preparation on 2026-10-14 is not an approval.
