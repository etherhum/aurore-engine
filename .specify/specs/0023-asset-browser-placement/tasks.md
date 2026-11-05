# Tasks: 0023 - Asset browser and placement

Status: DRAFT (2026-11-05) — PREPARED, not started. Prepared by 0022:T007 from the approved M21 reservation; T000-T006 are pending. No implementation, prototype or design approval exists; T000 must research the design and obtain explicit human approval.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are seven ordered draft tasks T000-T006; T000 may re-split them preserving IDs and criteria. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research asset browser, preview and placement architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0022:T007
  Requirements: spec.md R1-R10 and Architecture approval boundary; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) product scope; accepted ADR-0003/0011/0017/0018/0019/0020/0021 constraints; KI-0003/0004/0010/0015/0016/0018; TD-0002/0005/0007.
  Scope: source/official-reference research (the Unity, Unreal and Godot asset browser, thumbnail/preview and drag/drop placement behavior; the Vulkan and ImGui facts for offscreen previews, descriptor pools and multiple views; each with URL and access date), a concrete option comparison and recommendation per decision area in the spec's Architecture approval boundary and the plan's decision packet (catalog browsing model, preview rendering, thumbnail cache, resident lifetime under previews, placement rule, drag/drop, import scope, panel and extraction, content/validation/measurement), cost hypotheses as unmeasured with real later measurement scenarios, a new ADR, and the answers to the consequences M20 handed over (research.md "What M20 hands over"). No implementation or prototype.
  Read: common read set; plan Fresh-session recovery and T000 decision packet; research.md; `engine/assets` (catalog, `AssetManager`), `engine/scene_renderer`, `engine/rhi` (`device.hpp`, `descriptor.hpp`, `types.hpp`) and its Vulkan backend as needed, `editor/{main,viewport_panel,viewport_pick,hierarchy_panel,asset_import,entity_ops,edit_history,material_authoring,inspector_panel,dock_layout}.*`, ADR-0020/0021 as-built sections, `docs/known-issues.md`, `docs/technical-debt.md`, `docs/performance/textured-material-baseline.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; concrete affected files/interfaces/ownership and any ADR amendments are enumerated; every public RHI/API change, asset-format and scene-schema change, shared-ownership change and any new dependency is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly; the later tasks' scopes are updated to the approved design (and re-split if needed) without losing R1-R10.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result. No engine or GUI test pass is claimed.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned documentation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved catalog browsing model and the browser panel.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R2, R7-R9; approved T000 browsing model and panel design.
  Scope: only the approved ImGui-free browsing model (listing, ordering, kind filter, text search, rescan if approved), the dockable panel and its default layout, selection of an asset, any approved `AssetCatalog` API addition and the CPU tests; no previews and no placement. Migrate every affected call site.
  Read: common read set; T000 receipt and the approved ADR; `engine/assets` catalog sources; `editor/{dock_layout,dock_settings,main,inspector_panel}.*`; `tests/test_asset_catalog.cpp`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum listing, ordering, filter and search are covered as behavior (empty project, one kind, hundreds of entries, unicode and case rules as approved), the panel docks with the existing layout, and a project change or rescan cannot leave a stale selection.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenario 1 with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; any API/ownership/format change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved preview rendering path.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R3, R4, R7-R9; approved T000 preview architecture and public-API/RHI disposition.
  Scope: only the approved preview renderer or per-view state, the preview scene, lighting and framing, the texture preview, placeholders and the descriptor/pool handling, with every `Device` implementer and fake an RHI change touches and the CPU-testable logic; the throwaway real-GPU smoke proves a material, a mesh and a texture preview with validation on.
  Read: common read set; T000 receipt and the approved ADR; `engine/scene_renderer`, `editor/viewport_panel.*`, the RHI/Vulkan sources T000 lists, `tests/test_scene_renderer.cpp`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum request/placeholder/failure logic is behavior-tested, the scene's own lights, cascades and rendering are provably unchanged by a preview, no GPU resource leaks on failure, resize, minimize or teardown, and every affected sample still runs as the approved regression policy requires.
  Validation: V-CODE with behavioral tests plus applicable sanitizer checks (GPU-resource ownership), an affected-sample smoke on real validation-enabled hardware and broadened local checks recorded with their reason; V-GUI scenarios 2 and 5 for the changed surface.
  Approval gate: T000 approval and verified delivery required; any RHI/API/ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement the approved preview lifetime and resident-asset budget.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R4, R7-R9; approved T000 lifetime, cache and eviction design (KI-0010, ADR-0021 section 8 revisit).
  Scope: only the approved unload/eviction or transient-preview design in `AssetManager` and the preview owner, the thumbnail cache and its invalidation, the budget and cap diagnostics, teardown/project-change behavior and the CPU tests with the counting fake; update KI-0010 accordingly.
  Read: common read set; T000 receipt and the approved ADR; `engine/assets/asset_manager.*`, `tests/{test_resident_assets,test_asset_manager_resolve}.cpp`, `tests/counting_device.hpp`, the preview owner from T002.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum eviction/budget/cap paths, failure cleanup, role keying and double-destroy safety are behavior-tested with a fake that detects an unknown or repeated destroy, and a preview-heavy session stays within the approved budget with a diagnostic, never a silent failure.
  Validation: V-CODE with behavioral tests plus sanitizer checks, actual V-GUI scenarios 2 and 5 (a preview-heavy session) with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; any ownership or public-API change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Implement the approved drag/drop placement.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R5-R9; approved T000 placement rule and drag/drop mechanism.
  Scope: only the approved asset payload, the drop targets, the placement rule and its helper, entity creation through the history (one undo step, selected), the unresolved/failed paths, material drop if approved, pick admission during a drag and the CPU tests; the hierarchy's reparent drag/drop keeps its behavior. Migrate every affected call site.
  Read: common read set; T000 receipt and the approved ADR; `editor/{hierarchy_panel,viewport_panel,viewport_pick,entity_ops,asset_import,edit_history,material_authoring,scene_draws,main}.*`, `tests/test_editor_{entity_ops,asset_import,edit_history,viewport_pick}.cpp`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum the placement rule (including degenerate rays and missing hits), the created components, the single undo step with selection, the failure paths that change nothing, and the unchanged reparent drag/drop are behavior-tested.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 3 and 4 with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; any new platform API, schema or ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Prove complete real-editor browser, preview and placement acceptance.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R1-R9, especially R9; the approved measurement and regression policy; T001-T004 delivered implementation.
  Scope: actual full live GUI/log matrix (browse and search, previews, placement in both tabs, persistence, regression, the three samples), the approved measurements and required behavioral regressions, and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the approved ADR; T001-T004 evidence and current affected paths; the M20 measurement record `docs/performance/textured-material-baseline.md`.
  Acceptance: all six V-GUI scenarios and R1-R8 outcomes pass on the actual editor/hardware, including M16-M20 regression, with full logs clean except explicitly expected diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behavior or missing-scenario disposition require actual human approval. Failure blocks acceptance rather than narrowing tests.
  Evidence: pending; retain requirement-to-scenario/test mapping, commands/dates/revisions/environment/GPU-driver/display scale, observed results and complete logs, independent review and delivery record.
  PR: pending actual owned acceptance PR; declare real number/URL before final CI.
  Publication: pending; feature closure remains T006 even after this task's verified acceptance.

- [ ] T006 — Converge M21 and prepare the next approved M22 bundle.
  Depends on: T005
  Requirements: spec.md R10 and Feature exit criteria; all R1-R9 acceptance; constitution applicable DoD; ADR-0016 and the owning MILESTONES M22 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, meaningful human self-demo, and preparation of the real next bundle from the approved M22 / Phase 12e-skylight reservation as a documentation-only handoff with its own first research/human architecture task. The handoff carries what M21 leaves for M22 (floating-point texture paths, cubemap and prefilter resources against the caps and the preview budget, the one-shadowed-view and device-global light-state limits M21 settled, the browser's handling of an environment asset kind). No M22 engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; complete delivered 0023 spec/plan, task evidence and research/accepted ADRs; actual affected code/tests and T005 live evidence; constitution DoD; approved M22 scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; task template and recovery/delivery protocol; the delivered 0022 T007 handoff as the pattern.
  Acceptance: no missing R1-R9 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M21 delivery and the selected next bundle; the next bundle is complete/readable/recoverable with a deterministic first research/approval task, not a nonexistent link or blanket approval; exact real-editor demo instructions without promising unbuilt features.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; run V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M22 reservation determines successor identity/scope; new M22 designs remain future explicit human approvals. No product stage is inferred and no M22 task executes here.
  Evidence: pending; record dated requirement-to-code/test/live/ADR/DoD mapping, review dispositions, demo instructions, successor read set/task handoff and final commands/results.
  PR: pending actual owned convergence/handoff PR; declare real number/URL before final CI.
  Publication: pending until MERGED; M21 is not COMPLETE until all required convergence/DoD and verified terminal delivery exist.
