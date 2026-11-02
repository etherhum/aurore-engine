# Tasks: 0022 - Textured PBR material assets

Status: DRAFT (2026-11-02) — PREPARED, not started. Prepared by 0021:T007 from the approved M20 reservation; T000-T007 are pending. No implementation, prototype or design approval exists; T000 must research the design and obtain explicit human approval.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are eight ordered tasks T000-T007. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties. T001-T007 are a candidate decomposition that T000 may re-split (preserving IDs and criteria, with suffix IDs inserted in order) when its approved design does not fit a bounded task.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research material/texture asset architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0021:T007
  Requirements: spec.md R1-R10 and Architecture approval boundary; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) product scope; accepted ADR-0003/0009/0011/0017/0018/0019/0020 constraints; KI-0004/0005/0008/0009/0010/0011/0015; TD-0002.
  Scope: source/official-reference research (the glTF 2.0 material, texture, sampler and tangent rules; the Vulkan specification facts for sRGB/UNORM views, mip levels, blits, sampler LOD/anisotropy and bindless limits; stb_image; Unity/Unreal/Godot material and texture import behavior, each with URL and access date), a concrete option comparison and recommendation per decision area in the spec's Architecture approval boundary and the plan's decision packet (asset identity and form, colour-space role, RHI texture path, GPU material layout and binding, tangent basis, assignment and schema, importer, lifetime, authoring and history, content and validation), cost hypotheses as unmeasured with real later measurement scenarios, the answers to the inherited M19 consequences listed in research.md, a new ADR recording the approved design and exact human selections, plan/spec amendments and the concrete affected-file lists and behavioral test contract per later task. No source change, prototype or benchmark.
  Read: common read set; plan Fresh-session recovery, T000 decision packet and Conditional implementation boundaries; research.md; `engine/materials`, `engine/rhi` (`device.hpp`, `descriptor.hpp`, `types.hpp`) and its Vulkan backend (`vulkan_resources.*`, `vulkan_descriptors.*`, `vulkan_device.cpp`), `shaders/textured_mesh.*`, `engine/assets` (catalog, sidecar, importer, mesh asset), `engine/scene_renderer`, `engine/ecs` (`MeshRenderer`), `engine/scene/src/component_serialization.cpp`, `editor/{inspector_panel,scene_draws,edit_history,entity_ops,asset_import,main}.*`, ADR-0019/0020 as-built sections, `docs/known-issues.md`, the delivered 0021 T006 measurements.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; concrete affected files/interfaces/ownership and any ADR amendments are enumerated; every public RHI/API change, asset-format and scene-schema change, shared-ownership change and any new dependency is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly; the later tasks' scopes are updated to the approved design (and re-split if needed) without losing R1-R10.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result. No engine or GUI test pass is claimed.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned documentation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved RHI texture path.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R2, R7-R9; approved T000 RHI texture path, sampler policy and public-API disposition.
  Scope: only the approved texture creation, format/colour-space, mip-level and sampler changes with their Vulkan implementation, every `Device` implementer and fake, and the CPU-testable logic; the throwaway real-GPU smoke proves the path (a UNORM data texture, an sRGB colour texture, a mip chain sampled with `maxLod > 0`). No asset, shader, scene or editor change.
  Read: common read set; T000 receipt and the approved ADR; the RHI/Vulkan sources T000 lists.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum the CPU-testable logic and the translation/rejection of invalid descriptors are covered as behavior, the real backend exercises the path with validation on, no GPU resource leaks on failure or teardown, and every affected sample still runs as the approved regression policy requires.
  Validation: V-CODE with the behavioral tests plus applicable sanitizer checks (GPU-resource ownership), an affected-sample smoke on real validation-enabled hardware and broadened local checks recorded with their reason (an RHI change); no GUI claim without V-GUI.
  Approval gate: T000 approval and verified delivery required; any RHI/API/ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement material and texture assets and the catalog.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1, R7-R9; approved T000 asset identity, on-disk forms, catalog kind and sidecar policy.
  Scope: only the approved asset kinds, their on-disk forms and loading, the catalog/sidecar changes with compatibility for existing projects, validation and diagnostics for invalid files, the licensed content T000 chose with its records, and the CPU behavioral tests; no scene or editor change. A schema or format change T000 did not approve returns to human disposition.
  Read: common read set; T000 receipt and ADR; T001 contracts; `engine/assets/**` and its tests, `projects/Sandbox`, `assets/README.md`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum a material and a texture asset resolve by stable identifier after a catalog rescan and a project move, invalid and duplicate files give specific diagnostics without crashing, existing mesh sidecars and projects keep working unchanged, and no runtime slot, index or pointer is part of any file.
  Validation: V-CODE with behavioral tests (identity, catalog kinds, parsing and every invalid case, compatibility with old sidecars) plus applicable sanitizer checks.
  Approval gate: T000 approval and verified delivery required; stop for newly needed format/ownership/dependency change rather than infer permission.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement tangents, the GPU material layout and the renderer binding.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R2-R4, R7-R9; approved T000 tangent source, material ABI, binding model, defaults and caps.
  Scope: only the approved tangent source and mesh-layout change (with the importer and every consumer of the layout), the `MaterialParams` ABI and its Slang mirror, the shader and pipeline binding of the five maps with neutral fallbacks, permutations, the scene renderer's per-draw material resolution replacing the single global draw material, the caps' diagnostics, and reflection-offset tests for every new GPU struct; the editor keeps a fixed test material. No scene schema or UI.
  Read: common read set; T000 receipt; T001-T002 contracts; `engine/materials`, `engine/scene_renderer`, `shaders/textured_mesh.*`, `engine/assets` importer and mesh sources, the three samples that use the shaders.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum the layout/reflection and permutation tests pass, the tangent logic is covered as behavior including mirrored and tangent-less cases, every consumer of the changed mesh layout is migrated, and the three lit samples and the editor tabs render as before with validation on.
  Validation: V-CODE with behavioral tests, shader port/reflection checks and applicable sanitizer checks plus actual V-GUI scenarios 1 and 2 on the fixed test material with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; any RHI/ownership/mesh-format change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Implement scene persistence and the assignment model.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R5, R7-R9; approved T000 assignment representation, schema form, `DemoColor`/default-material rule and unresolved-reference behavior; ADR-0009 and any approved amendment.
  Scope: only the approved assignment component or field and its serialization (round-trip, absent entries, old files, unresolved references), the resolution to the runtime material when scenes load, the `DemoColor`/default-material rule, `scene_draws` integration and the CPU behavioral tests; no editor UI. A schema/version change that T000 did not approve returns to human disposition.
  Read: common read set; T000 receipt and ADR amendments; `engine/ecs`, `engine/scene/src/component_serialization.cpp`, `editor/scene_draws.*`, `editor/asset_resolution.*`, `tests/test_component_serialization.cpp`, `tests/test_scene_save_load.cpp`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum assignments round-trip with identical references, a scene file without them loads unchanged, an unresolved reference draws the documented fallback and is reported once, invalid values are rejected per the approved policy without a crash, and no runtime pointer, slot or index is written.
  Validation: V-CODE with behavioral tests plus applicable sanitizer checks.
  Approval gate: T000 approval and verified delivery required; stop for an unapproved schema change.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Implement editor material authoring.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R4-R9; approved T000 Inspector surface, history entry, unlit-Viewport behavior and importer behavior.
  Scope: only the approved Inspector assignment and editing surface (selection through the existing catalog/file surfaces, no asset browser), the history entry with drag coalescing, byte accounting, handle rewriting and replay, the duplicate/delete rule, the Viewport-tab behavior and the importer behavior T000 chose, with CPU behavioral tests for the non-ImGui parts. Migrate every affected call site.
  Read: common read set; T000 receipt; T001-T004 contracts; `editor/{inspector_panel,edit_history,entity_ops,selection_state,scene_draws,asset_import,main}.*`, ADR-0018.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum an assignment is one undoable step per gesture restoring the exact values, duplicate and delete follow the approved rule, a failed operation changes nothing, and selection/history/scene-epoch contracts hold.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 1, 3 and 4 with clean inspected logs.
  Approval gate: T000 approval and verified delivery required; stop for newly needed model/ownership/public-API/dependency change.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T006 — Prove complete real-editor material and persistence acceptance.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R1-R9, especially R9; the approved measurement and regression policy; T001-T005 delivered implementation.
  Scope: actual full live GUI/log matrix (both tabs, shared camera/selection, the five maps, colour space and mips, authoring, persistence, regression, the three samples), the approved measurements and required behavioral regressions, and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the T000 ADR; T001-T005 evidence and current affected paths; native developer/runtime/validation procedure.
  Acceptance: all six V-GUI scenarios and R1-R8 outcomes pass on the actual editor/hardware, including M16-M19 regression, with full logs clean except explicitly expected diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behavior or missing-scenario disposition require actual human approval. Failure blocks acceptance rather than narrowing tests.
  Evidence: pending; retain requirement-to-scenario/test mapping, commands/dates/revisions/environment/GPU-driver/display scale, observed results and complete logs, independent review and delivery record.
  PR: pending actual owned acceptance PR; declare real number/URL before final CI.
  Publication: pending; feature closure remains T007 even after this task's verified acceptance.

- [ ] T007 — Converge M20 and prepare the next approved M21 bundle.
  Depends on: T006
  Requirements: spec.md R10 and Feature exit criteria; all R1-R9 acceptance; constitution applicable DoD; ADR-0016 and the owning MILESTONES M21 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, meaningful human self-demo, and preparation of the real next bundle from the approved M21 / Phase 12b-browser reservation as a documentation-only handoff with its own first research/human architecture task. No M21 engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; complete delivered 0022 spec/plan, task evidence and research/accepted ADRs; actual affected code/tests and T006 live evidence; constitution DoD; approved M21 scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; task template and recovery/delivery protocol; the delivered 0021 T007 handoff (this bundle) as the pattern.
  Acceptance: no missing R1-R9 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M20 delivery and the selected next bundle; the next bundle is complete/readable/recoverable with a deterministic first research/approval task, not a nonexistent link or blanket approval; exact real-editor demo instructions without promising unbuilt features.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; run V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M21 reservation determines successor identity/scope; new M21 preview/cache/resource designs remain future explicit human approvals. No product stage is inferred and no M21 task executes here.
  Evidence: pending; record dated requirement-to-code/test/live/ADR/DoD mapping, review dispositions, demo instructions, successor read set/task handoff and final commands/results.
  PR: pending actual owned convergence/handoff PR; declare real number/URL before final CI.
  Publication: pending until MERGED; M20 is not COMPLETE until all required convergence/DoD and verified terminal delivery exist.
