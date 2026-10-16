# Aurore Engine - Project Status

Last updated: 2026-10-16

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M18
- Feature: 0020-project-assets-static-import
- Task: 0020:T005
- Phase: publication
- Branch: feature/0020-convergence
- Integration base: 9155cdd7696bfb0054638fad3987ca48a6d07db2
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0020:T005 (final M18 convergence/DoD, the human demo and the documentation-only M19 `0021-editor-lit-scene-rendering` bundle with its own T000 research/approval gate; no engine/editor source change) is validated on sole PR#111 (feature/0020-convergence). The next invocation verifies PR#111 with `gh pr view`/`gh run list` and branch-absence checks (no evidence release): if MERGED with a successful documentary run (change-scope, project-state, quality-gate), fold T005 `[x]`, M18 COMPLETE and F2001/F2002 with the delivery line on the first ordinary 0021:T000 branch and execute only 0021:T000 (research and human architecture approval; no M19 implementation); if not merged, resume PR#111 Ready/CI/merge/cleanup. Local acceptance (V-DOC fixtures, the independent review, the recorded convergence/DoD) is in the 0020 ledger. No second PR or bookkeeping PR.

**0020:T004 delivery recovered (2026-10-16):** sole PR#110 reviewed `b56d1c84` MERGED at `9155cdd7` (second parent equals the reviewed head); documentary run `38903073675` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests; a draft-event run `38903064522` on the same head was skipped); branch `feature/0020-live-acceptance` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T005 branch.

## Current scope

**Scene authoring priority approved (2026-10-13):** the human accepts the
recommended selection/import/lit-editor/materials/browser/skylight/spotlight
order plus authoring essentials, default docking, explicit collision authoring
and persistent reference-scene acceptance before the playable character.
ROADMAP owns priority; MILESTONES owns active/reserved stage mapping;
ADR-0016 records product approval versus unchosen technical design gates.
M16/0018 and M17/0019 are COMPLETE (see below). M18/0020 is VALIDATION_PENDING: T000 (ADR-0019 architecture approval), T001 (project descriptor, catalog and resolution core), T002 (static glTF model importer), T002a (platform file dialogs), T002b (editor menu bar), T003 (editor project wiring and scene resolution), T003a (Import Mesh action and model placement) and T004 (complete real-editor import and persistence acceptance) are delivered; T005 (final convergence/DoD, human demo and the prepared M19 `0021-editor-lit-scene-rendering` bundle, DRAFT and unstarted) is validated awaiting delivery on sole PR#111. M18 is COMPLETE only when that delivery is folded. Maintenance 0017 is delivered.

**0020:T003a delivery recovered (2026-10-16):** sole PR#109 reviewed `09eea5a4` MERGED at `43ba4cea` (second parent equals the reviewed head); full run `38896488179` all 11 checks success on the reviewed head (a draft-event run `38896479948` on the same head was skipped); branch `feature/0020-import-mesh` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T004 branch.

**0020:T004 local acceptance (2026-10-16):** the V-GUI matrix (scenarios 1-6) ran on the real editor (RX 7900 XTX, Vulkan validation on, 100% display scale) over six runs on temp project copies, with msvc-debug 362/362 on the unchanged sources: `File > Import Mesh...` through the OS dialog imported the fixtures and the CC0 `sphere.glb` copy (145 entities in one undo step), nine unsupported inputs each gave a specific cause with no file or scene change, a camera file imported with warnings, a saved scene reloaded in a moved project folder with 9 mesh references and 0 unresolved, a lost sidecar / deleted source / stale legacy id each produced one diagnostic per id, the Scene panel count and kept references through a re-save, and the File/Edit menu, dialogs, shortcuts, renaming with undo/redo, resize/minimize and picking behaved as before; all logs show no validation message and no crash. No source change was needed. Not claimed: display scales other than 100%, typed Inspector number entry, a visible render of the 0.001-unit-radius `sphere.glb` hierarchy, a live observation that a refusal leaves history unchanged (CPU tests only). Details and limits are in the 0020 ledger.

**0020:T003a local acceptance (2026-10-16):** `File > Import Mesh...` opens the OS dialog (`*.glb;*.gltf`) and `import_model` validates the file first (a refusal writes and changes nothing and names the cause), imports it in place when it is under `Assets/` or copies it (model, `.gltf` buffers) to `Assets/Models/<stem>/` without ever overwriting, writes/reuses the sidecar, adds the catalog entry, uploads the GPU buffers and places the node hierarchy (names, local TRS, sub-mesh `first_index`, `Primitive k` children, a stem root for several roots, default color) under the current selection as one undoable `InsertEdit`, selected; a failure removes only what that import created. 22 new CPU cases (msvc-debug 362/362, Format 219 files, Tidy 124 files). Live editor runs on temp project copies (validation on, logs inspected): triangle, nested hierarchy, external-buffer `.gltf`, two-primitive node and two-root models import, frame, undo/redo, duplicate and pick; six unsupported inputs each give a specific cause with no file or scene change; a repeated import is refused without overwriting; a saved scene with the imports reloads in a new process with no preloading. The independent review found no P0/P1 (a vacuous test and three robustness points, all fixed). Not claimed: the full V-GUI matrix (T004), a third-party model, display scale.

**0020:T003 delivery recovered (2026-10-16):** sole PR#108 reviewed `73609446` MERGED at `071b7b6e` (second parent equals the reviewed head); full run `38888266062` all 11 checks success on the reviewed head (an earlier run `38885200524` on the same head failed msvc-debug and clang-asan, a draft/ready cycle without source change produced the passing run); branch `feature/0020-project-wiring` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T003a branch.

**0020:T002b delivery recovered (2026-10-16):** sole PR#107 reviewed `e6c052b4` MERGED at `ca586656` (second parent equals the reviewed head); full run `38879796524` all 11 checks success on the first attempt; branch `feature/0020-menu-bar` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T003 branch.

**0020:T003 local acceptance (2026-10-16):** the editor opens one project per process (`--project <dir>` or the committed Sandbox; a bad argument/project is a clear error with exit code 2/1 before any window), finds the demo sphere through the catalog, and resolves every scene's mesh references eagerly after the demo build and each load; unresolved ids keep their entities and references, are logged once per id and counted in the Scene panel, and a load never fails for them; a loaded scene no longer gets default cubes. 15 new CPU cases (msvc-debug 340/340, Format 215 files, Tidy 121 files). Live editor runs on temp project copies (validation on, logs inspected): a saved scene reloads with the cube and sphere in a moved project folder with no preloading, a lost sidecar / legacy random cube id / deleted source each give a clear diagnostic and no crash, and a re-save keeps the references. The independent review's dialog-folder finding was fixed and re-verified. Import Mesh... is not present (T003a).

**0020:T002a delivery recovered (2026-10-16):** sole PR#106 reviewed `a391f638` MERGED at `ef913061` (second parent equals the reviewed head); full run `38873934859` all 11 checks success on the reviewed head (an earlier run `38869018447` failed clang-asan at link with "Access is denied" on a runner file lock, unrelated to the change, and its rerun left stale failures that blocked the merge; a draft/ready cycle on the same head produced the passing run); branch `feature/0020-file-dialogs` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T002b branch.

**0020:T002b local acceptance (2026-10-16):** the File (Load Scene..., Save Scene, Save Scene As..., Quit) and Edit (Undo, Redo, Duplicate, Frame Selected) menu bar drives the same operations as the existing shortcuts and buttons; the command layer is ImGui-free with 7 new CPU cases (msvc-debug 325/325, Format 207 files, Tidy clean). Live run of the real editor (validation on, log inspected): every item works, the OS dialogs open from the menu, cancel does nothing, a failed load keeps the editor running, Quit exits cleanly, shortcuts and Hierarchy buttons still work. The independent review found a default-path encoding crash, fixed and re-verified in a non-ASCII working directory. Import Mesh... is not present (T003a).

**0020:T002 delivery recovered (2026-10-16):** sole PR#105 reviewed `dfbfa5c4` MERGED at `b5dd8b8e` (second parent equals the reviewed head); full run `38767456749` all 11 checks success; branch `feature/0020-static-importer` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T002a branch.

**0020:T002a local acceptance (2026-10-16):** `platform::open_file_dialog`/`save_file_dialog` (Win32 Common Item Dialog, no dependency, cancel and failure = `nullopt`, only failures logged) with CPU-tested `usable_filters`/`default_extension`/`leaf_file_name` (5 new cases; msvc-debug 318/318, clang-debug new cases, Format 203 files, Tidy 113 files). A throwaway UI-automation smoke on the real OS surface exercised open and save, cancel by Escape/close, typed paths, default name/extension handling and 25 open+cancel rounds without a crash (the smoke program was removed). The editor does not call the dialogs yet (T002b).

**0019:T005 delivery recovered (2026-10-15):** sole PR#101 reviewed `b1e04361` MERGED at `9ead54ad` (second parent equals the reviewed head); full run `38733768096` all 11 checks success; branch `feature/0019-undo-integration` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this close-out branch.

**0019:T006/T007 delivery recovered (2026-10-15):** sole PR#102 (the human-approved one-time ADR-0015 M17 close-out exception) reviewed `00d0577d` MERGED at `5f29fe1b` (second parent equals the reviewed head); documentary run `38741481615` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests); branch `feature/0019-m17-closeout` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion (T006/T007 `[x]`, M17 COMPLETE, F1901/F1902) is folded on this ordinary 0020:T000 branch.


**0020:T000 delivery recovered (2026-10-15):** sole PR#103 reviewed `f4ab9ea5` MERGED at `da600590` (second parent equals the reviewed head); documentary run `38750620378` change-scope, project-state and quality-gate success with matrix.preset/clang-tidy/clang-format explicitly skipped (not passing tests); branch `feature/0020-assets-architecture` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T001 branch.

**0020:T001 delivery recovered (2026-10-15):** sole PR#104 reviewed `11d204ea` MERGED at `8c8ed79d` (second parent equals the reviewed head); full run `38759388549` all 11 checks success; branch `feature/0020-project-catalog` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed completion is folded on this ordinary 0020:T002 branch.

**0020:T002 local acceptance (2026-10-15):** `import_gltf_mesh` now imports every primitive of the imported nodes' meshes into one `MeshAsset` (sub-mesh table, separate normal/UV attribute buffer) with a node list, 12 specific `ImportError` kinds (CPU validation before any GPU buffer, all-or-nothing upload, lossless UTF-8 paths); `ViewportPanel` and `frame_selection` use `find_sub_mesh`; 36 project-authored CC0 fixture files and 22 new behavioral cases (313/313 on msvc-debug, clang-debug, ASan and UBSan; Format 199 files; Tidy 110 TUs); independent review found and fixed a size_t-wrapping bufferView read and a bare `out_of_range`; editor smoke on the real GPU (validation on, clean exit, cube trio and `sphere.glb` drawn as before). The editor still loads `sphere.glb` by its hardcoded path and has no dialogs/menu/import (0020:T002a-T003a).
**0020:T001 local acceptance (2026-10-15):** `assets::Project`, the derived `AssetCatalog`, `AssetManager::{open_project, resolve, resolve_path, register_builtin_mesh}`, the cube's fixed built-in id and the committed `projects/Sandbox` project (same `sphere.glb` id) are implemented; 22 new behavioral cases (291/291 on msvc-debug, clang-debug, ASan and UBSan; Format 198 files; Tidy 109 TUs); an ASan run found and fixed a clang-cl crash when throwing from inside a catch handler. Editor smoke on the real GPU (validation on, clean exit). The editor does not yet open a project or resolve scene references (0020:T003).
**0020:T000 approved (2026-10-15):** the human's per-area dispositions (two interactive rounds plus the final "Approve ADR-0019 exactly as written") are recorded in the 0020 tasks receipt; [ADR-0019](docs/decisions/ADR-0019-project-assets-static-import.md) is ACCEPTED with amendments in ADR-0001/0009/0010/0011. Documentation only: nothing is implemented, no dependency, RHI, ECS or scene-schema change. The draft's T001-T003 are re-split into T001, T002, T002a, T002b, T003, T003a (T004/T005 unchanged).

**M17 close-out exception (2026-10-15):** the human wrote "Do those both tasks in one pr to close the milestone" for 0019:T006 and T007; recorded as the one-time ADR-0015 M17 close-out amendment (scope: exactly those two tasks on one PR, one documentary CI cycle, one exact-head merge; not a standing policy). T006 ran the complete live V-GUI matrix on the real editor (no defect found, no source change); T007 recorded convergence/DoD and prepared the 0020 bundle.

**0019:T004 delivery recovered (2026-10-15):** sole PR#100 reviewed `b93e5b37` MERGED at `09ef2187` (second parent equals the reviewed head); full run `38728131298` all 11 checks success; branch `feature/0019-undo-history` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this ordinary T005 branch.

**0019:T003 delivery recovered (2026-10-15):** sole PR#99 reviewed `4e22883a` MERGED at `ff9a5d90` (second parent equals the reviewed head); full run `38720618437` all 11 checks success; branch `feature/0019-duplicate-entity` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this ordinary T004 branch.

**0019:T002 delivery recovered (2026-10-15):** sole PR#98 reviewed `d9f8393a` MERGED at `3b2ec817` (second parent equals the reviewed head); full run `38716894838` all 11 checks success; branch `feature/0019-frame-selection` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion was folded on the ordinary T003 branch.

**0019:T001 delivery recovered (2026-10-15):** sole PR#95 reviewed `5ef34df7` MERGED at `c7ebc3d0` (second parent equals the reviewed head); full run `38707293834` all 11 checks success; branch `feature/0019-persistent-names` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment; no release). Observed late completion is folded on this ordinary T002 branch.

**Delivery protocol simplified (2026-10-15):** with the human's delegated approval, ADR-0015 no longer requires an evidence release/archive/receipt; delivery is the MERGED PR on protected main plus a ledger line verified with `gh`. Constitution 1.3.0, AGENTS.md, `/next`, the task template and the toolchain doc carry the change; approvals, acceptance, review, DoD, protected CI and exact-head merge are unchanged. Earlier `evidence-*` releases remain as historical evidence.

**Light-task batching (2026-10-15):** with the human's approval, `/next` may run up to three consecutive light tasks (declared `Weight: light`, or without approval/live-GPU/API-or-architecture gates) in one PR; heavy tasks and approval checkpoints still run alone (ADR-0015 batching amendment; `/next` section 3). `/next` itself was rewritten more compactly with every gate preserved.

**0019:T000 delivery recovered (2026-10-15):** sole PR#94 reviewed `93d16e33` MERGED at
`7e4a58e8`; documentary run `38703080447` change-scope/project-state/quality-gate
success (format/tidy/matrix explicitly skipped, not passing tests) at tested merge
`769315e6`. Published prerelease/nonlatest `evidence-0019-T000` receipt/assets
re-downloaded: GitHub digests and SHA256 `1ea714bf...c439` match, outer + 3 nested ZIP
CRC pass, tag resolves the exact merge, both owned refs absent, clean main at the
merge, no open PR. Observed late completion is folded here on the ordinary T001 branch.

**M16 delivery recovered (2026-10-15):** sole close-out PR#93 reviewed `bd781ac3`
MERGED at `8696fff3`; full run `38598090298` all11 checks/gate accepted at tested
merge `aa369718` (parents base `480501ea` + reviewed head). Published prerelease/
nonlatest `evidence-0018-T007` receipt/assets re-downloaded: GitHub digests and
SHA256 `5fc378b1...a87206` match, outer + 12 nested ZIP CRC pass, native PR/run/
jobs/tag (resolves the exact merge)/cleanup match, remote branch absent (404),
local branch absent, clean main at the merge, no open PR. Observed late completion
(T005-T007 `[x]`, M16 COMPLETE, F1801-F1803, KI-0015 delivery) is reconciled on this
ordinary 0019:T000 branch, not a bookkeeping PR.

**T000 delivery recovered:** PR #86 MERGED at `3837a2a3`, exact reviewed
`62b787c2`; run `38430710026` passes current documentary scope/state/gate.
Engine/analysis/format were explicitly skipped, not passing tests. Published
`evidence-0018-T000` receipt/archive re-downloaded and verified against native
PR/run/jobs/tag, retained tested ancestry, gate/dependencies, cleanup, GitHub
digests, SHA256 and outer/nested ZIP CRC. Both owned refs remain absent; initial
main/index/worktree are clean at the merge with no open PR or other worktree.
Observed late completion is reconciled here on the ordinary T001 branch.

**0018:T003a delivery recovered (2026-10-14):** sole PR#91 reviewed `7b916915`
MERGED at `5334025a`; full run `38582024166` all11 checks/gate accepted at tested
merge `419a5956` (parents base `07d7b870` + reviewed head). Published prerelease/
nonlatest `evidence-0018-T003a` receipt/assets re-downloaded: GitHub digests and
SHA256 match, outer + 12 nested ZIP CRC pass, native PR/run/jobs/gate/scope/tag
(resolves the exact merge)/cleanup match, both owned refs absent, clean main at
the merge, no open PR. Observed late completion is reconciled on this ordinary
T004 branch, not a bookkeeping PR.

**0018:T004 delivery recovered (2026-10-14):** sole PR#92 reviewed `49fa0746`
MERGED at `480501ea`; full run `38591956291` all11 checks/gate accepted at tested
merge `78f2dc49`. Published prerelease/nonlatest `evidence-0018-T004` receipt/
assets re-downloaded: GitHub digests and SHA256 match, outer + 12 nested ZIP CRC
pass, native identities/tag/cleanup match, both owned refs absent, clean main at
the merge. Observed late completion is reconciled on this ordinary close-out
branch. The human accepted T004's display-scale record without exact numbers.

**M16 close-out (2026-10-14):** the human approved a one-time ADR-0015 exception
(one PR for T005-T007). T005: `dock_settings`/`dock_layout` give a fresh install a
docked layout, never replacing an existing ini (3 CTest cases; fresh/customized/
existing live runs; human persist run). T006: live matrix incl. occlusion, camera/
gizmo/popup exclusions, resize, load/delete lifecycle; KI-0015 minimize bug fixed
in the Vulkan backend (recreate deferral, fence reset after acquire, found by
independent review) and editor loop, zero validation lines over repeated
minimize/restore. Human reported "I ran the pass: everything passes"; DPI proof
rests on that attestation (no exact percentages; human logs show no picks). T007:
convergence record, 0019 bundle (DRAFT). msvc-debug 186/186, Format170. Terminal
delivery of T005-T007 is pending the single PR/CI/receipt.

**0017:T007 delivery recovered (2026-10-14):** PR#90 reviewed2b14b509,
MERGED at07d7b870; full run38569639917 all11 checks/gate accepted. Both owned
refs absent and clean main at merge. Published evidence-0017-T007 receipt/assets
re-downloaded; native identities/tag/tested ancestry/cleanup, SHA256/GitHub
digests and outer/12 nested ZIP CRC pass. Retained14 source hashes match;
state49/scope56/link58 and contract review plus native177/174/Tidy88/Format162
proof inspected. Only observed late completion folds into this ordinary task;
no bookkeeping PR or direct main write. Focused local policy is now delivered.

**T003 local acceptance (2026-10-14):** approved bounded capability and sole
caller/FakeDevice cutover pass real validation-enabled GPU240copies/24frames/
three extents with normal teardown, full six-preset177/174/Tidy88/Format162
and both scoped reviews. Source manifest13 and exact native proof are retained
in the owning T003 archive. Actual staging is coherent; zero suitable
noncoherent types are observed, not a claimed noncoherent execution pass.
T003 terminal delivery is verified: sole PR#89 MERGED atae35a075, full
run38562528464 all11 checks pass, both owned refs absent, clean main at merge;
published evidence-0018-T003 receipt/assets/native identities/SHA256/CRC match.
No editor picking/click/layout or new meaningful editor demo is claimed.

**T002 local acceptance recorded (2026-10-14):** original human PASS reports
cover Hierarchy/Inspector number editing, successful-load clearing, failed-load
preservation and delete/recreate. The reported direct gizmo/window-drag conflict
is corrected with Main's existing title-bar-only movement option. The human's
exact follow-up, **"I confirm it is now working."**, accepts the requested
corrected direct gizmo/title-bar check. Both original and corrected full logs
are inspected through normal shutdown with validation=true on RX7900XTX;
only expected missing-file/first-primitive diagnostics occur, no Vulkan warning.
The owned corrected test process exits0 after a normal close request.

All11 compiled source hashes and the exact corrected Debug executable SHA256
match retained native/GUI provenance. All six configure/build/CTest pass177
Debug/ASan/UBSan and174 Release, zero failures/errors/skips; Tidy88/Format162
pass. Current source-vs-task/approved-plan review finds no selection/lifetime/
caller gap; recorded native mouse-frame smoke proves the failure and correction.
Acceptance evidence is in the owning ledger's archives. T002 terminal delivery
is now verified: PR#88 reviewed8e62e9c merged6e5cefa, full run38551236589 all11
jobs accepted; native published receipt/assets/cleanup/tag/digests/CRC pass.
These observed late facts travel on this ordinary T003 branch, not a bookkeeping
PR. No whole-feature closure, picking/layout or new authoring scope is inferred.


**T001 delivery recovered before selection:** PR#87 MERGED at `5ab9363`,
exact reviewed `7d8533d`; run38438333580 documentary scope/state/gate passes.
Published evidence-0018-T001 was freshly re-downloaded and checked against
native PR/run/jobs/tag, retained tested ancestry, gate/dependencies, actual
owned cleanup, GitHub digests/SHA256 and outer/nested ZIP CRC. Both source
refs absent; initial main/index/worktree clean at merge, one worktree/no open
PR. Observed late[x]/checkpoint facts are carried in this ordinary branch.

Accepted T003/T003a decomposition and nine ordered contracts remain intact;
only T003 is selected. Conditional batching requests do not amend ADR-0015's
one-task/one-PR or /next boundary. Future M17-M25 reservations and the
authoring-before-controller queue stay unchanged.

**M15 COMPLETE recovered:** source/CPU/quality/live and final convergence/DoD
were recorded before PR#85; actual current documentary scope/state/gate,
exact reviewed138169d merge987bb325, owned cleanup and published
evidence-0015-T007 receipt/assets/digests/CRC are now independently verified.
Its late[x]/rollup/checkpoint facts are carried in this ordinary0018:T000 PR,
not an extra closure PR or direct main write. Technical physics contract stays.

**0017:T006 delivery recovered (2026-10-13):** PR #83 MERGED at f3b01e82,
reviewed d5709cf; full run38404578817 passes all 11 checks. Published
evidence-0017-T006 receipt/assets were re-downloaded and verified against
native identities, SHA-256, gate, tested ancestry and cleanup. Both owned
branches absent, clean main matched the merge. Observed late completion
records are carried in this ordinary T006 branch, never a bookkeeping PR.

**0015:T005 delivered (2026-10-13):** approved public ECS components
and sample-local generation-aware PhysicsSync implemented without physics->ECS,
Jolt leakage or serialization changes. Independent real-Jolt CPU smoke passes:
root settles0.48m with scale2/3/4 unchanged, moved support settles-0.52m,
deleted support drops box-19.6493m, generation reuse/reset pass. Focused17
sync cases/262 assertions pass; all six final configure/build/CTest pass166
each Debug/ASan/UBSan and163 each Release, zero failures/skips. Tidy85,
Format158/state49/scope56 pass. Strict Clang initializer failure corrected
without suppression; raw failure/new advisory findings retained. Local
commands/JUnit/source/review plus predecessor#79 native delivery proof in
validation-evidence-t005-2026-10-13.zip. PR #80 observed exact final draft
head after synchronization, then Ready run38396708737 passes all11 checks
at tested merge79b7ca0d (native166/163, no failures/skips). Exact-reviewed
1bb0c2d is MERGED at76ed2f4; source remote/local branch absent, clean main
fast-forwarded. Raw11 artifact ZIPs/workflow/head/jobs/gate/scope/native
JUnit/merge/cleanup in ci-evidence-38396708737.zip. Receipt #81 is MERGED
ataf91f68, exact reviewed36c870d; run38398870476 passes current scope/state/
gate at tested mergec2bb810e. Engine checks were NOT APPLICABLE/skipped,
not passing tests. Native receipt state49/scope56 plus three raw artifact
ZIPs/workflow/head/jobs/gate/scope/merge/cleanup in ci-evidence-38398870476.zip.
Receipt remote/local owned branches absent; clean main fast-forwarded.
T005[x]; T006-T008 remain unstarted. Completion bookkeeping versions the
late receipt proof and idle checkpoint; its own future CI/merge/cleanup
is not asserted here. No runnable/GPU demo or milestone closure is claimed.


**0015:T004 is delivered; closure bookkeeping recovered**: real factory/body operations,
two-layer collision, independent worker pools, shared registration leases,
static/velocity-aware kinematic driving and approved fixed-step/clamp policies.
Standalone real CPU smoke passes: box/sphere settle at 0.48/0.23 m within
3 cm of expected 0.5/0.25; moved static support yields box -0.52 m;
sub-tick/no-early-step, latest kinematic target at x=2, invalid delta,
coexisting world teardown/recreation pass. Fourteen [physics] cases pass
506 assertions on MSVC Debug. Final configure/full build/smoke/CTest passes
all six presets: 149 each Debug/ASan/UBSan, 146 each Release, zero failures/
skips. Tidy83 plus consumer, format155/state49/scope56 and tracked readiness
pass. Original environment/file-lock/analysis failures and corrections,
advisory reports and native/JUnit/source proof are retained in the current
sanitized validation-evidence-t004-2026-10-13.zip (119 files, CRC checked).
Earlier archive versions committed at 112ecf9/pushed0796491 included an
overbroad environment dump with PI_TOOL_BRIDGE_TOKEN; sanitizing the current
file does not erase prior Git history or invalidate the credential. Actual
host restart is now verified: PID22368/listener61983 absent; replacement
OMP PID19360/server50424 created after exposure. Per-server random bearer
authority ended with the old host. PR #75 is CLOSED; its local/remote branch
is preserved/quarantined. Sanitized final content transferred from observed
main d4ae321 onto feature/0015-jolt-backend-clean without unsafe ancestry.
Cancelled run38378320406 proof remains historical, not passing acceptance.
Fresh full protected CI run38389162824 passes all11 checks; PR #76 MERGED
at8f7194e with exact reviewed74a93ff. Owned source local/remote branch absent,
clean main fast-forwarded. Raw11 artifacts/native JUnit149/146/gate/scope/
workflow/head/job/log/merge proof retained in ci-evidence-38389162824.zip.
Initial successful38387217692/cancelled draft38387217736 race and blocked
native merge are preserved in ci-evidence-38387217692.zip; final Ready
followed observed completed draft38389130079, not a bypass. Documentary
PR #77 MERGED at67d202e, exact reviewed9b93de7; run38391140145 passes
scope/state/quality-gate at tested merge00b6af79. Engine matrix/Tidy/Format
were NOT APPLICABLE/skipped, not passing tests. Receipt local/remote owned
branches absent; clean main fast-forwarded. Raw three artifacts/native
workflow/head/jobs/log/gate/scope/merge/cleanup proof retained in
ci-evidence-38391140145.zip; publication/security/review diagnostics in
validation-evidence-2026-10-13.zip. T004[x]; T005-T008 unstarted. Completion
bookkeeping PR #78 is MERGED at f51feee, exact reviewed05bf272; its own
run38391742849 passes scope/state/quality-gate at tested mergeff1cc64c.
Native state49/scope56 logs and three raw artifacts are retained in
ci-evidence-38391742849.zip (16 files, CRC pass). Engine matrix/Tidy/Format
were NOT APPLICABLE/skipped, not passing tests. Owned closure local/remote
branches are absent; clean main matches origin/main. This invocation only
publishes that recovery proof and reconciled checkpoint; its own receipt
CI/merge/cleanup is not asserted in advance. No ECS/sync/GPU demo is claimed.

Recovery verified the eight current T004 code/CMake/test hashes against retained
validated source and inspected all six final native JUnit reports (149/146,
zero failures/errors/skips). The current real `[physics]` executable again
passes 14 cases/506 assertions. Bridge lifecycle/authentication proof and this
recovery evidence are retained in security-recovery-t004-2026-10-13.zip.
The new shutdown/replacement proof and repeated real physics smoke pass
are retained in clean-publication-recovery-t004-2026-10-13.zip. No old
credential dump extracted or full local matrix rerun is claimed.

**0015:T003 is delivered**: approved public
BodyHandle/MotionType/BodyDesc/BodyTransform/abstract PhysicsBackend and PUBLIC
include directory, without concrete factory/simulation/ECS changes. Both
independent header consumers compile/link/run on all six presets. Full native
configure/build/CTest passes: 135 each Debug/ASan/UBSan, 132 each Release,
zero failures/skips. Tidy passes 81 TUs plus both consumer TUs; formatting
passes 151 files; state49/scope56 pass. New advisory API advice and the
classifier's original tool-deadline failure are retained, not suppressed.
Local evidence: validation-evidence-t003-2026-10-12.zip in the owning bundle.
PR #72 full current-head run38277590926 passes all 11 checks at reviewed
2c9e34510f5acfa604bf606f03ee87b1b2d21bb2/base e6ad4283, tested merge eef75d45.
Actual CI six configure/build/CTest jobs match the local 135/132 counts;
tidy81/format151/state49/scope56 and full gate pass. Raw 11 artifacts/native
workflow/log/job/head/JUnit/gate/scope proof is retained in
ci-evidence-38277590926.zip (CRC checked), versioned through receipt PR #73.

Source PR #72 is MERGED by etherhum at 06b05cb1 (2026-10-12 19:48:43Z),
reviewed source head unchanged. Receipt PR #73 is MERGED at 97672954
(2026-10-13 08:59:52Z), exact reviewed a9fbd647; run38372908159 passes
scope/state/quality-gate at tested merge 1c60351e. Engine matrix/tidy/format
were explicitly NOT APPLICABLE, not passing tests. Native receipt artifacts/
workflow/head/job/gate/scope/merge proof are retained in
ci-evidence-38372908159.zip; recovery state49/scope56/native commands in
validation-evidence-t003-2026-10-13.zip. Source/receipt remote/local owned
branches are absent; clean main was fast-forwarded. Completion-bookkeeping
PR #74 is MERGED at d4ae321 with run38373464722 scope/state/quality-gate
passing and owned cleanup observed. T004 is now selected; T005-T008 unstarted.

**0015:T003 was selected** from the first incomplete M15 ledger item after
recovering completion-bookkeeping PR #71: MERGED at e6ad4283, reviewed head
45d5e564, run38272002345 scope/state/quality-gate pass; engine/analysis/format
are explicitly not applicable. Its owned local/remote branch is absent.
Initial worktree/index were clean on main; no open PR or competing selected
task was observed. No preceding implementation is repeated.

**0017:T005 is delivered** through instruction PR #69 (95886f6) and evidence
receipt PR #70 (78690d2), both exact-reviewed-head native merges without final
end approval after actual applicable CI. Full run38269422344 at 9ce5218 passes
all 11 checks, including six configure/build/CTest presets and ASan/UBSan.
Documentary run38271504357 at 83b8291 passes scope/state/quality-gate; engine
jobs are explicitly NOT APPLICABLE, not passing tests. Raw native artifacts,
logs, head/job/JUnit/gate/scope/merge proof are versioned in the owning bundle.
Both owned source/receipt remote/local branches are absent; clean main was
fast-forwarded. All approval/acceptance/review/protected-CI/exact-head and
same-task receipt/one-task guards remain binding. Completion bookkeeping
PR #71 is MERGED at e6ad4283 with its own passing lightweight CI and cleanup.

**0015:T002 is delivered** in source PR #67 (eea44eb) and receipt PR #68
(084cb11). Source run38263287906 passes all 11 checks at e52e941;
receipt run38268441158 passes scope/state/gate at 5e732e0, with nonapplicable
engine jobs skipped, not passed. Both exact reviewed heads merged; owned
remote/local source/receipt branches are absent. Raw source and documentary
CI/merge proof are versioned in the 0015 bundle. Physics
T005-T008/ECS sync/demo remain unstarted; T004 is now selected.

**0017:T001-T004 are delivered** under their approved requirements and
observed source/proof delivery in PRs #64/#65. Full run38252478379 at
`b888550` passes all 11 checks; documentation-only run38254757185 at
`a6acbd3` passes scope/state/gate with builds/analysis/format not executed.
Both runner services use NETWORK SERVICE and isolated workspaces; actual
build overlap and both eight-worker caps are retained in the 0017 archives.
Main requires strict Actions-app quality-gate without bypass; source and
evidence-receipt remote/local owned branches are absent. Owning tasks hold
raw proof and timing caveats. Closure bookkeeping PR #66 is MERGED at
d63157b with its own scope/state/quality-gate pass in run38255545431;
nonapplicable engine checks were skipped, and its owned branches are absent.

**0015:T001 is delivered** at `5950629` on feature/0015-physics-foundation,
PR #63 is now MERGED at 6cdcd93 after the new human-authorized exact-head
native delivery, with its remote/local 0015 branches removed. All nine
approval-head checks pass in run 38238044364; final receipt-head checks pass
in run 38241199538. No physics code was added.
Original CI artifacts and local state/49-fixture/67-link evidence are versioned in the
0015 bundle. Later completion/idle receipts do not backdate that CI result.
The human explicitly approved all three scopes on 2026-10-12; T001 owns
the exact receipt and ADR-0013 indexes integration. No physics code started.

Publication reconciliation (2026-10-12): `gh pr view 62` reports MERGED at
10:30:11Z, merge `55b331f0ab362eb6876070f63bb36779383beff9`;
`gh pr checks 62` reports all nine checks passing at head `30eaa73` in run
38233586078. `git ls-remote origin refs/heads/main` confirms the merge hash.
This corrects the prior OPEN/unmerged dashboard, not historical receipts;
no automatic merge or engine implementation was performed.

The human authorized completion of manually checked milestones before M15
on 2026-10-12, accepting the missing historical captures rather than
claiming they were performed. This extends the earlier M5-only waiver to
the M8/M9 historical capture requirements; future verification is unchanged.
For M14 the human explicitly selected **Full workflow manually verified**:
import/render/save/reload, the same mesh, clean Vulkan validation, and
repeated loading with one upload. The owning ledgers retain this human
attestation; no new agent GPU observation or raw session evidence is claimed.

## Delivery boundary

- **M0-M14:** COMPLETE under delivered contracts and explicit current human
  acceptance; missing historical captures are waived, not performed.
- **0005:T017 and 0014:T011/T012:** complete. Native state/49-fixture/
  147-file-format/109-link/fresh-checkout and CI evidence are retained in
  the owning task ledgers. No historical implementation was repeated.
- **M15 /0015:** COMPLETE under all recorded approved source/CPU/quality/live
  acceptance and final convergence plus verified native terminal receipt.
  The new authoring-before-controller priority changes future scheduling only;
  delivered threading, memory, API, collision and fixed-step policies stay.
- **M16 /0018:** COMPLETE: T000-T007 terminal delivery and accepted ADR-0017
  verified; T005-T007 through the one-time ADR-0015 close-out PR#93 and
  evidence-0018-T007. Final convergence/DoD recorded in T007.
- **M17 /0019:** COMPLETE: T000-T007 delivered (ADR-0018 accepted 2026-10-15; names via
  PR#95, frame selection via PR#98, duplicate via PR#99, history core via PR#100, integration via PR#101, live acceptance + convergence via PR#102 under the one-time close-out exception); final convergence/DoD recorded in 0019:T007.
- **M18 /0020:** VALIDATION_PENDING: T000 (ADR-0019 architecture approval) is delivered (PR#103); T001 is delivered (PR#104); T002 is delivered (PR#105); T002a is delivered (PR#106); T002b is delivered (PR#107); T003 is delivered (PR#108); T003a is delivered (PR#109); T004 is delivered (PR#110); T005 (convergence, DoD, M19 bundle) is validated awaiting native delivery on sole PR#111; COMPLETE only after that delivery is folded.
- **M19 /0021:** DRAFT: bundle prepared by 0020:T005 (spec, plan, research, tasks T000-T007), unstarted; T000 needs explicit human architecture approval.
- **MAINT-0017:** COMPLETE from actually delivered T001-T007 contracts and
  verified native evidence releases under ADR-0015. Its policy-only work has
  no engine/GPU demo; guarded merge authority and every actual gate remain.

## Navigation

- `MILESTONES.md` - execution index and historical as-delivered summaries.
- `.specify/specs/0015-physics-foundation/tasks.md` - T001's actual human approval, native validation and PR/CI delivery evidence; pre-M15 historical acceptance remains in the 0005/0008/0009/0014 ledgers and audit evidence in 0016.
- `.specify/specs/0017-ci-task-delivery/tasks.md` - actual CI/runner/protection/native delivery evidence and merge-authority clarification.
- `docs/architecture/overview.md` and `docs/decisions/` - current contracts.
- `docs/known-issues.md` / `docs/technical-debt.md` - persistent constraints.
- `docs/setup/toolchain.md` - environment and executable validation.
- `ROADMAP.md` / `FEATURES.md` - direction and stable implementation catalog.

## Next allowed action

**Only allowed action:** `/next` — verify PR#111 (0020:T005, ADR-0015 2026-10-15 amendments)
and then execute only 0021:T000. No second PR, bookkeeping PR or direct main write.
