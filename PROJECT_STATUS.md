# Aurore Engine - Project Status

Last updated: 2026-12-04

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M26
- Feature: 0029-editor-play-stop
- Task: 0029:T005
- Phase: publication
- Branch: feature/0029-m26-convergence
- Integration base: 759945889277006495f550ca6f42ac7d17bff560
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0029:T005 (the M26 convergence review, the DoD record, the human demo and the documentation-only M27 handoff: the 0030 input-actions bundle) is validated on PR#173 (branch feature/0029-m26-convergence). If that PR is MERGED at its reviewed head with a successful current-head run including `quality-gate`, the next invocation verifies it with `scripts/verify_delivery.ps1`, folds T005 `[x]`, M26 COMPLETE (F2901 checked) and its delivery line on the 0030:T000 branch and executes only 0030:T000 (research and the human architecture approval of the input-actions design); if not merged, resume that PR's Ready/CI/merge/cleanup and stop.

**0029:T005 local acceptance (2026-12-04):** M26 is converged (the T005 evidence in the ledger, ADR-0026 "Convergence notes"): R1-R8 map to code, tests (799/799 on msvc-debug) and the T004 live record; no stale caller or scaffold (the architecture overview's stale link to the removed sample synchronization was fixed); the DoD is recorded; TD-0007 notes the per-session Play line as the first committed editor timing record. The handoff prepared one DRAFT bundle as documentation only: `.specify/specs/0030-input-actions/` (M27, spec R1-R8, plan, research, tasks T000-T005; T000 is a research and human architecture approval gate, nothing approved). The M24-era dated paragraphs moved to `docs/history/project-status-2026.md` (the dashboard had passed 20 KB).

**0029:T004 delivery recovered (2026-12-04):** sole PR#172 reviewed `0c4a92de727a07fee4b8bd2c8c52c398960acb07` MERGED at `759945889277006495f550ca6f42ac7d17bff560` (second parent equals the reviewed head); workflow `CI` run `47223793779` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 172`). The first Ready run `47222767281` had failed clang-tidy (`bugprone-integer-division` in the new full-world test; fixed before merge, recorded in the T004 evidence). T004 `[x]` folded on the 0029:T005 branch.

**0029:T004 local acceptance (2026-12-03):** the complete V-GUI 1-6 matrix on the RX 7900 XTX with validation on. It found a crash at the approved 1024-body maximum (Jolt's body-pair and contact buffers equal to the body count; a Jolt assertion in Debug). The human approved raising them in T004 (65536 pairs, 10240 contacts, about +9.5 MB per backend measured; ADR-0013 note; new full-world test). On the corrected build: three identical Play/Stop cycles with a byte-identical save, also after a relaunch; every Play refusal with its reason; Play edits discarded at Stop; the eligibility reasons; 1025 refused and 1024 playing; the M16-M24 regression on both tabs (orbit confirmed by the human) and the physics sample; the per-session measurement lines. msvc-debug 799/799, Format clean, clean logs. Evidence in the 0029 T004 ledger entry; PR#172.

**0029:T003 delivery recovered (2026-12-03):** sole PR#171 reviewed `1d77bfc5ae41bba016b44ab41257194144459eaa` MERGED at `0a164e03da1707464527f304bea9345d8fbc0f4f` (second parent equals the reviewed head); workflow `CI` run `47181942839` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 171`). T003 `[x]` folded on the 0029:T004 branch.

**0029:T003 local acceptance (2026-12-03):** Play menu and Play/Pause/Step/Stop controls on the main menu bar, Ctrl+P toggling Play/Stop, Escape stopping Play (closing only in edit mode), the green/amber border and "PLAYING"/"PAUSED" label on both views and the bar, and the Scene panel line for Play start, Stop, refusals and failures; the command layer is ImGui-free and tested against a real `PlaySession`. msvc-debug 798/798, Format clean, Tidy on the changed paths passed; live V-GUI scenario 1 on the RX 7900 XTX with validation on: three identical Play/Stop cycles, a byte-identical save afterwards, clean log (an ImGui ID clash found in the first live run was fixed and the run repeated). Evidence in the 0029 T003 ledger entry; PR#171.

**0029:T002a delivery recovered (2026-12-03):** sole PR#170 reviewed `c442650e75d81191e942422ae4a6fa11926d6fff` MERGED at `e323b56a66880ef3999f0f8bcee15d947f67cc3e` (second parent equals the reviewed head); workflow `CI` run `47179141884` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 170`). T002a `[x]` folded on the 0029:T003 branch.

**0029:T002a local acceptance (2026-12-03):** the Play `EditHistory` owned by `PlaySession` (created at Play, destroyed at Stop after the backend); every editor authoring path records into the active history, so Play edits and their undo/redo stay on the copy and are discarded at Stop; Save, Load, Import Mesh/Environment refused while playing ("Stop Play first", no dialog) and material asset editing disabled with "Stop Play to edit materials" (assignment allowed). 3 new behavioural cases; msvc-debug 796/796, Format clean, Tidy on the changed paths passed, editor smoke with validation on clean. Evidence in the 0029 T002a ledger entry; PR#170.

**0029:T002 delivery recovered (2026-12-03):** sole PR#169 reviewed `ef9b9532da49e0c7e4d6825c2f52b77685b9918c` MERGED at `21a4fc909e7452a2f88f35759e4af494e85f7dfc` (second parent equals the reviewed head); workflow `CI` run `47176058909` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 169`). T002 `[x]` folded on the 0029:T002a branch.

**0029:T002 local acceptance (2026-12-03):** the ImGui-free `PlaySession` (`editor/play_session.*`, ADR-0026 sections 2, 4, 6, 7, 8): runtime copy of every root subtree and the environment, the authored `Scene` object parked and swapped back at Stop (sync, backend, runtime scene destroyed in order), selection translated both ways, Pause and one-tick Step, Play refused above 1024 bodies, stop-and-restore on a backend failure, one log line per session; the editor owns and steps a session and stops it before exit (no controls until T003). 9 new behavioural cases; msvc-debug 793/793, clang-asan 30/30 on the Play and sync cases, Tidy on the changed paths and Format clean, editor smoke with validation on clean. Evidence in the 0029 T002 ledger entry; PR#169.

**0029:T001 delivery recovered (2026-12-03):** sole PR#168 reviewed `5c43af1b206be84bc7f7df6062da4dd3cfe835a9` MERGED at `47e786a51db5989e2240c3dbeb27845f1f1665a6` (second parent equals the reviewed head); workflow `CI` run `47172187957` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 168`). T001 `[x]` folded on the 0029:T002 branch. The first Ready run `47169687248` had failed clang-tidy (fixed before merge, recorded in the T001 evidence).

**0029:T001 local acceptance (2026-12-03):** `PhysicsSync` moved unchanged in behaviour to the new `aurore_simulation` module (`engine/simulation`, links ecs, scene, physics only; ADR-0026 section 1), used by the physics sample and the tests; two new behavioural tests (bit-for-bit determinism, body capacity with no leak and recovery). msvc-debug 784/784, clang-asan PhysicsSync 21/21, Format clean, physics_demo smoke on the RX 7900 XTX with validation on (boxes settled, clean exit). Evidence in the 0029 T001 ledger entry; PR#168.

**0029:T000 delivery recovered (2026-12-03):** sole PR#167 reviewed `716bcb3cbbf12cb300cb30c0fa8a7af125fe9b5d` MERGED at `af54b9710b4e472076d6d84a5e82a59567d59d52` (second parent equals the reviewed head); workflow `CI` run `47167428201` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 167`). T000 `[x]` folded on the 0029:T001 branch.

**0029:T000 local acceptance (2026-12-03):** documentation only. Main re-verified the source (main `0838719`) and read the Unity 6.6, Unreal Engine 5, Godot 4 and Jolt references (research.md "T000 research record"); the human answered two decision forms (exact answers in the T000 receipt) and [ADR-0026](docs/decisions/ADR-0026-editor-play-stop.md) is ACCEPTED: a new `aurore_simulation` module owns the moved `PhysicsSync`; Play copies the scene and Stop swaps the untouched authored scene back; edits are allowed on the copy and discarded at Stop (separate Play history), Save/Load/Import and material asset editing are refused while playing; Play/Pause/Step/Stop, Ctrl+P, Escape stops Play; Play refused above 1024 bodies; one timing log line per session. The implementation is re-split into T001, T002, T002a and T003. No code changed; validation is V-DOC.

Older dated paragraphs (2026-10-06 to 2026-12-03, through M24) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).


## Current scope

**Scene authoring priority approved (2026-10-13):** the human accepts the
recommended selection/import/lit-editor/materials/browser/skylight/spotlight
order plus authoring essentials, default docking, explicit collision authoring
and persistent reference-scene acceptance before the playable character.
ROADMAP owns priority; MILESTONES owns active/reserved stage mapping;
ADR-0016 records product approval versus unchosen technical design gates.
ADR-0024 (2026-12-03) amends the order after M22: the playable-character block
(M24, M26-M30, then M31) now precedes spotlights (M23) and the reference-scene
capstone (M25), which are deferred, not cancelled.
M16/0018, M17/0019 and M18/0020 are COMPLETE (see below). M19/0021 is VALIDATION_PENDING: T000 (ADR-0020 approval), T001 (additive RHI calls), T001a (scene renderer, `lighting_demo` migration, frame-in-flight fix), T002 (the editor's Viewport and Renderer tabs), T003 (the `ecs::Light` component and its scene persistence) and T004 (editor light authoring) are delivered (PR#112, PR#114, PR#115, PR#116, PR#117, PR#118) and T005 (the sun's shadows in the Renderer tab) is delivered (PR#119) and T006 (the live acceptance) is delivered (PR#120); T007 (convergence, DoD and the prepared M20 bundle) is the selected task, validated on PR#121. M19 is COMPLETE once that delivery is folded. Maintenance 0017 is delivered.

Older dated paragraphs (2026-10-06 to 2026-12-01) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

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
- **M18 /0020:** COMPLETE: T000-T005 delivered (ADR-0019 accepted 2026-10-15; PR#103-PR#111, T005 reviewed 71f9d6ec merged af7aabd2); final convergence/DoD recorded in 0020:T005.
- **M19 /0021:** IN_PROGRESS: bundle prepared by 0020:T005 (spec, plan, research, tasks T000, T001, T001a, T002-T007); T000 (ADR-0020 approved 2026-10-16) is COMPLETE (PR#112); T001 (additive RHI) is COMPLETE (PR#114); T001a (scene renderer and the frame-in-flight fix) is COMPLETE (PR#115); T002 (editor Viewport and Renderer tabs on the scene renderer) is COMPLETE (PR#116); T003 (`ecs::Light` and its scene persistence) is COMPLETE (PR#117); T004 (editor light authoring and the `LightData` shader padding fix) is COMPLETE (PR#118); T005 (the sun's shadows in the Renderer tab and the `ShadowCascadeData` shader padding fix) is COMPLETE (PR#119); T006 (live lit-scene and persistence acceptance and the approved measurements) is COMPLETE (PR#120); T007 (convergence, DoD and the prepared 0022 bundle) is validated awaiting native delivery on PR#121; M19 closes when that delivery is folded and M20 / 0022 (DRAFT, T000 research and human approval first) is next.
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

**Only allowed action:** `/next` — verify the PR that carries 0029:T005 (PR#173, ADR-0015 2026-10-15 amendments), fold its delivery line and M26's closure, then execute only 0030:T000 (input-actions research and human architecture approval). Spotlights (0025) are deferred until after M30. No second PR, bookkeeping PR or direct main write.
