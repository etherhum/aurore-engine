# Plan: 0030 - Input actions (M27 / Phase 13d-input)

Status: IN_PROGRESS (2026-12-04; opened by 0030:T000 after M26's verified delivery; was DRAFT; T000-T004 delivered through PR#174-PR#179, T005 converges M27) — prepared by 0029:T005 from the approved M27 reservation (ADR-0024); T000 obtained the human's architecture approval, [ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md), and re-split the implementation into T001, T001a, T002 and T003 (IDs and R1-R8 preserved). The implementation boundaries below are the approved ones; ADR-0027 owns the design.

## Authority and starting boundary

[Spec](spec.md) owns R1-R8; [ADR-0024](../../../docs/decisions/ADR-0024-playable-character-priority.md) owns the priority and the milestone order. [Tasks](tasks.md) is the only atomic ledger. [Research](research.md) records the 2026-12-04 source baseline (after M26's T004), the candidate options and the measurement scenarios.

It builds on delivered contracts: the platform layer of [0001](../0001-platform-layer/spec.md) (`InputSystem`/`InputState`, the Win32 window, no SDK type in engine headers per [ADR-0003](../../../docs/decisions/ADR-0003-renderer-rhi-abstraction.md)'s principle), the editor raw message hook (0012), the editor shortcut gate of [ADR-0018](../../../docs/decisions/ADR-0018-editor-authoring-essentials.md) section 3, and the editor Play mode of [ADR-0026](../../../docs/decisions/ADR-0026-editor-play-stop.md) (`PlaySession`, the `aurore_simulation` module, the backend's fixed 1/60 s tick of [ADR-0013](../../../docs/decisions/ADR-0013-physics-foundation-integration.md), Ctrl+P and Escape in Play).

## Fresh-session recovery

1. Read the constitution and injected repository instructions, PROJECT_STATUS checkpoint, MILESTONES execution index, this feature's spec and the selected task record. Follow the existing `/next` protocol and ADR-0015.
2. Verify the predecessor's PR is MERGED with a successful run and cleaned-up branch (`gh pr view`/`gh run list`, ADR-0015 2026-10-15 amendment; `scripts/verify_delivery.ps1`).
3. Create the ordinary owned task branch; reconcile only observed `[x]`/index/checkpoint facts there (never a bookkeeping PR), then run `pwsh -NoProfile -File scripts/verify_project_state.ps1 -Json`.
4. Execute only the first incomplete task. T000 (research, decision packet and the human decision, a new ADR) ends after its own delivery; once its delivery is verified the next task is **T001**, never a later one.

**Gate:** T001+ cannot start until T000's delivery is verified. If an approved approach does not fit a bounded task, revise the decomposition under the repository task protocol; do not hide new systems in a later task.

## T000 decision packet and architecture gate

Minimum packet, based on actual source and official references rather than guesses (the research file lists the facts and the candidate options per area; T000 re-verifies them against the then-current source). Each item is one decision area of the spec's Architecture approval boundary; keep the questions to the few that gate the work:

- **Home and public API.** Module (platform, a new input module or `aurore_simulation`), the action identity and value types, the public header, who owns the per-tick snapshot, and the dependency direction (no Win32 or gamepad SDK type in engine headers).
- **Gamepad backend.** XInput, GameInput, Raw Input/HID or a library (each library is its own dependency approval); supported devices, polling, connection changes, the dead zone.
- **Relative mouse and cursor capture.** The mechanism (raw input deltas, clipping, hiding), when the cursor is captured and every way it is released, DPI and multi-monitor behaviour, interaction with the ImGui backend through the message hook.
- **Binding model.** Code defaults only or data (a file format is a serialization gate); rebinding in or out of scope.
- **Snapshot and ticks.** The R5 rules (edges reach exactly one tick, held state on every tick, relative motion neither lost nor doubled, a frame with no tick drops nothing), and who drives per-tick gameplay code (a tick loop outside `PhysicsBackend::step` is likely needed by M28 too: decide it once).
- **Routing in Play.** Which editor shortcuts stay live while the mouse is captured, focus rules, the orbit camera in Play, and how typing in ImGui is excluded.
- **Demo surface.** How M27 shows the actions working in Play before a character exists (an Input panel, a moved entity, log lines).
- **Validation, measurement.** The CPU contract (a fake device and a fake tick sequence), the live protocol with a real gamepad, and the measurement scenarios as unmeasured hypotheses.
- Enumerate concrete affected files/interfaces and any needed amendments to ADR-0003/0013/0018/0026. Keep generic engine APIs free of editor concepts. Give every mutation exactly one owner. Any dependency is its own approval.
- Present alternatives, recommendation, rejected options, consequences, revisit criteria; ask for explicit human disposition per decision area in plain product terms (the human asks for plain-language explanations and delegates some engineering choices to "what a real engine like Unity or Unreal does"; record each answer exactly).

**Gate:** T001+ start only after T000's delivery is verified and the human's answers and Main's resolutions are in the [tasks receipt](tasks.md). A needed public-API change, new module, dependency, file format or ownership change outside the approved ADR returns to human disposition.

## Implementation boundaries (approved by ADR-0027, 2026-12-04)

Behavioral test contract common to all tasks: CPU tests are ImGui-free and window-free; permanent tests cover behaviour and boundaries (binding resolution, device combination, dead zone, diagonal normalization, the R5 per-tick rules over recorded sequences, focus loss, connection changes through a fake device, capture/release state transitions), never wiring or constants alone.

### T000 - Research, decision packet and architecture approval (documentation only)
The packet above, the human's actual approval recorded exactly, a new ADR, and the later tasks' scopes updated to the approved design.

### T001 - Action layer with keyboard and relative mouse
The new `aurore_input` module (links core and platform) with `move`/`look`/`jump` and their fixed default keyboard and mouse bindings; Win32 Raw Input relative motion and focus-loss clearing in the platform layer behind SDK-free headers; CPU tests; existing `InputState` consumers unchanged; no capture, gamepad or editor surface.

### T001a - Simulation tick clock and per-tick snapshots
The tick clock in `aurore_simulation` (1/60 s, 0.25 s clamp, 15 ticks) and the additive one-tick `PhysicsBackend` call (ADR-0013 amendment), the R5 snapshot rules (an edge reaches exactly one tick, held on every tick, relative motion consumed once, nothing dropped by a zero-tick frame) and the `PlaySession` driving the clock instead of `step(frame_delta)`; CPU tests with a fake clock; the physics sample unchanged.

### T002 - Gamepad
The vcpkg `gameinput` dependency (3.4.218, ADR-0027 section 2) used only in the platform's Windows source, default stick/button bindings, the circular dead zone, connection changes logged once, and running without gamepads when the runtime is missing; CPU tests through a fake device.

### T003 - Play integration, cursor capture and demo surface
Click-to-capture in a view, Escape releasing before stopping Play, release on Pause/Stop/focus loss/minimize/close, the ADR-0027 section 6 routing (ImGui and the orbit camera suspended while captured, only Escape and Ctrl+P live), and the Input panel.

### T004 - Real-editor acceptance
The live matrix below with real logs, the approved measurements and the required behavioural regressions. Bounded corrections only; no new mechanism. The gamepad scenario (V-GUI 2) needs a real gamepad; none existed on 2026-12-04, so it stays pending until one is available or the human dispositions it.

### T005 - Convergence and next reservation
Code vs Spec vs Plan vs Tasks/ADRs and the full DoD, the self-demo and the documentation-only M28 (0031 character controller) bundle with its own research/approval first task.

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

Routine source tasks use one relevant local Debug preset, affected behavioral tests and the task's actual changed-path editor smoke in the [native developer environment](../../../docs/setup/toolchain.md#exact-quality-commands) (an x64 Visual Studio developer shell is required for the build):

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-debug
ctest --preset msvc-debug --output-on-failure
```

Add local compiler/Release/sanitizer/analysis checks for affected configuration, memory/UB, diagnostic or performance risks (a new module, a new system library link and new public headers are such risks), recording the reason. Run clang-tidy locally on the changed translation units before Ready (`scripts/verify_quality.ps1 -Check Tidy -BuildDirectory build/clang-analysis -ChangedPathsFile <list>`): M26's T001 and T004 each lost a CI cycle to a Tidy finding. Do not run the ASan test binary without the LLVM runtime directory on the Windows `PATH`. Full current-head protected CI still runs the presets, Tidy, Format and the mandatory state/scope/gate. GUI-only behaviour is V-GUI.

### V-GUI — Real editor scenarios and logs

From the repository root, launch `& .\build\msvc-debug\editor\aurore_editor.exe [--project <dir>]` on real Vulkan hardware with validation enabled (use temp project copies so the repository is not written). Record revision, build, GPU/driver, OS, display scale, rendered extent, project folder, the gamepad model and connection, and settings state. Capture complete editor/stdout/stderr/Vulkan logs and inspect them through clean shutdown. Matrix:

1. Keyboard and mouse in Play: Play, capture the mouse, `move` follows WASD (diagonal not faster), `look` follows mouse motion without the cursor leaving the view, `jump` reports press/hold/release on the approved demo surface; Stop.
2. Gamepad in Play: the same three actions from the sticks and the face button, a resting stick reads zero, both devices together; disconnect and reconnect during Play without a crash, each change reported once.
3. Release: the cursor is released and visible on Stop, Pause, the approved release key and Alt+Tab (focus loss), and no key or button stays held after refocusing; recapture works.
4. Routing: while captured only the approved editor shortcuts act; outside capture typing in an ImGui field (an entity name) never drives an action; Ctrl+P and Escape keep their ADR-0026 behaviour as amended by T000.
5. Regression (in each tab, edit mode and Play): picking, gizmos and their keys, framing, orbit, undo/redo, duplicate, import, light and material authoring, the browser, the environment, resize, three minimize/restore cycles per tab, the collider outlines, Play/Pause/Step/Stop; the samples' keys still work.
6. Measurement: the approved scenarios, recorded with the exact environment (only what is actually measured).

Expected: all R1-R7 outcomes, no crash/assert/dangling access, clean actual Vulkan validation and no unexplained editor errors; deliberate diagnostics are retained and identified. Report only measurements actually performed. A scenario that needs a gamepad stays pending without one.

## Per-task evidence and terminal delivery

Follow [ADR-0015](../../../docs/decisions/ADR-0015-single-pr-task-delivery.md) (2026-10-15 amendments) and the [toolchain delivery record](../../../docs/setup/toolchain.md#one-pr-delivery-record). Each atomic task has one owned draft-to-Ready PR containing its code/contracts/local evidence; record the actual PR before final CI. Use truthful `[v]` pending-terminal snapshots only after actual required acceptance; native current-head CI and the exact-reviewed-head protected merge with owned cleanup are required before `[x]`. The delivery line (PR, heads, run id) is folded in by the next ordinary task's PR, never a bookkeeping PR.
