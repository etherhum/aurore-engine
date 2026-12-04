# Aurore Engine - Project Status

Last updated: 2026-12-04

This dashboard owns the selected execution checkpoint, not a duplicate task
ledger or history. `MILESTONES.md`'s execution index owns milestone closure;
feature `tasks.md` owns task state/evidence. Earlier dashboard history is
preserved in Git and referenced feature/milestone records.

## Execution checkpoint

- Milestone: M28
- Feature: 0031-character-controller
- Task: 0031:T005
- Phase: publication
- Branch: feature/0031-converge-m28
- Integration base: e3b950e685a46423801a219a191066c88c96d45e
- Checkpoint: HEAD
- Blocked by: none
- Resume: Run `/next`. 0031:T005 is `[v]` in publication through sole PR#188 on feature/0031-converge-m28; verify its Ready/CI `quality-gate`/exact-head merge/cleanup (`scripts/verify_delivery.ps1 -Pr 188`), then fold `[x]`, M28/0031 COMPLETE and F3101 on the 0032:T000 branch and start 0032:T000 (camera research and human architecture approval).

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

**0030:T005 delivery recovered (2026-12-04):** sole PR#180 reviewed `24c1726ee1546c5288e84dfb89b32e9ee341094c` MERGED at `640c568746c330023679cd1f195a5d2398a5470c` (second parent equals the reviewed head); workflow `CI` run `47317864003` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 180`). T005 `[x]`, M27 COMPLETE and F3001 folded on the 0031:T000 branch.

**0030:T005 local acceptance (2026-12-04):** M27 is converged (the T005 evidence in the ledger, ADR-0027 "Convergence notes"): R1-R8 map to code, tests (839/839 on msvc-debug) and the T004 live record; no TODO, stale caller or scaffold in the source delta; the DoD is recorded; no measurement was approved. The handoff prepared one DRAFT bundle as documentation only: `.specify/specs/0031-character-controller/` (M28, spec R1-R8, plan, research with the Jolt 5.6.0 character facts, tasks T000-T005; T000 is a research and human architecture approval gate, nothing approved). The M26 dated paragraphs moved to `docs/history/project-status-2026.md`. PR#180.

**0030:T004 delivery recovered (2026-12-04):** sole PR#179 reviewed `97d3fdf3f1678be14bcb107ab742dbaebdec37f8` MERGED at `c9184a74ad5c4821cea5f0f2f83f28741ef42122` (second parent equals the reviewed head; the human ran the exact-head merge); workflow `CI` run `47316071846` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 179`). T004 `[x]` folded on the 0030:T005 branch.

**0030:T004 local acceptance (2026-12-04):** documentation only, no source change. The complete V-GUI 1-6 matrix ran live on the real editor with validation on: keyboard/mouse and a PS5 DualSense over USB (GameInput gamepad; the human reports intermittent stick drift, resting sticks read 0.00 here) drove move/look/jump; capture and every release (Escape, Pause, Stop, focus loss, minimize) were logged once; unplugging/replugging during Play was reported once each with no crash; typing in an entity name never drove an action; the M16-M26 editor regression in both tabs and the samples' keys passed; no measurement is approved (V-GUI 6). msvc-debug 839/839 at `a58a2be`; all logs clean through exit. Evidence in the 0030 T004 ledger entry; PR#179.

**0030:T003 delivery recovered (2026-12-04):** sole PR#178 reviewed `cb129f59160e15483ca5b9892ba7f5461148ac03` MERGED at `a58a2be688603165cc24af30521cd63e7fc91107` (second parent equals the reviewed head); workflow `CI` run `47311001016` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 178`). T003 `[x]` folded on the 0030:T004 branch.

**0030:T003 local acceptance (2026-12-04):** click-to-capture in a view while Play runs (ClipCursor to the view, cursor hidden), Escape releasing before it stops Play, release on Stop, Pause, focus loss, minimize and the window's own release (each logged once), ImGui and the orbit camera suspended while captured with only Escape and Ctrl+P live, keyboard/mouse routed only while captured and the gamepad while running unless a text field has focus, and the Input panel (ImGui-free `editor/play_input.*`, drawn by `editor/input_panel.*`); 839/839 msvc-debug tests, Format, Tidy and clang-asan/ubsan on the affected cases passed; V-GUI 1 and 3 run live (automated plus a human-confirmed run) with clean validation logs; independent review fixes applied. Evidence in the 0030 ledger.

**0030:T002 delivery recovered (2026-12-04):** sole PR#177 reviewed `8fcd15266cfc3c5e26b0b3c662a9e871d0975150` MERGED at `2e6baf2db04183b5faa5804b0a9ef3defb5fc780` (second parent equals the reviewed head); workflow `CI` run `47307438194` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 177`). T002 `[x]` folded on the 0030:T003 branch.

**0030:T002 local acceptance (2026-12-04):** vcpkg `gameinput` 3.4.218 linked privately by `aurore_platform` and used only in the new `win32_gamepad.cpp` backend (one poll per frame on the main thread, no callbacks; "Gamepad input ready" or one "unavailable" warning, connection changes logged once); the platform snapshot carries both sticks and the south button with per-poll edges, released on disconnection and focus loss; `aurore_input` adds the circular 0.24 dead zone, the default gamepad bindings (stick look at 1000 mouse counts per second) and `combine()` for both devices. msvc-debug 832/832 (9 new), clang-asan and clang-ubsan input cases 34/34, every CI preset fresh-configured, Tidy and Format clean; editor and `physics_demo` smokes with validation on clean, no gamepad connected. Real-gamepad scenarios pending for T004. Evidence in the 0030 T002 ledger entry; PR#177.

**0030:T001a delivery recovered (2026-12-04):** sole PR#176 reviewed `0f62c7785dd9670a6a55ac7bb30c64875e09ea7e` MERGED at `6a484186389ff28733819ae5ab4b7e15eb976e47` (second parent equals the reviewed head); workflow `CI` run `47233591542` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 176`). T001a `[x]` folded on the 0030:T002 branch.

**0030:T001a local acceptance (2026-12-04):** `simulation::TickClock` owns the fixed step with the backend's exact arithmetic (1/60 s, 0.25 s clamp, 15-tick cap) and hands each tick one action snapshot under the R5 rules (`input::TickActionBuffer`); `PhysicsBackend::step_one_tick` and `PhysicsSync::tick`/`reconcile` advance one tick bit-identically to `step`; the Play session drives the clock (Pause, Step, the session line as before). `aurore_simulation` now links `aurore_input` (ADR-0026 amendment note). msvc-debug 823/823 (16 new), clang-asan and clang-ubsan 104/104 on the affected cases, Tidy and Format clean; editor Play smoke (Play, Pause, Step, Resume, Stop, Escape) and `physics_demo` with validation on clean; independent review with no blocking finding. Evidence in the 0030 T001a ledger entry; PR#176.

**0030:T001 delivery recovered (2026-12-04):** sole PR#175 reviewed `8650d938a5f5ef7f5069fd78e845e6b819dd6c7d` MERGED at `d549002bb23bec24cd45c88d8c6f43f5ebb20387` (second parent equals the reviewed head); workflow `CI` run `47230584136` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 175`). T001 `[x]` folded on the 0030:T001a branch.

**0030:T001 local acceptance (2026-12-04):** the new `aurore_input` module (core and platform only) resolves `move` (WASD, diagonals at length 1), `look` (Raw Input relative mouse, +y up) and `jump` (Space pressed/held/released); the platform gained per-frame relative motion, focus-loss clearing (`WM_KILLFOCUS`) and the Raw Input registration, with no SDK type in engine headers. msvc-debug 807/807 (8 new behavioural cases), clang-asan and clang-ubsan input cases 10/10, local Tidy exit 0 on the changed units, Format clean; editor and `physics_demo` smokes with validation on exit cleanly with clean logs; independent review with no blocking finding. Evidence in the 0030 T001 ledger entry; PR#175.

**0030:T000 delivery recovered (2026-12-04):** sole PR#174 reviewed `70a4bc1a6bdefc737c2ff38c74cc7959ddd48f7b` MERGED at `d778ca33174a9cd62f99ee7eff2034056227df63` (second parent equals the reviewed head); workflow `CI` run `47228464206` success including `quality-gate`; branch absent locally and on the remote (`scripts/verify_delivery.ps1 -Pr 174`). T000 `[x]` folded on the 0030:T001 branch.

**0030:T000 local acceptance (2026-12-04):** documentation only. Main re-verified the input source (main `6edab38`) and read the Microsoft (XInput, GameInput, Raw Input, ClipCursor), Unity, Unreal and Godot references; the human answered the decision forms and the design is [ADR-0027](docs/decisions/ADR-0027-input-actions.md) (ACCEPTED): a new `aurore_input` module over platform devices, GameInput gamepads from vcpkg `gameinput` 3.4.218 (the human chose it over the recommended XInput; mouse and keyboard stay Win32/Raw Input), click to capture with Escape releasing first, fixed default bindings, one tick clock in `aurore_simulation` (amends ADR-0013 and ADR-0026), keyboard/mouse to the game only while captured, an Input panel. No gamepad is available: the gamepad acceptance stays pending until one is. T000 re-split the implementation into T001, T001a, T002, T003. Evidence in the 0030 T000 ledger entry.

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

**Only allowed action:** `/next` — verify or resume 0031:T003's single-PR delivery (PR#186: Ready, current-head `quality-gate`, exact-head merge, cleanup); only after verified delivery fold T003 `[x]` and select 0031:T004 (ADR-0015 2026-10-15 amendments).
