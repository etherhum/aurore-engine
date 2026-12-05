# Aurore Engine - Project Status

Last updated: 2026-12-05

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M31
- Feature: 0034-character-polish
- Task: 0034:T005
- Phase: publication
- Branch: feature/0034-character-convergence
- Integration base: 934e66e35311ed10693ded0a6b2a448147d2ab49
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0034:T005 is `[v]` (the M31 convergence and the M32 handoff after the human chose the nature and atmosphere block, ADR-0032) in its sole PR#208 on feature/0034-character-convergence; finish its publication (Ready, current-head CI, exact-head merge, cleanup), then fold T005 `[x]` and M31 COMPLETE on the 0035:T000 branch.

**0034:T004 delivery recovered (2026-12-05):** sole PR#207 reviewed `c762351dca5552d0ec5456275a7a78634f4d7e62` MERGED at `934e66e35311ed10693ded0a6b2a448147d2ab49` (second parent equals the reviewed head); workflow `CI` run `47555574985` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 207`). T004 `[x]` folded on the 0034:T005 branch.

**0034:T005 local acceptance (2026-12-05):** M31 convergence recorded (R1-R6 against code, spec, plan, tasks and ADR-0031; DoD as applicable; the smooth turning, mouse look and orbit rest on the human's T004 observation, the gamepad on the T000 waiver), ADR-0031 "As built"; the human's next goal, a realistic nature and atmosphere scene, recorded as [ADR-0032](docs/decisions/ADR-0032-nature-atmosphere-priority.md) ("Sky first, clouds 5th (Recommended)", "Merge M25, defer M23 (Recommended)": M32 sky and sun, M33 fog, M34 terrain, M35 vegetation, M36 clouds, M37 particles, M25 the nature reference scene); the DRAFT 0035-physical-sky bundle (M32 DRAFT in the index); the M30 dated paragraphs archived to `docs/history/project-status-2026.md`. Sole PR [#208](https://github.com/etherhum/aurore-engine/pull/208).

**0034:T002 delivery recovered (2026-12-05):** sole PR#205 reviewed `40ededbe6bdc1d7fb344190ff82e9253b0d33c77` MERGED at `55b6695403c92092d12e99fd83b636d7f6e29133` (second parent equals the reviewed head); workflow `CI` run `47525337337` success including `quality-gate` (full matrix); branch cleaned up (`scripts/verify_delivery.ps1 -Pr 205`). T002 `[x]` folded on the 0034:T003 branch.

**0034:T004 local acceptance (2026-12-05):** the real-editor V-GUI matrix on the starter scene with validation on, keyboard and mouse (the body in edit mode; in Play it turns toward each walking direction, keeps its facing at rest and in the air, walls stop it, the follow camera is not pulled in by the body; Pause/Step/Stop with the scene saved after Stop equal to the loaded file) and the editor regression (pick, frame, gizmo, undo/redo, create, import, save/load, minimize/restore, resize, Input panel, the character course), clean logs through exit. Smooth turning, mouse look and orbit: the human's observation ("everything works"); gamepad waived at T000. Sole PR [#207](https://github.com/etherhum/aurore-engine/pull/207).

**0034:T003 delivery recovered (2026-12-05):** sole PR#206 reviewed `65b04a243251f6adb5bd1e18f13d8ff73a7db8d7` MERGED at `01a184127ee9eb7f60d2b1b494ad1a1a6d5ed223` (second parent equals the reviewed head); workflow `CI` run `47553367064` success including `quality-gate` (full matrix); branch cleaned up (`scripts/verify_delivery.ps1 -Pr 206`). T003 `[x]` folded on the 0034:T004 branch.

**0034:T003 local acceptance (2026-12-05):** no editor source change (ADR-0031 section 5); two new starter-scene Play cases in `tests/test_editor_display_world.cpp` (the body turns with its root through `DisplayWorld`, Pause/Step keep the tick yaw, Stop restores the root and body bit for bit; the body never changes the follow camera's boom); msvc-debug 945/945, Format; a live smoke with validation on (RX 7900 XTX) loaded the starter scene, walked the character right and back in Play with the body and visor turning toward the walk and kept at rest, stopped with the scene restored and exited cleanly with no validation message. Sole PR [#206](https://github.com/etherhum/aurore-engine/pull/206).

**0034:T002 local acceptance (2026-12-05):** `CharacterSystem` turns the character root to face the tick's move direction (`character_facing`, a pure yaw, 720 deg/s = 12 degrees per tick, shorter arc, kept without input; ADR-0031 sections 3-4); four new `[character][facing]` cases on the real backend (the rule, walking/rest/air/wall, an authored tilt kept until input with bit-equal feet, the display poses blending the yaw) and the determinism case now compares the rotation; msvc-debug 943/943, clang-asan and clang-ubsan 55/55 affected cases, Tidy (changed units) and Format passed. No editor change; the live smoke is T003's. Sole PR [#205](https://github.com/etherhum/aurore-engine/pull/205).

**0034:T001 delivery recovered (2026-12-05):** sole PR#204 reviewed `f4f6969216b78297c683b53202df7bb0df466296` MERGED at `7f0edd70b28fc191bf89188813987c47dab7650d` (second parent equals the reviewed head); workflow `CI` run `47524202691` success including `quality-gate` (full matrix); branch cleaned up (`scripts/verify_delivery.ps1 -Pr 204`). T001 `[x]` folded on the 0034:T002 branch.

**0034:T001 local acceptance (2026-12-05):** the starter scene's `Player` has ADR-0031's blocky body (torso, head and the Steel visor on the head's -Z face, built-in cubes, children, no collider) written by `[starter-generate]` and committed; two new starter cases (inside the capsule's bounding cylinder with the visor in front; save/load); msvc-debug 939/939, Format; a live smoke with validation on (RX 7900 XTX) loaded the scene with 0 unresolved meshes, showed the body and, turned 180 degrees, the visor, and exited cleanly with no validation message. ADR-0031 section 1 clarified (bounding cylinder). Sole PR [#204](https://github.com/etherhum/aurore-engine/pull/204).

**0034:T000 delivery recovered (2026-12-05):** sole PR#203 reviewed `c370b65e522ebf38502a9ab6b08891f2844b033e` MERGED at `c42b85c03f897ed2c46b97754559e709b80e8c34` (second parent equals the reviewed head); workflow `CI` run `47523073885` success including `quality-gate`; branch cleaned up (`scripts/verify_delivery.ps1 -Pr 203`). T000 `[x]` folded on the 0034:T001 branch.

**0034:T000 local acceptance (2026-12-05):** documentation only. Main re-verified the character, camera, display-pose, editor draw, built-in asset, `DemoColor` and importer paths at main `53ba575` and read the CC0 character sources (every CC0 humanoid found is rigged; the importer refuses skins); the human answered the decision forms and the design is [ADR-0031](docs/decisions/ADR-0031-character-body-facing.md) (ACCEPTED, amends ADR-0028 section 3): a blocky body of three built-in cubes as children of the starter scene's player with the visor in the Sandbox Steel material, `CharacterSystem` turning the root's yaw toward the move direction at a constant 720°/s, picking/gizmos/camera unchanged, keyboard and mouse only for T004, no measurement; T001-T004 re-scoped. V-DOC consistent and ready. Sole PR [#203](https://github.com/etherhum/aurore-engine/pull/203).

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
ADR-0032 (2026-12-05) places the nature and atmosphere block after M31: M32
physical sky and sun (0035), M33 fog, M34 terrain, M35 vegetation, M36 clouds,
M37 particles, then M25 as the nature reference-scene capstone; M23 stays
deferred until after the block.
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

**Only allowed action:** `/next` — finish 0034:T005's publication through PR#208 (Ready, current-head CI, exact-head merge, cleanup); only after its verified delivery fold T005 `[x]` and M31 COMPLETE (F3401 checked) on the 0035:T000 branch and select 0035:T000, the physical sky research and human approval gate (ADR-0015 2026-10-15 amendments).
