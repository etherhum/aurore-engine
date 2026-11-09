# Tasks: 0024 - HDR skylight

Status: DRAFT (2026-11-09) — PREPARED, not started. Prepared by 0023:T006 from the approved M22 reservation; T000-T007 are pending. No implementation, prototype or design approval exists; T000 must research the design and obtain explicit human approval.

## Shared task contract

Checklist states follow [the atomic template](../../templates/task-template.md): `[ ]` pending, `[~]` in progress, `[!]` blocked, `[v]` validated awaiting delivery, `[x]` complete. There are eight ordered draft tasks T000-T007; T000 may re-split them preserving IDs and criteria. Cross-feature dependencies are qualified. All tasks inherit spec non-goals and plan one-task/one-PR/native-delivery duties.

Minimum common read: injected repository instructions; constitution; PROJECT_STATUS selected checkpoint; MILESTONES execution index; complete spec.md; selected task and prerequisite delivery record; applicable plan validation and delivery headings; ADR-0015 and the toolchain delivery record when recovering/delivering. Read only the task-specific additional sources below. V-DOC, V-CODE and V-GUI refer to the exact commands/scenarios in [plan validation protocols](plan.md#validation-protocols); these are required duties, not observed passes.

Before successor execution verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015's 2026-10-15 amendment; no release download) and reconcile only observed completion on the next ordinary task branch, then run the offline state checker. Missing approval or acceptance, or an unmerged PR, keeps that task selected; never create a bookkeeping PR, infer approval from precedent or search globally for an unchecked historical task. Every task records the actual owned PR number/URL before final CI and qualifies `[x]` only by observed acceptance plus the verified MERGED PR; the next task writes the one-line delivery record (PR, reviewed head, merge commit, CI run id).

## Atomic tasks

- [ ] T000 — Research HDR skylight architecture and obtain explicit human approval.
  Weight: heavy
  Depends on: 0023:T006
  Requirements: spec.md R1-R10 and Architecture approval boundary; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) product scope; accepted ADR-0003/0006/0009/0011/0017/0018/0020/0021/0022 constraints; KI-0001/0003/0004/0008/0010/0018; TD-0005/0007/0008.
  Scope: source/official-reference research (the HDR environment and IBL practice of Unity, Unreal and Godot, the split-sum/prefilter/irradiance literature and the Vulkan facts for float formats, cubemaps, mips and compute filtering, the Radiance `.hdr` and OpenEXR formats and decoders, candidate licensed content; each with URL and access date), a concrete option comparison and recommendation per decision area in the spec's Architecture approval boundary and the plan's decision packet (source format and decoder, asset form, GPU resources and processing, public RHI, binding and parameter delivery, preview environment, authoring and persistence, exposure/colour pipeline and sky, content/validation/measurement), cost hypotheses as unmeasured with real later measurement scenarios, a new ADR, and the answers to what M21 hands over (research.md "What M21 hands over"). No code, prototype or dependency is added.
  Read: common read set; plan Fresh-session recovery and T000 decision packet; research.md; `engine/rhi` (`device.hpp`, `descriptor.hpp`, `types.hpp`, `sync.hpp`) and its Vulkan backend as needed, `engine/assets` (texture decode, kinds, catalog, `AssetManager`), `engine/scene_renderer`, `shaders/textured_mesh.frag.slang`, `engine/scene` (serialization), `editor/{main,inspector_panel,asset_browser,asset_preview,scene_draws,light_feed}.*`, ADR-0020/0021/0022 as-built sections, `docs/known-issues.md`, `docs/technical-debt.md`, `docs/performance/{asset-browser,textured-material}-baseline.md`.
  Acceptance: every decision area has compared options, a recommendation, rejected alternatives, consequences, cost hypotheses (unmeasured), revisit criteria and a real later measurement scenario where relevant; concrete affected files/interfaces/ownership and any ADR amendments are enumerated; every public RHI/API change, asset-format and scene-schema change, shared-ownership change and any new dependency is called out for explicit human approval; the human's actual approval, partial approval or declination is recorded exactly; the later tasks' scopes are updated to the approved design (and re-split if needed) without losing R1-R10.
  Validation: documentary source-vs-proposal/consequence review plus V-DOC's exact commands and actual current-head documentary CI. An approval alone does not prove a runtime result. No engine or GUI test pass is claimed.
  Approval gate: REQUIRED before T001+. If the proposal is declined/deferred or partly approved, keep T000 `[!]` with the exact unanswered decision/unblock condition; do not silently pick an alternative or proceed. Even if approved now, T000 is one whole `/next` invocation and ends after its own delivery, never T001 code.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned documentation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T001 — Implement the approved float/HDR texture and cubemap resource path.
  Weight: heavy
  Depends on: T000
  Requirements: spec.md R1, R6, R7, R9; approved T000 resource design and public-RHI disposition.
  Scope: only the approved additive RHI resource calls (float format, mips, cube or the approved alternative, registration for sampling, processing hooks), every `Device` implementer and fake, the Vulkan backend with its barriers, bounded slot or binding allocation and failure diagnostics, the CPU tests and a throwaway real-GPU smoke with validation on; no asset, shader or editor change.
  Read: common read set; T000 receipt and the approved ADR; `engine/rhi` (all public headers) and `engine/rhi/vulkan/src/{vulkan_resources,vulkan_descriptors,vulkan_device,vulkan_barriers,vulkan_pipeline}.*`; `tests/{null_device,counting_device}.hpp`, `tests/test_material_instance.cpp`, `tests/test_rhi_types.cpp`; KI-0003/0004/0018.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum validation of descriptors and extents, cap and failure paths that leave the device unchanged, no leak or double destroy (a fake that detects both), and every `Device` implementer builds and passes.
  Validation: V-CODE with behavioral tests plus sanitizer checks (GPU-resource ownership), a real-GPU smoke with validation on and the affected samples' smoke.
  Approval gate: T000 approval and verified delivery required; any RHI/API/ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T002 — Implement the approved environment asset kind, decoding and licensed content.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R1, R7-R9; approved T000 source-format, decoder and asset-form design.
  Scope: only the approved decoder (and its dependency approval and third-party notice), the asset kind or role with sidecar identity, importer name and catalog/browser/preview wiring that does not render lighting yet, the licensed sample environment with its recorded source and license, and the CPU tests; no shader and no authoring.
  Read: common read set; T000 receipt and the approved ADR; `engine/assets` (all), `editor/{asset_browser,asset_browser_panel,asset_preview,asset_payload}.*`, `tests/test_asset_{catalog,kinds}.cpp`, `tests/test_texture_asset.cpp`; `assets/README.md`, `projects/Sandbox/Assets/README.md`.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum decode against reference pixels with float preservation (a value above 1.0 survives), refusal of malformed, truncated and unsupported files with a specific cause, catalog, `WrongKind` and unknown-kind behavior, and the recorded content license.
  Validation: V-CODE with behavioral tests plus sanitizer checks for the decoder, V-GUI scenario 1 for the changed surface.
  Approval gate: T001's verified delivery required; a new dependency, sidecar or asset-format change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T003 — Implement the approved environment processing and shader integration.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R2, R3, R6, R7, R9; approved T000 processing, binding and fallback design.
  Scope: only the approved irradiance/prefilter/BRDF processing with its resources and lifetime, the shader integration (diffuse and specular lookups under the approved fallback, the parameter buffer, the sample permutations), the scene renderer inputs and the CPU tests of the processed data against reference values; no authoring UI and no persistence.
  Read: common read set; T000 receipt and the approved ADR; `engine/scene_renderer` (all), `shaders/textured_mesh.frag.slang`, `engine/rhi` as T001 left it, `samples/{lighting_demo,pbr_demo,textured_mesh_demo}`, `tests/{test_scene_renderer,test_shader_ports}.cpp`; KI-0003/0004.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum the processed data matches reference values, the no-environment result of the editor tabs and the lit samples is provably unchanged, no GPU resource leaks on failure, resize, minimize or teardown, and the layouts that are hand-kept agree (a mutation of one fails a test).
  Validation: V-CODE with behavioral tests plus sanitizer checks, an affected-sample smoke (the lit samples) on real validation-enabled hardware, and V-GUI scenarios 2 and 3 for the changed surface.
  Approval gate: T002's verified delivery required; any RHI/API/ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T004 — Implement the approved environment authoring, persistence and exposure.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4, R5, R7, R9; approved T000 authoring, persistence and exposure design.
  Scope: only the approved model (component, scene entry or project setting), the controls for the asset, intensity and orientation, the undoable edits, the save/load entries with the approved tolerance for old files and unresolved assets, the approved exposure scope and the CPU tests; no new renderer mechanism.
  Read: common read set; T000 receipt and the approved ADR; `engine/scene` and `engine/ecs` serialization, `editor/{edit_history,inspector_panel,scene_io_panel,main,light_feed}.*`, `tests/test_{component_serialization,scene_save_load}.cpp`, `tests/test_editor_edit_history.cpp`; ADR-0009 amendments; KI-0008.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum a single undo step per edit, the persistence round trip with stable ids, an unresolved asset and an old scene file loading as approved, and no scene-schema change beyond the approved one.
  Validation: V-CODE with behavioral tests plus actual V-GUI scenarios 2-4 with clean inspected logs.
  Approval gate: T003's verified delivery required; any scene-schema or data-model change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T005 — Implement the approved browser, preview and visible-environment integration.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R5-R9; approved T000 browser, preview-environment and sky design.
  Scope: only the approved browser behavior for the environment kind, the preview environment and metal thumbnails (the 0023 isolation from device-global state unless amended), the optional visible environment (background pass) and the fallback, the descriptor and preview budgets and the CPU tests of any request/cache logic changed.
  Read: common read set; T000 receipt and the approved ADR; ADR-0022 as-built; `editor/{asset_browser,asset_browser_panel,asset_preview,thumbnail_cache,model_preview,asset_payload,placement,viewport_panel,scene_draws,main}.*`, `engine/scene_renderer`; KI-0003/0010/0015.
  Acceptance: to be fixed by T000's behavioral test contract; at minimum the browser and preview behavior as approved, the preview isolation (a preview never writes device-global state) and the picking/selection contracts are provably unchanged, no GPU resource or ImGui set leaks.
  Validation: V-CODE with behavioral tests plus sanitizer checks, V-GUI scenarios 1, 2 and 5 for the changed surface.
  Approval gate: T004's verified delivery required; any ownership change outside the approved design returns to human disposition.
  Evidence: pending; record commands, revisions, environment, observed results and review.
  PR: pending actual owned implementation PR; declare real number/URL before final CI.
  Publication: pending until MERGED.

- [ ] T006 — Prove complete real-editor HDR skylight acceptance.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R1-R9, especially R9; the approved measurement and regression policy; T001-T005 delivered implementation.
  Scope: actual full live GUI/log matrix (load, diffuse, specular and metals, authoring and persistence, regression, the lit samples), the approved measurements and required behavioral regressions, and bounded corrections to the approved feature only. No new mechanism, scope expansion or unrelated polish. A missing hardware/UI/scenario/evidence prerequisite remains pending with its exact unblock condition.
  Read: common read set; complete plan V-CODE/V-GUI protocols; the approved ADR; T001-T005 evidence and current affected paths; the M20 and M21 measurement records.
  Acceptance: all six V-GUI scenarios and R1-R8 outcomes pass on the actual editor/hardware, including M16-M21 regression, with full logs clean except explicitly expected diagnostics. Required behavioral tests and applicable quality checks pass without suppression. Record only actual measurements; missing evidence is not green.
  Validation: execute exact V-CODE and complete V-GUI 1-6 with real recorded environments and inspected native logs; review acceptance against each requirement and the approved contract. Full CI cannot replace live GUI evidence.
  Approval gate: no new architecture or validation waiver implied; changes to approved behavior or missing-scenario disposition require actual human approval. Failure blocks acceptance rather than narrowing tests.
  Evidence: pending; retain requirement-to-scenario/test mapping, commands/dates/revisions/environment/GPU-driver/display scale, observed results and complete logs, independent review and delivery record.
  PR: pending actual owned acceptance PR; declare real number/URL before final CI.
  Publication: pending; feature closure remains T007 even after this task's verified acceptance.

- [ ] T007 — Converge M22 and prepare the next approved M23 bundle.
  Depends on: T006
  Requirements: spec.md R10 and Feature exit criteria; all R1-R9 acceptance; constitution applicable DoD; ADR-0016 and the owning MILESTONES M23 reservation.
  Scope: explicit Code vs Spec vs Plan vs Tasks/ADRs/DoD review, final observed feature rollups/checkpoint/evidence, meaningful human self-demo, and preparation of the real next bundle from the approved M23 / Phase 8c reservation (unshadowed spotlights) as a documentation-only handoff with its own first research/human architecture task. The handoff carries what M22 leaves for M23 (the GPU light ABI and culling with the environment present, the one-shadowed-view and device-global light-state limits, the exposure/tone-map decision, the preview environment). No M23 engine/editor implementation, unselected architecture approval or invented stage/priority.
  Read: common read set; complete delivered 0024 spec/plan, task evidence and research/accepted ADRs; actual affected code/tests and T006 live evidence; constitution DoD; approved M23 scope in ROADMAP/MILESTONES/FEATURES and ADR-0016; task template and recovery/delivery protocol; the delivered 0023 T006 handoff as the pattern.
  Acceptance: no missing R1-R9 implementation, stale callers, unapproved design drift, untested behavioral boundary, unsafe lifetime, unfinished scaffold or acceptance gap; applicable DoD and independent convergence review recorded; global owners reflect observed M22 delivery and the selected next bundle; the next bundle is complete/readable/recoverable with a deterministic first research/approval task, not a nonexistent link or blanket approval; exact real-editor demo instructions without promising unbuilt features.
  Validation: documentary requirement/ADR/source/test/evidence convergence plus V-DOC; run V-CODE/V-GUI only for new source changes or uncovered acceptance.
  Approval gate: the approved M23 reservation determines successor identity/scope; new M23 designs remain future explicit human approvals. No product stage is inferred and no M23 task executes here.
  Evidence: pending; record dated requirement-to-code/test/live/ADR/DoD mapping, review dispositions, demo instructions, successor read set/task handoff and final commands/results.
  PR: pending actual owned convergence/handoff PR; declare real number/URL before final CI.
  Publication: pending until MERGED; M22 is not COMPLETE until all required convergence/DoD and verified terminal delivery exist.
