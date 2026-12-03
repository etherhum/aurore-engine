# Aurore Engine - Project Status

Last updated: 2026-12-03

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M24
- Feature: 0026-collision-authoring
- Task: 0026:T005
- Phase: publication
- Branch: feature/0026-m24-convergence
- Integration base: 17db530f0af7dc1756ed9487afe49433709c8fb4
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0026:T005 (the M24 convergence review, the DoD record, the human demo and the documentation-only M26 handoff: the 0029 editor Play/Stop bundle) is validated on PR#166 (branch feature/0026-m24-convergence). If PR#166 is MERGED at its reviewed head with a successful current-head run including `quality-gate`, the next invocation verifies it with `scripts/verify_delivery.ps1`, folds T005 `[x]`, M24 COMPLETE (F2601/F2602 checked) and its delivery line on the 0029:T000 branch and executes only 0029:T000 (research and the human architecture approval of the editor Play/Stop design); if not merged, resume PR#166 Ready/CI/merge/cleanup for that same PR and stop.

**0026:T005 local acceptance (2026-12-03):** M24 is converged (the T005 evidence in the ledger, ADR-0025 "Convergence notes"): R1-R8 map to code, tests (782/782 on msvc-debug) and the T004 live record; no stale caller or scaffold; the DoD is recorded; the frame-cost measurement was skipped by the human (TD-0007 updated). The handoff prepared one DRAFT bundle as documentation only: `.specify/specs/0029-editor-play-stop/` (M26, spec R1-R8, plan, research, tasks T000-T005; T000 is a research and human architecture approval gate, nothing approved).

**0026:T004 delivery recovered (2026-12-03):** sole PR#165 reviewed `101db9285f7d1817aeed8dc23815639e3c78d28d` MERGED at `17db530f0af7dc1756ed9487afe49433709c8fb4` (second parent equals the reviewed head); workflow `CI` run `47163387246` success including `quality-gate`; branch absent locally and on the remote. T004 is `[x]`.

**0026:T004 local acceptance (2026-12-03):** full live matrix V-GUI 1-6 on the RX 7900 XTX with validation on and clean logs: authoring (one-step drag undo, clamp, shape change, fit, motion, removals), outlines and eligibility reasons, duplicate/save/quit/relaunch/load round trip, regression (pick, frame, zoom, orbit, light, material, import, environment drop, gizmo, browser placement, minimize/restore, physics_demo), a 1000-body scene load; the frame-cost measurement was skipped by the human. 782/782 msvc-debug tests. Details: the T004 ledger entry.

**0026:T003a delivery recovered (2026-12-03):** sole PR#164 reviewed `341476380980aebb1beb6fe0f570b7111eebc698` MERGED at `d6a3a7299ec1339a7ca113e8e590a512da0a63bf` (second parent equals the reviewed head); workflow `CI` run `47157270370` success including `quality-gate`; branch absent locally and on the remote. T003a is `[x]`.

**0026:T003a local acceptance (2026-12-03):** collider outlines in the viewport (ImGui draw list, no renderer change): the selected entity always and every collider with the session-only View > Show All Colliders, green when eligible and amber otherwise, pose from the world matrix with the scale ignored. 782/782 msvc-debug tests (8 new geometry/projection/clipping cases), Format clean, and live V-GUI 2 on the RX 7900 XTX with validation on and a clean log (no outline without a collider, fit, rotate, scale ignored, move, load, toggle, outline not pickable). Details: the T003a ledger entry.

**0026:T003 delivery recovered (2026-12-03):** sole PR#162 reviewed `d0c8557ef1563a8df0a58f519b74b5e53264adfd` MERGED at `bef17c951b31409f72ab61e8766db561d1ec899c` (second parent equals the reviewed head); workflow `CI` run `47144768757` success including `quality-gate`; branch absent locally and on the remote. T003 is `[x]`.

**0026:T002a delivery recovered (2026-12-03):** sole PR#161 reviewed `1d03add1ddec7dc5c073df4ae228017fce3d9d76` MERGED at `dd01f18c2a8fb1bc063747d189c9b7226ca0aa55` (second parent equals the reviewed head); workflow `CI` run `47140796655` success with all jobs including `quality-gate`; branch absent locally and on the remote. T002a is `[x]`.

**0026:T003 local acceptance (2026-12-03):** the Inspector gains "Rigid Body" and "Collider" sections, an "Add Component" menu, a shape selector, "Fit to Mesh", Remove buttons and the eligibility reason; every edit is one `PhysicsEdit` undo step (a drag is one). 774/774 msvc-debug tests (14 new), Format clean, and live editor scenarios V-GUI 1, 3 and 4 on the RX 7900 XTX with validation on and clean logs. No overlay yet (T003a). Details: the T003 ledger entry.

**0026:T002 delivery recovered (2026-12-03):** sole PR#152 reviewed `64ebb397db0d5e329fbb9aba1ada6d105f486ca5` MERGED at `a37e8bc5b031937b6e7e7c3803d75df0c7ad197c` (second parent equals the reviewed head); workflow `CI` run `47095407549` (event pull_request, reviewed head) success with all 11 jobs including `quality-gate`; branch `feature/0026-physics-data-model` absent locally and on the remote. T002 is `[x]`.

**0026:T002a local acceptance (2026-12-03):** the ADR-0025 scene format is implemented: `"RigidBody"` and `"Collider"` are the sixth and seventh component-registry entries with a tolerant loader (one warning, the entity loads without the component), exact floats and scene version 1; Duplicate, delete-undo and redo keep them through the existing snapshots (the test that pinned the opposite is replaced). 760/760 msvc-debug tests (11 new cases, including a scene file loaded through `Scene::load` that drives `PhysicsSync` to the expected bodies and falling objects), Format clean, `clang-asan` affected cases 126/126, and a real editor Load/Save/Load of a hand-written physics scene on the RX 7900 XTX with validation on (one expected warning for the malformed collider, values preserved exactly, clean exit). No Inspector or overlay yet (T003, T003a). Details: the T002a ledger entry.

**0026:T001 delivery recovered (2026-12-03):** sole PR#151 reviewed `020f3d6c92ce33c29d1815f515137dde948f4e8a` MERGED at `c33a2bb082f3e8a60130ef3151f6f5cc3d91aa6b` (second parent equals the reviewed head); workflow `CI` run `47093134431` (event pull_request, reviewed head) success with `change-scope`, `project-state` and `quality-gate` success (engine jobs skipped, documentation-only); branch `feature/0026-collision-authoring-research` absent locally and on the remote. T001 is `[x]`.

**0026:T002 local acceptance (2026-12-03):** the ADR-0025 physics data model is implemented: `physics::Shape`/`BodyDesc{ shape, shape_offset }` with the Jolt translated shape, `ecs::Collider{ center, shape }` replacing `BoxCollider`/`SphereCollider`, `aurore::scene` `classify_physics_body` with seven reasons and messages, and `PhysicsSync` delegating to it. 749/749 msvc-debug tests (8 new cases: eligibility, shape offset in the backend, collider centre in the sync), Format clean, `clang-asan` physics tests 39/39, `physics_demo` launched on the RX 7900 XTX with validation on for 12 s with a clean log. No serialization, Inspector or overlay yet (T002a, T003, T003a). Details and commands: the T002 ledger entry.

**0026:T000 delivery recovered (2026-12-03):** sole PR#150 reviewed `81bc0f4d2eebc0bcdcd4bfbe7d71a3506440fb93` MERGED at `91aabedb8a72d28c60a7a43221283ffb7cd3d658` (second parent equals the reviewed head); workflow `CI` run `47074414535` (event pull_request, reviewed head) success; branch `chore/playable-character-priority` absent locally and on the remote. T000 is `[x]`.

**0026:T001 local acceptance (2026-12-03):** documentation only. Main re-verified the source and two read-only scouts read the Unity 6000.6, Unreal 5.9, Godot 4.7 and Jolt 5.6.0 references (research.md "T001 research record"); five decisions were put to the human and the exact answers are in the T001 ledger receipt. [ADR-0025](docs/decisions/ADR-0025-collision-authoring.md) is ACCEPTED: one `ecs::Collider{ center, physics::Shape }` (box, sphere; capsule with M28) replacing `BoxCollider`/`SphereCollider`, `BodyDesc{ shape, shape_offset }`, scene entries `RigidBody` and `Collider` at schema version 1 with a tolerant loader (an older binary drops them on re-save), Duplicate keeps them, the ADR-0013 eligibility rule kept with one shared classifier in `engine/scene`, the Inspector sections with one `PhysicsEdit` history entry and a mesh-bounds fit on Add, and an ImGui outline overlay (selected always plus a session-only "Show all colliders"). Decision 1 was answered twice in free text ("Chose the best for long term even at high costs"; "I meant just chose the solution that could be used by a AAA engine unreal rockstar etc style"); Main resolved it as the merged component and recorded it as Main's resolution, not a human selection, with the AAA multi-shape body left as a separately approved next step. No code changed; validation is V-DOC.

**0028:T000 delivery recovered (2026-12-03):** sole PR#149 reviewed `901ca58dec0093e6af94a2fbe84f34ef477b9f37` MERGED at `a92e5b13a2f40fc6ec80fe4fd83a078983759b0a` (second parent equals the reviewed head); full run `46667377455` (event pull_request, reviewed head) all 11 jobs success including `quality-gate`; branch `feature/0028-environment-import` absent locally and on the remote. T000 is `[x]`, MAINT-0028 is COMPLETE and KI-0020 is resolved.

**0026:T000 local acceptance (2026-12-03):** on the human's priority ("Alright, i think the priority for now should be to have this playable character and do the rest after") the roadmap order is amended by ADR-0024: the playable-character block M24 (collision authoring), M26 (editor Play/Stop), M27 (input), M28 (character controller), M29 (camera) and M30 (the walking skeleton) comes first, M31 (polish) after, and M23 (spotlights) and M25 (reference-scene capstone) are deferred to after M30 with their scope unchanged. ROADMAP, MILESTONES (M24 IN_PROGRESS, M26-M31 reserved), FEATURES, the architecture overview and ADR-0016's header were updated, the 0025 bundle carries a deferral note, and the real 0026 bundle (spec R1-R8, plan with the T001 decision packet, research with the physics/input/camera/play-mode facts of main `a92e5b1`, tasks T000-T005) was prepared. No design is approved and no engine or editor code changed.

Older dated paragraphs (2026-10-06 to 2026-12-01) are archived verbatim in [docs/history/project-status-2026.md](docs/history/project-status-2026.md).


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

**Only allowed action:** `/next` — verify the PR that carries 0026:T005 (PR#166, ADR-0015 2026-10-15 amendments), fold its delivery line and M24's closure, then execute only 0029:T000 (editor Play/Stop research and human architecture approval). Spotlights (0025) are deferred until after M30. No second PR, bookkeeping PR or direct main write.
