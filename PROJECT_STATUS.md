# Aurore Engine - Project Status

Last updated: 2026-12-05

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M30
- Feature: 0033-playable-walking-skeleton
- Task: 0033:T005
- Phase: publication
- Branch: feature/0033-converge
- Integration base: 047c7111e6ee36fa942f29be5eb909f5d082e675
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0033:T005 is `[v]` (M30 converged; the human chose M31 next on 2026-12-05) in sole draft PR#202 on feature/0033-converge; finish its publication (observe the draft head, Ready, current-head CI, exact-head merge, cleanup), then fold T005 `[x]` and M30 COMPLETE on the 0034:T000 branch.

**0033:T005 local acceptance (2026-12-05):** M30 convergence recorded (R1-R7 against code, spec, plan, tasks and ADR-0030; DoD as applicable; the smoothness, crate push and orbit rest on the human's T004 observation, the gamepad on the T000 waiver), ADR-0030 "As built", the human's next-stage choice "M31 character (Recommended)" and the DRAFT 0034-character-polish bundle (M31 DRAFT in the index); the M29 dated paragraphs archived to `docs/history/project-status-2026.md`. V-DOC: `verify_project_state.ps1 -CheckTracked -Json` consistent and ready. Sole PR [#202](https://github.com/etherhum/aurore-engine/pull/202).

**0033:T004 delivery recovered (2026-12-05):** sole PR#201 reviewed `26d22cc101e25705338f8329dbd4738e7b82101f` MERGED at `047c7111e6ee36fa942f29be5eb909f5d082e675` (second parent equals the reviewed head); workflow `CI` run `47520068932` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 201`). T004 `[x]` folded on the 0033:T005 branch.

**0033:T004 local acceptance (2026-12-05):** the real-editor V-GUI matrix on the starter scene with validation on, keyboard and mouse (load with the sky and textured props; Play walk, turn, jump, the stair onto the platform, walls and corners holding the character and the camera; a paused pick and gizmo drag through the follow camera, Step, Stop restoring the scene exactly) and the editor regression (pick, frame, gizmo, undo/redo, authoring, import, save/load, resize, minimize/restore, Input panel, the character course), clean log through exit. Smooth motion, the crate push and orbit: the human's observation ("All smooth, orbit OK", recorded as their observation); gamepad waived at T000. Evidence in the 0033 ledger; PR#201.

**0033:T003 delivery recovered (2026-12-05):** sole PR#200 reviewed `b22e93d7821d2769211f70518c695a0691799e2d` MERGED at `8f33fc807a99f1e8f2209ecb915868b401f2c3e3` (second parent equals the reviewed head); workflow `CI` run `47518414286` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 200`). T003 `[x]` folded on the 0033:T004 branch.

**0033:T003 local acceptance (2026-12-05):** Play draws through the interpolated poses (ADR-0030 section 5): the ImGui-free `editor::DisplayWorld` recomposes the blended moved roots and their children for the draw list, and the views render through the blended follow camera; the registry keeps the tick state for picking, gizmos, framing, lights and collider outlines; msvc-debug 937/937 (3 new cases, one on the starter scene), Format, Tidy on the changed units; a live smoke with validation on (Load the starter scene, Play, walk, jump, capture, Pause, paused pick through the follow camera, Step, Stop) with a clean log. Visual smoothness not observed by Main; deferred by the human to T004. Evidence in the 0033 ledger; PR#200.

**0033:T002 delivery recovered (2026-12-05):** sole PR#199 reviewed `ceabcba484e2d54cf62d598072f4c77c7f1a98d1` MERGED at `918903b7b35ebc3c93b9950976ef4bc8dee23f62` (second parent equals the reviewed head); workflow `CI` run `47516851363` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 199`). T002 `[x]` folded on the 0033:T003 branch.

**0033:T002 local acceptance (2026-12-05):** Play interpolation in the simulation (ADR-0030 section 5): `TickClock::remainder_fraction()`, `CameraPose` and `CameraSystem::view(aspect, pose)`, the runtime-only `simulation::DisplayPoses` (the character, dynamic bodies and follow camera between their last two tick states; snaps on appearance and edits; never written to the registry), fed by every Play tick, with `PlaySession::display_alpha()` (1 while paused and after Step), `display_transform()` and `display_follow_camera()` for T003; msvc-debug 934/934 (5 new cases: exact blends, snaps, the paused and Step rules, bit-equal tick state with and without the record, all on the real backend), Format, Tidy on the changed units, clang-asan/ubsan affected cases 104/104. Evidence in the 0033 ledger; PR#199.

**0033:T001a delivery recovered (2026-12-05):** sole PR#198 reviewed `3f38c8be292a38c58ceb0b495447da1618c6e6a4` MERGED at `670bf2fdb99e25e3a8ef7559a0429eb0f2179224` (second parent equals the reviewed head); workflow `CI` run `47515411786` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 198`). T001a `[x]` folded on the 0033:T002 branch.

**0033:T001 delivery recovered (2026-12-05):** sole PR#197 reviewed `60ea29f714637d19a24b8b0c408b5cbf5a50c732` MERGED at `d186783e563038f17ecb335860330125ab987b31` (second parent equals the reviewed head); workflow `CI` run `47443519827` success; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 197`). T001 `[x]` folded on the 0033:T001a branch.

**0033:T001a local acceptance (2026-12-05):** the generated `Assets/Scenes/starter_scene.json` (ADR-0030 section 1: walled courtyard under the Kloppenheim sky, a 2 m platform by stair and ramp, an arch, rock blocks, the four props with three pushable crates, the `sphere.glb` sphere, the NormalTangentTest plaque, one player and one follow camera; 28 bodies) written by the hidden `[starter-generate]` case of `tests/test_starter_scene.cpp`, reproducible byte for byte; the plaque's missing material added with the human's approval ("Add its material (Recommended)"); msvc-debug 929/929 (6 new cases, the stair, ramp, corners, barrier and a pushed crate on the real backend), Format; a live editor check with validation on, driven by Main through computer use, loaded the scene (8 materials, 0 unresolved, the sky built), showed it lit in the Renderer view, clean log through exit. Evidence in the 0033 ledger; PR#198.

**0033:T000 delivery recovered (2026-12-04):** sole PR#196 reviewed `07dd2699147a0e60ba58073ea00dc34d7a72657f` MERGED at `be821f481bfabd75cf4da9e1d12f2efd1f296db4` (second parent equals the reviewed head); workflow `CI` run `47441940472` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 196`). T000 `[x]` folded on the 0033:T001 branch.

**0033:T001 local acceptance (2026-12-05):** the four Poly Haven CC0 props (`wooden_crate_02`, `Barrel_01`, `concrete_road_barrier`, `painted_wooden_bench`; 20 files, 8,669,593 bytes, each download approved by the human and MD5-checked) committed under `projects/Sandbox/Assets/Props/` with sidecars, one material each (`arm` packed into occlusion/roughness/metallic) and their licence records; msvc-debug 923/923 (1 new props case), Format; a live editor smoke with validation on, driven by Main through computer use, placed the barrel and the two-node crate and showed them textured in the Renderer view, clean log through exit. Evidence in the 0033 ledger; PR#197.

**0033:T000 local acceptance (2026-12-04):** documentation only. Main re-verified the course, scene environment, editor startup and File > Load, the geometry-only importer (KI-0011) and the tick/camera/world-transform path at main `52599a7`, and read the Poly Haven public API for CC0 prop candidates; the human answered the decision forms and the design is [ADR-0030](docs/decisions/ADR-0030-playable-walking-skeleton.md) (ACCEPTED): a generated `starter_scene.json` with the sky, four committed Poly Haven CC0 props (about 8.3 MB) and the two existing imported meshes, static colliders plus pushable crates, File > Load only, render interpolation of everything that moves in Play (moved from M31, spec R7; amendments to ADR-0024/0026/0029), keyboard and mouse only for T004 (gamepad waived). T000 re-split the implementation into T001, T001a, T002, T003. Evidence in the 0033 T000 ledger entry; PR#196.

Older dated paragraphs (2026-10-06 to 2026-12-04, through M28) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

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

**Only allowed action:** `/next` — finish 0033:T005's publication through PR#202 (Ready, current-head CI, exact-head merge, cleanup); only after its verified delivery fold T005 `[x]` and M30 COMPLETE on the 0034:T000 branch and select 0034:T000 (ADR-0015 2026-10-15 amendments).
