# Plan: 0031 - Character controller (M28 / Phase 13b-controller)

Status: COMPLETE (2026-12-04; T000-T005 delivered through PR#181-PR#188, T005 verified by 0032:T000; opened by 0031:T000 after M27's verified delivery) — prepared by 0030:T005 from the approved M28 reservation (ADR-0024); T000 obtained the human's architecture approval, [ADR-0028](../../../docs/decisions/ADR-0028-character-controller.md), and re-split the implementation into T001, T002, T002a and T003 (IDs and R1-R8 preserved). The implementation boundaries below are the approved ones; ADR-0028 owns the design.

## Authority and starting boundary

[Spec](spec.md) owns R1-R8; [ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md) owns the priority and the milestone order. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-12-04 source baseline (after M27's T004), the candidate options and the measurement scenarios.

It builds on delivered contracts: the Jolt backend of [ADR-0004](../../../docs/decisions/ADR-0004-physics-backend.md) behind the Jolt-free `PhysicsBackend` of [ADR-0013](../../../docs/decisions/ADR-0013-physics-foundation-integration.md) (box and sphere bodies, the fixed 1/60 s tick, `step_one_tick` since ADR-0027), the collider data of [ADR-0025](../../../docs/decisions/ADR-0025-collision-authoring.md), the Play session and `aurore_simulation` of [ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md) (`PhysicsSync`, the runtime copy, exact restore at Stop) and the actions, tick clock, capture and routing of [ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md) (`simulation::TickClock` hands each tick one `input::ActionState`; `PlaySession::run_tick` is where per-tick systems run before physics).

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment; `scripts/verify_delivery.ps1`).
3. Create the ordinary owned task branch; reconcile only observed `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the candidate options per area; T000 re-verifies them against the then-current source). Each item is one decision area of the spec's Architecture approval boundary; keep the questions to the few that gate the work:

- **Character mechanism.** Jolt's `CharacterVirtual` (not a body; collide-and-slide with step and slope handling and stick-to-floor), Jolt's `Character` (a rigid body kept upright), or a kinematic body with our own shape casts; how it pushes and is pushed by dynamic bodies and stands on kinematic ones; what Jolt version 5.6.0 (vcpkg) provides, verified in its headers and documentation.
- **Physics boundary API.** A capsule shape on the Jolt-free side, a character create/update/destroy surface (desired velocity in, position, ground state and velocity out), any scene query it needs (a ray or shape cast), the validation rules, and the ADR-0013 amendments (shapes, queries, the character outside the body list, threading). No Jolt type in engine headers.
- **Runtime owner and tick order.** Where the character system lives (`aurore_simulation` next to `PhysicsSync`, or inside `PhysicsSync`), its order inside a tick (read the action snapshot, update the character, step physics, write back the entity transform), its lifetime across Play/Pause/Step/Stop and its relation to the runtime copy (ADR-0026's exact restore).
- **Authoring and persistence.** A character component and its fields (capsule radius and height, the movement parameters if authored), the scene-format change (a new component in the scene schema is a serialization gate; ADR-0009 schema version), how the editor shows and edits it (an inspector section, a capsule outline beside the collider outlines), and the number of characters Play accepts.
- **Movement rules.** Walking speed and acceleration, jump height, gravity, maximum slope, step height, air control, whether a jump can start just after leaving a ledge, and whether these are code defaults or authored fields; what "stopped by a wall" and "slides along a wall" mean as testable rules.
- **Direction and watching.** The reference direction of `move` before M29 (world axes or the editor view's yaw), and how the user watches the character while the mouse is captured (the editor view stays where it is, a temporary follow of the view, or the gamepad without capture); `look` stays unused until M29 unless approved.
- **Demo course.** A course the user authors in the editor during the live run, a committed scene in `projects/Sandbox`, or a sample; what it must contain (floor, wall, slope under and over the limit, steps under and over the limit, a gap, a dynamic box if pushing is approved).
- **Validation, measurement.** The CPU contract (the real Jolt backend in tests, a fixed tick count, recorded action sequences, determinism), the live protocol, and the measurement scenarios as unmeasured hypotheses.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0009/0013/0025/0026/0027. Keep generic engine APIs free of editor concepts. Give every mutation exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area in plain product terms (the human asks for plain-language explanations and delegates some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate:** T001+ start only after T000's delivery is verified and the human's answers and Main's resolutions are in the [tasks receipt](tasks.md). A needed public-API change, new module, dependency, file format or ownership change outside the approved ADR returns to human disposition.

## Implementation boundaries (approved by ADR-0028)

Behavioral test contract common to all tasks: CPU tests are ImGui-free and window-free and run the real physics backend; permanent tests cover behaviour and boundaries (walking speed and stopping, jump only when grounded, gravity and landing, slope and step limits, wall blocking and sliding, ground state, determinism over a recorded sequence, validation of bad parameters, Play/Stop restore with a character), never wiring or constants alone.

### T000 - Research, decision packet and architecture approval (documentation only)
The packet above, the human's actual approval recorded exactly, a new ADR (with the ADR-0013 amendments), and the later tasks' scopes updated to the approved design.

### T001 - Physics boundary: capsule and character
The character surface on `PhysicsBackend` (ADR-0028 section 2) implemented with Jolt `CharacterVirtual` and a private capsule, updated at the start of each tick, and behavioural tests against the real backend; no public query, no capsule in `physics::Shape`, no ECS, scene or editor change.

### T002 - Character component, scene entry and system
`ecs::CharacterController` and its additive scene entry, `simulation::CharacterSystem` with the ADR-0028 movement rules driven by the action snapshot before physics, the `PhysicsSync` skip rule and the Play session's calls; behavioural tests of the rules, the round trip and Play/Stop restore.

### T002a - Editor authoring surface
Add Component > Character Controller, the Inspector section through the physics history entry, and the capsule outline; ImGui-free logic tested, a live smoke.

### T003 - Play integration and demo course
The view's yaw at Play start as the reference direction, the fixed view, and the committed course scene in `projects/Sandbox/Assets/Scenes/`.

### T004 - Real-editor acceptance
The live matrix below with real logs, keyboard/mouse and a gamepad, the approved measurements and the required behavioural regressions. Bounded corrections only; no new mechanism.

### T005 - Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M29 (0032 character camera) bundle with its own research/approval first task.

## Validation protocols

These are required future execution commands/scenarios, **not results observed by this preparation**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/gamepad/tool/evidence stays pending.

### V-DOC — Documentation and readiness

From the repository root, after integration/reconciliation:

```powershell
pwsh -NoProfile -File scripts/test_project_state.ps1
pwsh -NoProfile -File scripts/test_ci_change_scope.ps1
pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json
pwsh -NoProfile -File scripts/verify_project_state.ps1 -CheckTracked -Json
```

Expect native zero exits, passing fixtures and consistent selected-task/dependency/approval/checkpoint state. Review local Markdown targets and cross-document IDs/stage order against their owners. Obtain actual current-head documentary CI scope/state/quality-gate; engine/analysis/format jobs are NOT APPLICABLE/skipped only for a truly documentation-only delta.

### V-CODE — Behavioral and applicable quality checks

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands) (an x64 Visual Studio developer shell is required for the build; select `VCPKG_ROOT=C:\vcpkg` again after entering the shell, because Visual Studio's shell points it at its bundled copy):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (new public headers, a new Jolt subsystem and a scene-format change are such risks), recording the reason. Run clang-tidy locally on the changed translation units before Ready (`scripts/verify_quality.ps1 -Check Tidy -BuildDirectory build/clang-analysis -ChangedPathsFile <list>`). Do not run the ASan test binary without the LLVM runtime directory on the Windows `PATH`. Full current-head protected CI still runs the presets, Tidy, Format and the mandatory state/scope/gate. GUI-only behaviour is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder, the gamepad model and connection, and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Drive keys only into a window confirmed to be in front (a blind key injection reached the wrong window during 0030:T004). Matrix:

1. Walk and jump: on the demo course, Play, walk with WASD and the left stick (diagonal not faster), stop on release, jump from the ground with Space and the bottom face button, no jump in the air, land.
2. Slopes, steps, gaps: walk up a slope under the limit and fail on one over it; climb a step under the limit and stop at one over it; walk down both without launching; walk off a ledge, fall and land.
3. Walls: walk into a wall head-on (stopped), at an angle (slides), into a corner, at the highest approved speed (no tunnelling); the approved dynamic-body interaction.
4. Play contract: Pause freezes the character, Step advances it one tick, Stop restores the scene exactly (save before and after Play compare equal), a scene without a character plays as before; capture, release and routing behave as in M27.
5. Regression (in each tab, edit mode and Play): picking, gizmos and their keys, framing, orbit, undo/redo, duplicate, import, light and material authoring, the browser, the environment, resize, three minimize/restore cycles per tab, the collider outlines, the Input panel, Play/Pause/Step/Stop; the samples' keys still work.
6. Measurement: the approved scenarios, recorded with the exact environment (only what is actually measured).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate diagnostics are retained and identified. Report only measurements actually performed. A scenario that needs a gamepad stays pending without one (a PS5 DualSense over USB was available on 2026-12-04; it drifts intermittently, so a resting-stick check is a single observation).

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, heads, run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
