# Plan: 0018 - Editor viewport selection

Status: APPROVED (2026-10-13) — product/process scope plus explicit T001 human architecture receipt selecting accepted ADR-0017. T000-T004 terminal delivery is verified; T005-T007 are validated on one close-out PR (one-time ADR-0015 amendment, 2026-10-14) awaiting native delivery. Focused local V-CODE keeps live acceptance/full protected CI unchanged.

## Authority and starting boundary

[Spec](spec.md) owns R1-R10 and the dated user quote; [ADR-0016](../../../docs/decisions/ADR-0016-scene-authoring-priority.md) owns the product-priority amendment. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the current-source baseline and unselected alternatives. T000 is documentation work on owned `chore/scene-authoring-roadmap`, initially based on `987bb32504e45ef8911a77cafac70b9a0559f2b0`; Main owns global-document integration, verified 0015:T007 reconciliation and native validation/delivery.

T001 explicitly selects [ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)'s full-handle GPU auxiliary output, bounded synchronous readback/transition ownership and editor-local selection/scene epoch with submitted-frame/texel/input behavior. No CPU retention, async system, native bridge expansion, schema/dependency change or arbitrary renderer migration is implied. Existing toolkit, asset/UUID and ECS/Scene/physics contracts remain; DockBuilder versus a fresh INI stays a reversible T005 choice within R8.

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this spec, and the selected T000/T001 task records. Follow the existing `/next` protocol and ADR-0015, not an unchecked historical-task scan.
2. If T000 is still `[~]`, resume its documentation/local acceptance; a release alone cannot complete an unvalidated task. For a committed `[v]` publication snapshot, fetch and verify same-repository `evidence-0018-T000` native PR/run/head/base/tested/merge/tag/cleanup identities, assets, SHA-256 and archive integrity using the linked [toolchain procedure](../../../docs/setup/toolchain.md#one-pr-evidence-release-lifecycle). Declared URLs, draft releases and intent do not qualify delivery; missing/mismatched evidence pins T000. An existing `[x]` with an unfinished publication checkpoint still recovers that same delivery before selection.
3. Once terminal T000 evidence is verified, create the ordinary owned **0018:T001** branch. Reconcile only observed T000 `[x]` and the owning index/checkpoint facts there, before `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`. Require exit 0 and consistent state; an approval blocker is valid but not permission to skip it. Include reconciliation in T001's sole PR, never a bookkeeping PR/direct main commit.
4. Execute only first-incomplete **0018:T001**. Research, present the concrete proposal and record the human decision. If no decision is available, stay at T001 with its exact unanswered architecture questions. If approved now, finish/deliver T001 and stop; T002 belongs to a later `/next`. Recovery of any interrupted task follows the same receipt-first rule.

## T001 decision packet and architecture gate

Minimum packet, based on actual source/official references rather than guesses:

- Inventory the currently rendered mesh set, asset acquisition/teardown, procedural registration and imported geometry/index ranges, world transforms, depth/culling/clipping, Vulkan projection convention and viewport render/UI frame order.
- Compare a CPU mesh-geometry hit path with a GPU visible-ID/readback path. CPU geometry is not currently available from `MeshAsset`; explicitly evaluate retention/representation/ownership, cost for imported and procedural meshes, and agreement with visible pixel coverage. GPU picking must explicitly evaluate attachments/pipeline/pass integration, ID-to-full-entity mapping, copy/host visibility/completion, resource lifetime, frame correspondence and stale-result rejection. Neither choice is a collider-only or primitive-special-case shortcut.
- Define one shared selection's ownership and all current writers/readers; identify invalidation for deletion, entity generation reuse, successful scene replacement, failed load, newer input, resize and any deferred result. A raw entity value alone cannot distinguish registries in different scenes.
- Specify image-coordinate conversion, DPI/render-extent relation, edge/tie behavior, input/gesture exclusions and request/result freshness, plus testable observable outcomes. State how the picked frame/camera/world snapshot corresponds to the image the user clicked.
- Enumerate concrete files/interfaces/ownership changes and any necessary amendments to ADR-0003/0006/0008/0009/0010/0011. Keep generic engine/gameplay APIs Vulkan-free and give every transition/resource exactly one owner. Existing direct viewport recording does not authorize additional synchronization paths automatically.
- Define expected resource/latency costs as hypotheses; distinguish estimates from measurements and prescribe actual measurement scenarios for the chosen path. Do not claim a latency or memory result that was not measured, invent a performance threshold, or introduce perpetual per-frame copies/allocations without justification.
- Present alternatives, recommendation, rejected options, consequences and revisit criteria. Ask for explicit human disposition of the mechanism plus material API/data model, memory/threading/module ownership, renderer/synchronization, dependency and behavioral tradeoffs. Record date, exact accepted/rejected scope and source in T001; accepted ADR(s) own consequential decisions.

**Gate:** T002-T005 cannot start until T001's actual architecture approval, approved plan amendments, concrete affected-file/read-set lists and observable test contracts are recorded and T001 delivery is verified. Amend the conditional implementation records faithfully without broadening product scope or erasing IDs. If a chosen approach does not fit a bounded task, revise decomposition under the repository task protocol before implementation; do not hide new systems in T003. No source implementation, mock/stub path or picking prototype belongs to this approval invocation.

### T001 accepted decision (2026-10-13)

The human explicitly selected **Approve GPU synchronous packet** and
**Approve submitted-frame contract**; [T001 receipt](tasks.md#t001-architecture-approval-receipt-2026-10-13)
owns exact scope/source/date. [ADR-0017](../../../docs/decisions/ADR-0017-viewport-picking.md)
owns bounded Vulkan-free auxiliary attachment/typed-clear/synchronous two-word
readback with reusable private backend resources and sole transition owners,
full-handle/editor-scene identity, logical submitted-frame/half-open texel/input
admission and selection lifecycle. Read research.md for source/official facts,
viable unselected CPU/R32/async/replay alternatives and unmeasured costs.

No physical compositor scanout guarantee, CPU fallback, deferred-result queue,
new thread/dependency/scene format or general synchronization/renderer redesign.
The accepted blocking-click and ID memory/bandwidth tradeoff must still be
measured on real hardware in later tasks, never asserted from this approval.
ADR-0003/0006/0010 index only this explicit approved extension; asset/ECS/Scene
contracts remain unchanged. T003 is bounded RHI capability and T003a is the real
editor path, preserving original T003 scope/criteria and all original IDs;
T004 depends on T003a. Nine tasks remain dependency-ordered. No source code,
prototype or T002 executes in this approval invocation.


## Conditional implementation boundaries

### T002 — Shared selection and lifecycle

After verified T001 delivery, implement editor/selection_state.hpp/.cpp as the main-owned full-Entity/scene-epoch/intent authority from ADR-0017. Migrate all Hierarchy row/create/delete and main Inspector/gizmo readers; remove obsolete static/getter, no aliases. Commit successful scene replacement only after temporary load succeeds, advancing epoch/clearing; failure preserves. Validate deletion/reuse/equal numeric handles across scenes and explicit matching hit/background/unavailable intent admission as behavior. No async queue, picking algorithm or serialized selection; all affected source files/read sets are concrete in T002 and ADR-0017.

T002 internal choice (2026-10-13): SelectionState keeps only full Entity and
uint64 scene/intent counters; typed value intents reserve synchronous admission,
and optional<Entity> distinguishes unavailable from actual null background.
Successful application consumes its intent; explicit reselection/deselection
and invalidated deletion advance ordering. Viewport-owned image/frame admission
remains T003a/T004, not a synthetic async system here. A temporary Hierarchy
draw-local validated Entity cache avoids repeated per-row Registry checks;
there is no second persistent authority. The editor-only
load_scene_preserving_selection template factors the existing temporary
load/prepare/commit boundary for Main and real CPU tests; Main still owns both
Scene and selection, and the synchronous prepare callback introduces no
std::function/copy/allocation overhead. No engine data/ownership/API change.

T002 pause/operator receipt (2026-10-13): the human offers to run interactive
tests and explicitly requests homework for next time. The owning
[T002 homework](tasks.md#t002-gui-homework-and-paused-resume-2026-10-13) retains
the exact four scenarios, disposable settings/scene/log launch, observed CPU/
quality evidence and first-next-invocation gate. This changes operator/timing,
not requirements. Keep T002[!]/awaiting_verification/draft PR#88; no further code
or successor before actual results/full-session log inspection and same-task
native delivery. Reuse only source-applicable observed checks, never claim a
launch is GUI acceptance or copy old checks onto a changed final head.

T002 recovery/internal correction (2026-10-14): human homework1-4 PASS results
arrived, but direct gizmo drag moves the floating Viewport. Installed toolkit
mouse-frame diagnosis proves ImGui's default content-drag arbitration conflicts
with the overlay. Set the existing ImGuiIO title-bar-only movement option in
Main initialization; preserve title/tab docking and all saved settings. This
reversible editor-local interaction correction uses no extra allocation/API,
dependency, picking logic or layout initializer. Keep accepted number-edit/load/
delete outcomes; request corrected direct gizmo/title-bar visual verification
and full logs before acceptance. Native file dialogs/menu-bar redesign remain
future unscheduled requests, not this task or an architecture approval.

T002 acceptance receipt (2026-10-14): exact human confirmation **"I confirm it
is now working."** accepts the requested corrected gizmo/title-bar check.
Main inspects its complete validation-enabled log through normal owned shutdown/
exit0, verifies all11 source hashes and actual executable against retained
native/GUI provenance, and reviews T002's criteria/accepted contract. The owning
ledger records actual source/CPU/quality/GUI acceptance and truthful[v] publication;
current protected full CI/merge/cleanup/re-downloaded native receipt stay pending.
No completed scenario is replayed or whole-feature acceptance inferred.


### T003 — Bounded RHI auxiliary-output/readback capability

Implement only accepted ADR-0017 integer format/optional auxiliary pipeline output, OffscreenRenderingDesc clean cutover and read_image_pixel_uint2_sync with reusable staging/private command/fence and explicit host visibility/invalidation. Actual native integer MRT/typed-clear/two-word-copy and old one-color/depth smoke plus full quality are required. Concrete RHI/Vulkan/FakeDevice/sole Viewport call files are in T003; no full editor picking path/UI or asset changes.

T003 reversible internal choices (2026-10-14): descriptor image handles have
explicit invalid default initialization, including the absent auxiliary image,
so strict Clang designated-initializer diagnostics need no call-site filler or
suppression. Backend-only image usage/retirement metadata rejects stale reads
before deferred destruction without changing existing GPU observers/getters.
An immediate-call record lookup is never retained; a callback-scoped recording
guard does not change frame acquisition/submission. Lazy mapped eight-byte
staging, one private command pool/buffer/fence and cached format limits avoid
per-read allocations/queries. VMA's installed allocation-relative invalidation
helper owns aligned noncoherent handling. Actual memory-type availability and
coherence, host timings and image/staging bytes belong in T003's evidence;
coherent hardware is not a claimed noncoherent execution pass. No benchmark
threshold, queue/thread/asset change or wider public mapping API is introduced.

### T003a — Real approved full-handle viewport path

Integrate delivered RHI through the same actual procedural/imported/world/index draw: editor-specific identical-position shader output, ID image lifetime, submitted-frame metadata and old-texel read before overwrite. Apply T002 scene/generation/image/intent guards and ADR-0017 coverage/tie/coordinate policy. Actual mesh/depth/clip/occlusion/hole/transformed/full-handle GPU smoke and later measurements remain original T003 acceptance, not a mock. Concrete viewport/main/shader/editor-target files are in T003a; UI click routing stays T004.

T003a internal choice (2026-10-14): Viewport retains only value metadata for
the current image item and recorded/submitted camera/scene/image/serial snapshot;
no Registry/asset observer or per-frame ID table. Main calls finish_frame only
after the actual render_frame bool, and invalidates before swapchain resize or
minimize. The synchronous read_pixel returns original Entity words or nullopt;
Main's existing SelectionState owns full-generation/scene/intent application.
No deferred result interface or UI click routing is introduced. Real-path
GPU acceptance and actual attachment/allocation/host measurements remain required;
the full interactive GUI/DPI matrix and click latency remain T004/T006.

### T004 — Viewport UI/input integration

Connect the real T003a path to image-item left clicks and T002 authority. Apply accepted ADR-0017 half-open floor mapping, logical submitted-frame/matching-rectangle safety, originating gesture/current gizmo/popup/camera exclusions and unavailable-versus-background admission. Test actual coordinate/input boundaries and demonstrate shared targets in real GUI; gizmo convergence by next UI frame is explicit. No dock initializer, authoring-essentials or physics scope.

T004 internal choice (2026-10-14): pure value logic lives in editor-local
`viewport_pick.hpp/.cpp` (no ImGui/RHI dependency, so CTest links it).
`ViewportPanel::draw_panel` reads the default-flag `IsItemHovered()` right after
the image item (ImGui's own popup/active-widget/overlap/resize-grip blocking),
then submits the gizmo, which now returns whether the pointer belongs to it
(`IsOver()||IsUsing()` after its submission), and finally admits only the frame
of a fresh non-repeating left press mapped from `MouseClickedPos`. Main
consumes the single `take_pick_request()` right after `draw_panel`, before
Hierarchy/Inspector and the render, via intent-before-read `apply_viewport_pick`.
No new public engine API, queue, retained observer or deferred result.

### T005 — Fresh dock layout

Apply a small editor-local initial dock arrangement with Viewport, Hierarchy, Inspector and Scene access only when no user layout exists. Choose a reversible local implementation consistent with installed ImGui guidance; any material toolkit/dependency/settings migration requires its own approval, not presumed T001 permission. Prove fresh vs persisted/customized state with actual launches. Never erase the user's real settings for validation; use isolated temporary working/settings locations and retain/restore any copied fixture. No reset button, global layout migration or multi-viewport expansion.

T005 internal choice (2026-10-14): fresh means the ImGui ini is missing, empty or whitespace-only when checked before the first frame (`dock_settings.*`, pure and CPU-tested; any other content, unreadable path or directory is an existing layout and fails closed). `dock_layout.*` builds the arrangement once with ImGui's DockBuilder right after `DockSpaceOverViewport()` returns the default dockspace id (so saved docking still maps): left sidebar 22% (Hierarchy 38% / Inspector / Scene 25%), Viewport in the rest. No reset feature, deletion or migration; a floating-only existing ini is intentionally left alone.

### T006 — Complete live acceptance

Run the complete GUI/log matrix below and approved behavioral regression coverage. Inspect failures and fix within already approved scope before claiming acceptance; new architecture changes return to a human gate. Retain actual logs and source/revision/environment identities. No unrelated feature, testing framework or cosmetic expansion.

T006 internal choice (2026-10-14): KI-0015 (minimize creating a zero-extent swapchain with validation errors) is corrected inside the Vulkan backend (`recreate` returns bool and defers on a zero surface extent; the device keeps its retry request and returns before the fence; the fence is reset only after a successful acquire) plus the editor loop skipping resize/render while minimized. This is the scoped disposition ADR-0017 required for frame orchestration: internal only, no public RHI API change, found and verified through independent review and live minimize/restore runs. T005-T007 share one PR under the one-time ADR-0015 amendment.

### T007 — Convergence and next approved reservation

Compare Code vs Spec vs Plan vs Tasks/ADRs and full applicable constitution DoD; inspect tests, actual GPU/log evidence and performance evidence where relevant. Record a reproducible human self-demo. Reconcile feature/catalog/index/checkpoint and only applicable architecture/issue/debt documentation from observed evidence, then prepare the real **0019-editor-authoring-essentials** bundle from the approved **M17 / Phase 11d** reservation: persistent entity names, duplicate, frame-selection and undo/redo including create/delete/transform edits. Its separate bounded tasks begin with research/explicit architecture approval, including persistence, history ownership/lifetime and duplication/parent-child policy. Do not implement those features or invent a stage. Publish T007 before successor readiness; next session verifies T007's receipt, reconciles closure in the first ordinary 0019 task and follows that selected ledger.

## Validation protocols

These are required future execution commands/scenarios, **not results observed by T000**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/tool/evidence stays pending. Changes to validation strategy that affect a material correctness tradeoff require the repository approval process.

### V-DOC — Documentation and readiness

From repository root, after integration/reconciliation, run:

```powershell
pwsh -NoProfile -File scripts/test_project_state.ps1
pwsh -NoProfile -File scripts/test_ci_change_scope.ps1
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
```

Expect native zero exits, passing existing behavioral fixtures and consistent selected-task/dependency/approval/checkpoint state. Before execution, readiness must reflect required approvals/dependencies; an intentionally pending T001 approval is recorded as such, not forced ready. Review local Markdown targets and cross-document IDs/stage order against their owners; add no wording/wiring/default tests. Obtain actual current-head documentary CI scope/state/quality-gate; engine/analysis/format jobs are NOT APPLICABLE/skipped for a truly documentation-only delta. Do not invent their success.

### V-CODE — Behavioral and applicable quality checks

Under human-approved2026-10-14 maintenance0017:T007, routine source tasks use
one relevant local Debug preset, affected behavioral tests and the task's actual
changed-path GPU/editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands).
Normally configure/build msvc-debug, then run its affected existing CTest cases
with a recorded `-R` selector or its full suite when broader coverage is needed:

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration,
memory/UB, diagnostic, build/dependency or performance risks, recording the reason.
Do not routinely repeat all six local presets/Tidy/Format before full CI. Full
current-head protected CI still runs msvc-debug, msvc-release, clang-debug,
clang-release, clang-asan, clang-ubsan, Tidy, Format and mandatory state/scope/gate.
Also apply V-DOC. Retain actual local transcripts and applicable native CI/JUnit;
an omitted local command is not an executed check. Historical T002/T003 full
local matrix results remain evidence at their recorded revision.

Add selection/generation/scene/freshness, geometry and coordinate/admission
behavioral tests where CPU coverage is appropriate. Source scans, constant/default
assertions or a mock picker do not prove the chosen path. Every task-specific
GPU/UI/performance scenario remains required; GUI-only behavior is V-GUI, not
a claim that CTest drove ImGui.

### V-GUI — Real editor scenarios and logs

From repository root in the documented developer/runtime environment, launch `& .\build\msvc-debug\editor\aurore_editor.exe` on real Vulkan hardware with validation enabled. Record revision, build, GPU/driver, OS, actual display scale, rendered extent and settings state. For isolated fresh-layout proof launch the same absolute executable from a disposable working/settings location; preserve the user's existing layout. Capture complete editor/stdout/stderr/Vulkan validation logs using native tooling; inspect them through clean shutdown, not screenshots alone. Use the actual imported-mesh path already supported (no new import UI) and procedural content, with colliders absent; record fixture provenance and setup. Matrix:

1. Click each visibly separate mesh, including nonuniform/parent-transformed procedural and imported content; verify Hierarchy highlight, Inspector entity and gizmo target; transform selected entity and confirm it is that visible entity.
2. Overlap opaque meshes at different depths; click shared visible coverage and a rear-only exposed region; pick front at overlap, rear only where exposed. Click outside actual geometry but inside broad bounds and on background; verify miss/deselect rather than an invisible hit.
3. Select through Hierarchy then viewport then background; verify one authoritative selection. Exercise gizmo hover/drag, camera orbit/pan/zoom and simultaneous/existing gestures; no accidental pick/deselect. Click other panels, dock tabs/title/resize controls and popup/menu UI; no viewport selection change.
4. Click image center, corners and just outside its admitted pixel boundaries; move/re-dock/resize the panel, minimize/restore and hide/show it. Repeat at two actual available display scales, including a non-100% scale, recording values and extents; no offset, out-of-bounds access or mismatched old image. If a needed scale cannot be exercised, keep that acceptance pending rather than claiming DPI proof.
5. Delete the selected entity, create enough to exercise slot reuse, and replace the scene by successful load with potentially equal entity handles. Selection clears and no unrelated entity becomes selected. A failing load leaves current scene/selection valid. If results are deferred, actually exercise in-flight deletion/load/resize/newer selection and retain request/result-order evidence; obsolete results have no effect.
6. Launch with isolated fresh settings: substantial docked Viewport and accessible authoring panels. Customize/relaunch that layout and separately relaunch an existing saved layout: neither is overwritten. Shutdown/relaunch remains usable.

Expected: all R1-R8 outcomes, responsive picking under the approved T001 policy, no crash/assert/dangling or out-of-bounds access, clean actual Vulkan validation and no unexplained editor errors. Deliberate invalid-load diagnostics are retained/identified, not suppressed. Measure/report chosen-path latency/resource behavior under T001's actual scenarios where performance-relevant; do not fabricate numeric limits/results. A build, launch alone, screenshot or physics demo is not this matrix.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) and the [native toolchain lifecycle](../../../docs/setup/toolchain.md#one-pr-evidence-release-lifecycle). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; declare the actual PR and deterministic task-specific release before final CI. Record dates, revision/environment, exact commands/scenarios, observed outcomes, approvals/reviews and durable local evidence. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI, exact-reviewed-head protected merge, owned cleanup and re-downloaded published prerelease/non-latest release assets/identities/hash are required before `[x]`. Late receipts cannot invent local acceptance or architectural approval. No second receipt/closure PR, direct main bookkeeping or successor implementation in the same `/next`.
