# Plan: 0029 - Editor Play/Stop (M26 / Phase 13c-playmode)

Status: VALIDATION_PENDING (2026-12-04; M26 closes when the 0029:T005 PR is verified MERGED; was IN_PROGRESS since 2026-12-03, opened by 0029:T000 after M24's verified delivery) — prepared by 0026:T005 from the approved M26 reservation (ADR-0024); T000 (research, the decision packet and the human's architecture approval) runs first and may re-split T001-T003, preserving IDs and R1-R8. The sections below describe boundaries to be confirmed or replaced by the T000 ADR; they are not approved designs.

## Authority and starting boundary

[Spec](spec.md) owns R1-R8; [ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md) owns the priority and the milestone order. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-12-03 source baseline (main `17db530`), the candidate options and the measurement scenarios.

It builds on delivered contracts: the physics foundation of [ADR-0013](../../../docs/decisions/ADR-0013-physics-foundation-integration.md) (Jolt-free `PhysicsBackend`, root-only eligibility, meter dimensions, no runtime body id in serialization, the 1/60 s tick), collision authoring of [ADR-0025](../../../docs/decisions/ADR-0025-collision-authoring.md) (one `Collider` component, the shared `classify_physics_body`, section 9 Play-mode link), the scene schema rules of [ADR-0009](../../../docs/decisions/ADR-0009-scene-serialization-hierarchy.md) and the editor authoring surface of [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md) (snapshots, history, names, duplicate).

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment).
3. Create the ordinary owned task branch; reconcile only observed `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the candidate options per area; T000 re-verifies them against the then-current source). Each item is one decision area of the spec's Architecture approval boundary; keep the questions to the few that gate the work:

- **Engine home of the synchronization.** Module name, dependency direction (`ecs`, `scene`, `physics` only), what moves from `samples/physics_demo`, the public interface, lifetime and destruction order (ADR-0013 dependency direction stays unless an amendment is approved).
- **Exact restore.** In-memory whole-scene snapshot, temporary file, transforms-only record or a duplicated runtime registry; what "exact" covers (floats bit for bit, parent links, entity set, component order, handles, selection, history); the cost as an unmeasured hypothesis.
- **Policy during Play.** Which edits, saves, loads, imports and undo/redo are allowed, refused or discarded; the rule for history and selection across a cycle; what happens on scene load or application exit while playing.
- **Time stepping.** Fixed-step accumulator in the editor frame loop, catch-up bound, pause/step in or out of scope, determinism expectations.
- **Editor surface.** Controls, shortcut, mode indication, outlines and gizmos in Play, the read-only states and the reasons shown.
- **Body-limit behaviour.** The backend's 1024-body limit under Play (refuse with a diagnostic, partial, or raise) and the diagnostics.
- **Validation, measurement.** The CPU contract, the live protocol, the measurement scenarios as unmeasured hypotheses, and whether a frame-timing mechanism is approved (the editor has none).
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0009/0013/0018/0025. Keep generic engine APIs free of editor concepts. Give every mutation exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area in plain product terms (the human asks for plain-language explanations and delegates some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate:** T001+ start only after T000's delivery is verified and the human's answers and Main's resolutions are in the [tasks receipt](tasks.md). A needed backend or public-API change, scene-schema change, ownership change or dependency outside the approved ADR returns to human disposition.

## Implementation boundaries (approved by ADR-0026, 2026-12-03)

[ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md) approved the design; the task split is T001 (module), T002 (Play session), T002a (editing on the copy and refusals), T003 (controls), T004, T005. The headings below keep the original wording where it still holds; [tasks](tasks.md) owns the exact scopes.

Behavioral test contract common to all tasks: CPU tests are ImGui-free; permanent tests cover behaviour and boundaries (body lifecycle, determinism of a fixed number of steps, restore exactness over every registered component, repeated cycles, refusals, no runtime id in serialization or history), never wiring or constants alone.

### T000 - Research, decision packet and architecture approval (documentation only)
The packet above, the human's actual approval recorded exactly, a new ADR, and the later tasks' scopes updated to the approved design.

### T001 - Engine synchronization module
The approved module and the migration of the physics sample and its tests; CPU tests of the body lifecycle and determinism; no editor change.

### T002 - Play/Stop state, restore and stepping
The approved restore mechanism and its exactness tests, the editor state machine and fixed-step driving, and the approved edit/save/load/undo policy; ImGui-free.

### T002a - Editing on the runtime copy and the Play refusals
The authoring paths on the active scene and a Play history discarded at Stop; Save/Load/Import and material asset editing refused while playing; ImGui-free.

### T003 - Editor controls and mode indication
Play and Stop controls, the mode indication, the read-only states and their reasons.

### T004 - Real-editor acceptance
The live matrix below with real logs, the approved measurements and the required behavioural regressions. Bounded corrections only; no new mechanism.

### T005 - Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M27 (0030 input actions) bundle with its own research/approval first task.

## Validation protocols

These are required future execution commands/scenarios, **not results observed by this preparation**. Record actual environment/tool prerequisites and every nonzero exit; missing UI/GPU/tool/evidence stays pending.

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

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands) (an x64 Visual Studio developer shell is required for the build):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (new runtime ownership, a moved module and a snapshot of every component are such risks), recording the reason. Do not run the ASan test binary without the LLVM runtime directory on the Windows `PATH`. Full current-head protected CI still runs the six presets, Tidy, Format and the mandatory state/scope/gate. GUI-only behaviour is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written; Escape closes the editor). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Play and Stop: a scene with authored static and dynamic bodies; Play; dynamic bodies fall and settle on the static ones; Stop; the scene is exactly as before (transforms in the Inspector, the hierarchy, the outlines); repeat three times.
2. Policy: the approved behaviour for editing, selecting, saving, loading, importing and undo while playing, each refusal showing its reason; Stop after each attempt leaves the scene exact.
3. Persistence: save before Play, play, stop, save, quit, relaunch with the same `--project`, load: identical; a save attempted during Play never writes a simulated pose.
4. Eligibility in Play: a child collider, a collider without a body and an invalid value do nothing and say why; the body-limit behaviour with a generated scene.
5. Regression (in each tab): picking, gizmos, framing, orbit, import, light and material authoring, the browser, the environment, resize, three minimize/restore cycles per tab, the collider outlines; the physics sample still falls its boxes.
6. Measurement: the approved scenarios, recorded with the exact environment (only what is actually measured).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate diagnostics are retained and identified. Report only measurements actually performed.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, heads, run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
