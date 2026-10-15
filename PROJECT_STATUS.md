# Aurore Engine - Project Status

Last updated: 2026-10-15

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M17
- Feature: 0019-editor-authoring-essentials
- Task: 0019:T006
- Phase: publication
- Branch: feature/0019-m17-closeout
- Integration base: 9ead54ad5c2f8c84b9125cb01991af04c1fe9c7b
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0019:T006 and T007 are validated together on sole PR#102 (feature/0019-m17-closeout; T006 is the checkpoint-selected first incomplete task) under the human-approved one-time ADR-0015 M17 close-out exception: the next invocation verifies PR#102 with `gh pr view`/`gh run list` and branch-absence checks (no evidence release). If MERGED with a successful run, fold T006/T007 `[x]` with their delivery lines, M17 COMPLETE (F1901/F1902) and the M18 DRAFT bundle readiness on the first 0020 task's ordinary branch and execute only 0020:T000 (research + human architecture approval); if not merged, resume PR#102 Ready/CI/merge/cleanup. Local acceptance (complete V-GUI 1-6 matrix, 269/269, independent convergence review) is in the ledger and `validation-evidence-t006-2026-10-15.zip`. No second PR or bookkeeping PR.

## Current scope

**Scene authoring priority approved (2026-10-13):** the human accepts the
recommended selection/import/lit-editor/materials/browser/skylight/spotlight
order plus authoring essentials, default docking, explicit collision authoring
and persistent reference-scene acceptance before the playable character.
ROADMAP owns priority; MILESTONES owns active/reserved stage mapping;
ADR-0016 records product approval versus unchosen technical design gates.
M16/0018 is COMPLETE (T000-T007 delivered; see below). M17/0019 is VALIDATION_PENDING:
T000-T005 are delivered (ADR-0018 approval, names, frame selection, duplicate, undo/redo core and integration); T006 (live acceptance) and T007 (convergence and the prepared M18 bundle) are validated awaiting delivery on sole PR#102; maintenance 0017 is delivered. The M18 bundle `0020-project-assets-static-import` is prepared as DRAFT and unstarted.

**0019:T005 delivery recovered (2026-10-15):** sole PR#101 reviewed `b1e04361` MERGED at `9ead54ad` (second parent equals the reviewed head); full run `38733768096` all 11 checks success; branch `feature/0019-undo-integration` absent locally and on the remote; no open PR (`gh`/git only, ADR-0015 2026-10-15 amendment). Observed late completion is folded on this close-out branch.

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
- **M17 /0019:** VALIDATION_PENDING: T000-T005 delivered (ADR-0018 accepted 2026-10-15; names via
  PR#95, frame selection via PR#98, duplicate via PR#99, history core via PR#100, integration via PR#101); T006 and T007 validated awaiting native delivery on sole PR#102; COMPLETE only after that delivery is folded.
- **M18 /0020:** DRAFT: bundle prepared by 0019:T007 (spec, plan, research, tasks T000-T005), unstarted; T000 needs explicit human architecture approval.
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

**Only allowed action:** `/next` — verify PR#102 (0019:T006+T007, ADR-0015 2026-10-15 amendments)
and then execute only 0020:T000. No second PR, bookkeeping PR or direct main write.
