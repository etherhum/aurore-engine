# Aurore Engine - Project Status

Last updated: 2026-12-07

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M33
- Feature: 0036-volumetric-fog
- Task: 0036:T005
- Phase: publication
- Branch: feature/0036-m33-convergence
- Integration base: 77c7a34ecec812eda1a7adfd76e6ca77c9e237b7
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0036:T005 (M33 convergence and the M34 terrain bundle) is validated `[v]` and in publication through its sole PR #228 on feature/0036-m33-convergence; resume Ready, current-head CI, the exact-head merge and cleanup of that PR, never another task. After its delivery the next ordinary task folds M33 COMPLETE and F3601, and 0037:T000 (the terrain research and human approval gate) follows.

**0036:T005 local acceptance (2026-12-07):** documentation only. M33 convergence recorded (R1-R8 against code, spec, plan, tasks and ADR-0034, which gained an "As built" section; DoD as applicable; no stray TODO in the 70 changed files); the human ran the self-demo and confirmed R7 ("I checked, it works"); the DRAFT M34 bundle `.specify/specs/0037-terrain/` (spec R1-R8, plan, research, tasks T000-T005, T000 the research and human approval gate) and the rollups prepared; M32 dashboard paragraphs archived; the stale "Next allowed action" corrected. Sole PR [#228](https://github.com/etherhum/aurore-engine/pull/228).

**0036:T004 delivery recovered (2026-12-07):** sole PR#227 reviewed `819ce4fe5122cc4b9c73b2f5a08a384cf4aa690e` MERGED at `77c7a34ecec812eda1a7adfd76e6ca77c9e237b7` (second parent equals the reviewed head); workflow `CI` run `47812949226` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 227`). T004 `[x]` folded on the 0036:T005 branch.

**0036:T004 local acceptance (2026-12-07):** no source change; msvc-debug 1070/1070; two live runs on the RX 7900 XTX with validation on (ledger T004 Evidence): `fog_scene.json` with the sun moved in yaw and pitch (the fog following it, shafts through the arch, darker shadowed volumes), the lamps' halos with the sun off, stability at rest and while dollying and orbiting, the fog switch with undo, Play/Stop, save equal to the generated file, `sky_scene.json` and migrated version 1 and 2 scenes without fog, picking, gizmo and undo, framing, resize, minimize/restore, mesh import; clean logs (one expected diagnostic from a mistyped path). The person's observation was delegated by the human to the agent ("Try controlling the computer to do it"), recorded as the agent's observation; the human's self-demo follows in T005. No measurement. Sole PR [#227](https://github.com/etherhum/aurore-engine/pull/227).

**0036:T003 delivery recovered (2026-12-07):** sole PR#226 reviewed `feed1439849e2dd3207bd969d13dc94bb37684a3` MERGED at `90b27b9495afd3471d050461a03f13ef36fab8b8` (second parent equals the reviewed head); workflow `CI` run `47807040871` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 226`). T003 `[x]` folded on the 0036:T004 branch.
**0036:T003 local acceptance (2026-12-07):** the Scene window's "Volumetric fog" section through ImGui-free `fog_authoring` with clamping and a `FogEdit` undo entry sharing the environment drag bracket; the generated `projects/Sandbox/Assets/Scenes/fog_scene.json` (the sky courtyard in fog, a low sun crossing the arch northward, two 20,000 cd lamps, EV100 12) reproducible byte for byte (ledger T003 Evidence): msvc-debug 1070/1070, Format and Tidy; live smoke on the maximized editor: the fog scene, a density edit and its undo, the fog off and back, Play/Stop restoring the fog, save equal to the generated file, clean 139-line log. Sole PR [#226](https://github.com/etherhum/aurore-engine/pull/226).
**0036:T002c delivery recovered (2026-12-07):** sole PR#225 reviewed `c9b48e02520c4b62ad0fda0273bcf9dad2c70a54` MERGED at `9546cf82560dfa1331446e96daab28a019051d44` (second parent equals the reviewed head); workflow `CI` run `47799876420` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 225`). T002c `[x]` folded on the 0036:T003 branch.
**0036:T002c local acceptance (2026-12-07):** `rhi::kMaxVolumeExtent` raised from 256 to 2048 (ADR-0033 section 2 amendment; the backend also checks the device's `maxImageDimension3D`, since the specification guarantees only 256: a recorded correction of the decision's rationale), a refused fog volume size logged once and not retried every frame (ledger T002c Evidence): msvc-debug 1063/1063, Format and Tidy; live: the maximized editor (2200 px Renderer view, 275 x 136 x 128 volumes) showed the volumetric fog with the lamps in it, a resize recreated each size once, clean 141-line log through exit. KI-0021 resolved. Sole PR [#225](https://github.com/etherhum/aurore-engine/pull/225).
**0036:T002b delivery recovered (2026-12-07):** sole PR#224 reviewed `7bcf61a0d6ed4206a858b8786feb450e7f734792` MERGED at `3329ee2fcb70aa9d7fcff4dc4b81c35e1afa2c1f` (second parent equals the reviewed head); workflow `CI` run `47795070585` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 224`). T002b `[x]` folded on the 0036:T002c branch.
**0036:T002b local acceptance (2026-12-07):** the point lights scattered in the fog from the light clusters, unshadowed, in candela, with the Henyey-Greenstein phase (ledger T002b Evidence): msvc-debug 1060/1060 (the cluster mapping checked against the culling pass's cluster bounds), Format and Tidy; `atmosphere_check` with a lamp in the fog volume within 0.00179 relative of the CPU oracle; live editor smoke: lamp halos in the fog, absent with the lamps off, clean exit. Found live: KI-0021, the fog volume is never created for a view over 2048 px (T002 sizing against the RHI's 256 3D-image limit); human decision 2026-12-07: "Raise the limit (Recommended)" and "New task T002c (Recommended)". Sole PR [#224](https://github.com/etherhum/aurore-engine/pull/224).
**0036:T002a delivery recovered (2026-12-07):** sole PR#223 reviewed `90e0ec9e81f58034d9c95786045b4519255af5fa` MERGED at `999ad3a3a7e53c251a85bc5189f16c0b8105dbcf` (second parent equals the reviewed head); workflow `CI` run `47712342640` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 223`). T002a `[x]` folded on the 0036:T002b branch.

**0036:T002 delivery recovered (2026-12-06):** sole PR#222 reviewed `96147aff71b5ad2baa21ea9020d6ff5dd5081637` MERGED at `ed0c1c5670df5d3cc8bcac1b5fff50b4ae60fa94` (second parent equals the reviewed head); workflow `CI` run `47705238126` success including `quality-gate`; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 222`). T002 `[x]` folded on the 0036:T002a branch.

**0036:T001a delivery recovered (2026-12-06):** sole PR#221 reviewed `b6bc743d9506fc89d742ba6d67234ffce6bf811b` MERGED at `250e568568a649725805149ab8b0d6c5ff33b0ef` (second parent equals the reviewed head); workflow `CI` run `47701584170` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 221`). T001a `[x]` folded on the 0036:T002 branch.
**0036:T001a local acceptance (2026-12-06):** the fog data, scene format version 3 and the fog maths are implemented and validated (ledger T001a Evidence): msvc-debug ctest 1039/1039 with the new fog maths, migration, round-trip, malformed-entry and `FogParams` reflection tests; Format passed; clang-tidy 0 errors on the changed units; committed scenes regenerated at version 3. Sole PR #221. A malformed `fog` is cleared with a warning, like `sky` (ADR-0034 section 7 clarification).
**0036:T001 delivery recovered (2026-12-06):** sole PR#220 reviewed `3587a07894bedbf059df5acc4480ca05199b53bc` MERGED at `c776b6ac5446dd473759ab240b51dcbc78b92596` (second parent equals the reviewed head); workflow `CI` run `47698376698` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 220`). T001 `[x]` folded on the 0036:T001a branch, with a clerical correction: the T001 branch had copied its Evidence line into the pending tasks T001a-T005, restored to pending.
**0036:T000 delivery recovered (2026-12-06):** sole PR#219 reviewed `b2b1cf4c547c063b15c3cbdd85a696f2a970dac6` MERGED at `ca883cc42b5abf792843031e8ad6ffde012b5577` (second parent equals the reviewed head); workflow `CI` run `47680089702` success; remote and owned local branch deleted by the merge (`scripts/verify_delivery.ps1 -Pr 219`). T000 `[x]` folded on the 0036:T001 branch.
**0036:T001 local acceptance (2026-12-06):** the HDR target and post pass are implemented and validated (ledger T001 Evidence): ctest 1025/1025, clang-tidy 0 errors on the changed units, and live before/after editor captures within 1/255 with clean validation logs; the RHI pass-input mechanism is recorded in ADR-0034 section 6. Sole PR #220.
**0036:T001 approval (2026-12-06):** RGBA16F cannot hold physical radiance before exposure (inf, then NaN); the human delegated the fix ("Chose what a state of the art engine would do"), resolved as Frostbite/Unreal pre-exposure, and chose the alpha mask for display-referred pixels (ADR-0034 section 2 amendment).

**0036:T000 local acceptance (2026-12-06):** documentation only. The human's decisions recorded as ADR-0034 (accepted): an AAA-style camera froxel volume (8 x 8 px by 128 slices) with analytic height fog beyond, an RGBA16F HDR target and a post pass applying fog, aerial perspective, exposure and ACES, exponential height fog with animated 3D noise (delegated), sun shafts from the cascaded shadows, the sky ambient and point lights, temporal reprojection with jitter, scene format version 3, a generated `fog_scene.json`, no measurement; amendment notes in ADR-0009, ADR-0023 and ADR-0033; tasks re-split into T001, T001a, T002, T002a, T002b, T003, T004, T005. Sole PR [#219](https://github.com/etherhum/aurore-engine/pull/219).
Older dated paragraphs (2026-10-06 to 2026-12-06, through M32) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).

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

**Only allowed action:** `/next` — resume the publication of 0036:T005 (`[v]`) through PR #228 on feature/0036-m33-convergence: Ready, current-head CI, the exact-head merge and cleanup; no other task starts.
