# Aurore Engine - Project Status

Last updated: 2026-12-04

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M29
- Feature: 0032-character-camera
- Task: 0032:T005
- Phase: publication
- Branch: feature/0032-converge
- Integration base: 5941b0e3915dc313371a977c98378a8cb64f9033
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0032:T005 is `[v]` in publication through sole PR#195 on feature/0032-converge; verify its Ready/CI `quality-gate`/exact-head merge/cleanup (`scripts/verify_delivery.ps1 -Pr 195`), then fold T005 `[x]`, M29 `COMPLETE` and F3201 `[x]` on the 0033:T000 branch and start 0033:T000 (M30 research and human approval).

**0032:T005 local acceptance (2026-12-04):** M29 convergence recorded (R1-R6 implemented and tested, observed live in T003; T004's live matrix and the gamepad waived by the human, not passed), stale rollups and the Sandbox README corrected, the DRAFT 0033 playable-walking-skeleton bundle prepared as a documentation-only handoff (T000 is its approval gate). M29 closure folds on the 0033:T000 branch after the merge. Evidence in the 0032 ledger; PR#195.

**0032:T004 delivery recovered (2026-12-04):** sole PR#194 reviewed `81d5a34674dbf636e0fcceeb5e5b197147408891` MERGED at `5941b0e3915dc313371a977c98378a8cb64f9033` (second parent equals the reviewed head); workflow `CI` run `47436377167` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 194`). T004 `[x]` folded on the 0032:T005 branch.

**0032:T004 acceptance with a human waiver (2026-12-04):** V-CODE on main `12c0a68` (msvc-debug 922/922, no source change). The T004 editor session (validation on, clean exit) recorded no scenario activity; the human then answered "Waive the scenarios", recorded as a WAIVER (not a pass) of the unexecuted V-GUI matrix (a repeat of 1-4, the wall/corner cases, the paused pick and gizmos through the follow camera, the whole scenario 5 regression). The live evidence is T003's run of follow, look, tunnel, pillar, Pause/Step/Stop; gamepad waived at T000; no measurement. Evidence in the 0032 ledger; PR#194.

**0032:T003 delivery recovered (2026-12-04):** sole PR#193 reviewed `79f553b5b2fe20b8abb6e741abe971744c6e44bd` MERGED at `12c0a681b3783b1b5753ba2848b19f29b993869d` (second parent equals the reviewed head); workflow `CI` run `47434322108` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 193`). T003 `[x]` folded on the 0032:T004 branch.

**0032:T003 local acceptance (2026-12-04):** the Play session runs the follow camera (ADR-0029 sections 4-6): the section 5 tick order (`look`, the camera yaw as the character's reference, the character and physics tick, the follow after the write-back), the views render, place gizmos and pick through the follow camera while Play runs with a character and a camera, the editor orbit state untouched; the course gained the camera, a low-ceiling tunnel and a pillar after its unchanged M28 entities; msvc-debug 922/922 (8 new), Format, Tidy on the changed units, clang-asan/ubsan affected cases 86/86; the human ran V-GUI scenarios 1 and 4 with validation on ("All passed"; the paused pick skipped, left to T004), Main inspected the clean log through exit. Evidence in the 0032 ledger; PR#193.

**0032:T002 delivery recovered (2026-12-04):** sole PR#192 reviewed `9ef72822796f4c4c5432d0640c108a2d57fc8670` MERGED at `f0d6d0b1db20165a65e95a30b87c9497f1b22a4c` (second parent equals the reviewed head); workflow `CI` run `47430361115` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 192`). T002 `[x]` folded on the 0032:T003 branch.

**0032:T002 local acceptance (2026-12-04):** `simulation::CameraSystem` (ADR-0029 sections 2, 3 and 5): the start placement, `look` with its signs, sensitivity and pitch limits, the exact per-tick follow damping, the sphere-cast pull-in and 0.3 s return, the `core::Camera` view, never writing to the scene; msvc-debug 914/914 (12 new real-backend cases with the Play tick order, including forward walking away from the camera and bit-equal recorded runs), Format, Tidy on the changed units, clang-asan/ubsan affected cases 76/76. No editor or GPU path changed. Evidence in the 0032 ledger; PR#192.

**0032:T001a delivery recovered (2026-12-04):** sole PR#191 reviewed `695e104286e468a04fa2b8c5761362f59e01854e` MERGED at `c5b6c79c8414ce22f4ce186919d9b79be3f3e78a` (second parent equals the reviewed head); workflow `CI` run `47427160639` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 191`). T001a `[x]` folded on the 0032:T002 branch.

**0032:T001a local acceptance (2026-12-04):** `ecs::Camera` with ADR-0029 section 1's fields, defaults and ranges, its tolerant `"Camera"` scene entry (ninth registry entry, version 1), the camera eligibility rule (`scene::classify_camera`, `choose_play_camera`), Add Component > Camera and the Inspector's Camera section through the PhysicsEdit history; msvc-debug 902/902 (12 new), Format, Tidy on the changed units, clang-asan/ubsan affected cases 62/62; the human ran the live authoring smoke with validation on (add, edit, undo/redo, ignored-camera message, remove, Play/Stop, save and reopen), Main inspected the clean logs. Evidence in the 0032 ledger; PR#191.

**0032:T001 delivery recovered (2026-12-04):** sole PR#190 reviewed `8d660412669595f2c8f00a6c52ae04c6c26253f8` MERGED at `d3cb34b9c5aa31f2664029150087364400eb4f35` (second parent equals the reviewed head); workflow `CI` run `47420677619` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 190`). T001 `[x]` folded on the 0032:T001a branch.

**0032:T001 local acceptance (2026-12-04):** the Jolt-free `PhysicsBackend::cast_sphere` (ADR-0029 section 3) on Jolt `CastShape` with a closest-hit collector; a start overlap reports distance 0 (convex back faces collide, recorded in ADR-0029 "As built"); msvc-debug 890/890 (9 new real-backend cases), Format, Tidy on the changed units, clang-asan/ubsan physics cases 56/56. No caller yet; no editor or GPU path changed. Evidence in the 0032 ledger; PR#190.

**0032:T000 delivery recovered (2026-12-04):** sole PR#189 reviewed `d24fe6f3854771034edec409fcd283d3c2032f79` MERGED at `33fb512200919c6fe7cf0c0ba751b91f20543ad3` (second parent equals the reviewed head); workflow `CI` run `47417793993` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 189`). T000 `[x]` folded on the 0032:T001 branch.

**0031:T005 delivery recovered and M28 closed (2026-12-04):** sole PR#188 reviewed `aecee37e0a2e254a619cabd0ad323a11c5bdc3c0` MERGED at `998f45c54cc3a532c34d1a7b791aeb583a9ec9e4` (second parent equals the reviewed head); workflow `CI` run `47413827475` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 188`). T005 `[x]`, M28 COMPLETE and F3101 checked, folded on the 0032:T000 branch, which opens the 0032 bundle (was DRAFT).

**0032:T000 local acceptance (2026-12-04):** documentation only. Main re-verified the camera, physics, simulation, input and Play source at main `998f45c` and the installed Jolt 5.6.0 query headers, and read the Unity Cinemachine 3.1 and Jolt references (the Unreal spring-arm page returned no content); the human answered the decision forms and the design is [ADR-0029](docs/decisions/ADR-0029-character-camera.md) (ACCEPTED): a saved `ecs::Camera` component, a per-tick `simulation::CameraSystem`, one Jolt-free `PhysicsBackend::cast_sphere` pulling the camera in, the follow camera rendering in Play with the editor view untouched, `move` relative to the live camera yaw, the extended character course; the gamepad scenarios of T004 are waived by the human. Amendments recorded in ADR-0009/0013/0025/0026/0027/0028. T000 re-split the implementation into T001, T001a, T002, T003. The M27 dated paragraphs moved to `docs/history/project-status-2026.md`. Evidence in the 0032 T000 ledger entry; PR#189.

**0031:T004 delivery recovered (2026-12-04):** sole PR#187 reviewed `a1ada4164b4aa4203f51a32b944a081682b87510` MERGED at `e3b950e685a46423801a219a191066c88c96d45e`; workflow `CI` run `47413058908` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 187`). T004 `[x]` folded on the 0031:T005 branch.

**0031:T005 local acceptance (2026-12-04, PR#188):** M28 convergence recorded (R1-R6 observed live or tested, R7's live part accepted under the human's recorded waiver of the unexecuted scenarios), the DRAFT 0032 character-camera bundle prepared as a documentation-only handoff, V-DOC consistent. M28 closure folds on the 0032:T000 branch after the merge.

**0031:T003 delivery recovered (2026-12-04):** sole PR#186 reviewed `1e4c3b84d23e03c53801d66084dc269a29540f27` MERGED at `b6aa9c16850893757a9a62f92256f265011d671d`; workflow `CI` run `47409103401` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 186`). T003 `[x]` folded on the 0031:T004 branch.

**0031:T003 local acceptance (2026-12-04):** the view's yaw at Play start as the character's reference direction (`editor::reference_yaw_from_view`, `PlaySession::play`), the fixed view and the committed course `projects/Sandbox/Assets/Scenes/character_course.json`; msvc-debug 881/881 (9 new, 7 playing the committed course on the real backend), Format, Tidy on the changed units; the human drove live V-GUI 1 and 4 on the course with keyboard and gamepad (validation on), Main inspected the clean log (two identified light warnings). Evidence in the 0031 ledger; PR#186.

**0031:T002a delivery recovered (2026-12-04):** sole PR#184 reviewed `56b94f0bd3b5d957928539616c06e3aa438802be` MERGED at `cd51966dfb51d3baf2c0f945bdca30633a9cf33e` (second parent equals the reviewed head); workflow `CI` run `47384653454` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 184`). T002a `[x]` folded on the 0031:T003 branch.

**0031:T002a local acceptance (2026-12-04):** Add Component > Character Controller, the Inspector section with clamped widgets through the physics history entry (`PhysicsState` carries the CharacterController), the "why Play does not use it" message, the upright capsule outline and one ImGui ID scope per Inspector section (review fix); msvc-debug 872/872 (7 new), Format, Tidy on the changed units; the human ran the live authoring smoke on the build with validation on (add, edit, undo/redo, Remove, a second character, a collider radius beside the character's), Main inspected the clean log. Evidence in the 0031 ledger; PR#184.

**0031:T002 delivery recovered (2026-12-04):** sole PR#183 reviewed `4d5716aa0bbc5d6562836d5e67b3155a62efce58` MERGED at `8b133b830446ab804ba56df43b5415eef299facc` (second parent equals the reviewed head); workflow `CI` run `47365986584` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 183`). T002 `[x]` folded on the 0031:T002a branch.

**0031:T002 local acceptance (2026-12-04):** `ecs::CharacterController` with its optional scene entry (version 1, tolerant), the character and body-skip eligibility rules, `simulation::CharacterSystem` (ADR-0028 section 5 rules from the tick snapshot, one root character per Play, edits during Play, write-back) and the Play session's calls; msvc-debug 865/865 (17 new), Format, Tidy on the changed units, clang-asan/ubsan 167/167 on the affected cases; a live editor smoke with validation on (fall and land, W walks 5 m, Space jumps, Pause/Step, Stop restores, clean log); independent review applied. ADR-0028 "As built" records a measured backend margin: a nonzero step height climbs edges up to about 0.1 m above it. Evidence in the 0031 ledger; PR#183.

**0031:T001 delivery recovered (2026-12-04):** sole PR#182 reviewed `fbd81b40e2b258b0dde9e325048d1d192f998acd` MERGED at `d5214d174d88bb78568b9c0774d926c5967f380b` (second parent equals the reviewed head); workflow `CI` run `47324848735` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 182`). T001 `[x]` folded on the 0031:T002 branch.

**0031:T001 local acceptance (2026-12-04):** the Jolt-free character surface (`character.hpp`, five `PhysicsBackend` calls, the human-approved `kGravityMetersPerSecondSquared`) implemented with Jolt `CharacterVirtual`; 9 behavioural tests on the real backend; msvc-debug 848/848, Format, Tidy on the changed units, clang-asan/ubsan physics and character cases 61/61, `physics_demo` smoke clean; independent review findings fixed; ADR-0028 "As built" records that a light body dropped on the character rests on it and a heavier one sinks through. Evidence in the 0031 ledger; PR#182.

**0031:T000 delivery recovered (2026-12-04):** sole PR#181 reviewed `4c5648212c0964056f65a1f78c66ea6786cc1aa2` MERGED at `ca94d91056b08a435521e0ebe8fb98f6fb143717` (second parent equals the reviewed head); workflow `CI` run `47320950688` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 181`). T000 `[x]` folded on the 0031:T001 branch.

**0031:T000 local acceptance (2026-12-04):** the human approved the four decision forms (mechanism "Virtual char (Recommended)", authoring "Saved, fields (Recommended)", direction "View at Play start (Recommended)", demo course "Committed scene (Recommended)"), recorded as ADR-0028 (ACCEPTED) with dated amendments to ADR-0009/0013/0025/0026/0027; the research record cites the installed Jolt 5.6.0 headers and the Jolt and Unity references; T002 re-split into T002 and T002a; M27 folded COMPLETE. Documentation only; V-DOC passed. PR#181.


Older dated paragraphs (2026-10-06 to 2026-12-04, through M26) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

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

**Only allowed action:** `/next` — deliver 0032:T005 through its single PR; only after verified delivery fold T005 `[x]`, M29 `COMPLETE` and F3201 `[x]` on the 0033:T000 branch and select 0033:T000 (the M30 research and human approval gate; ADR-0015 2026-10-15 amendments).
