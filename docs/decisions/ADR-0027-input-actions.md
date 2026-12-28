# ADR-0027: Input actions (M27)

Status: ACCEPTED (2026-12-04) — architecture of feature 0030 only. Implementation, acceptance and delivery belong to the [0030 task ledger](../../.specify/specs/0030-input-actions/tasks.md); nothing here is observed behaviour.
Approval evidence: the human's answers to the 0030:T000 decision forms on 2026-12-04, recorded exactly in the 0030 T000 receipt: home "New input module (Recommended)"; gamepad "GameInput"; GameInput acquisition "vcpkg port, mouse via Win32 (Recommended)"; mouse lock "Click; Escape releases (Recommended)"; bindings "Fixed defaults for now (Recommended)"; ticks "One tick clock in simulation (Recommended)"; routing "Captured = game (Recommended)"; demo "Input panel (Recommended)"; hardware "No gamepad yet".
Amends: [ADR-0013](ADR-0013-physics-foundation-integration.md) (the fixed 1/60 s tick, its 0.25 s clamp and 15-tick cap stay, but their owner moves from inside `PhysicsBackend::step` to a simulation tick clock; the backend gains an additive one-tick call), [ADR-0026](ADR-0026-editor-play-stop.md) sections 4 and 5 (the Play session drives the simulation tick clock; Escape in Play releases a captured mouse before it stops Play). Adds one third-party dependency under [ADR-0002](ADR-0002-build-and-dependencies.md) (vcpkg `gameinput`). Builds on [ADR-0003](ADR-0003-renderer-rhi-abstraction.md)'s principle (no SDK type in engine headers), [ADR-0018](ADR-0018-editor-authoring-essentials.md) section 3 (the shortcut gate) and [ADR-0024](ADR-0024-playable-character-priority.md) (M27 is the third stage of the playable-character block).

## Context

The engine reads 14 keys, three mouse buttons, the absolute cursor position and the wheel through `platform::InputSystem`, one snapshot per frame. There is no gamepad, relative mouse, cursor capture, focus-loss handling or action concept, and the physics ticks run inside `PhysicsBackend::step`, so no code can run between two ticks. M27 must deliver named move/look/jump actions from keyboard, mouse and a gamepad, with cursor capture, read once per fixed tick, without breaking the editor's own input. Source facts of main `6edab38` and the official references are in the [0030 research record](../../.specify/specs/0030-input-actions/research.md#t000-research-record-2026-12-04-main-6edab38-accessed-2026-12-04).

## Problem

Where actions live and what their API is; which gamepad technology and how it is obtained; how relative mouse and capture work and are always released; how bindings are defined; how input reaches each fixed tick; how editor and game share the keyboard and mouse in Play; how the stage is shown before a character exists.

## Options

Per decision area, the options, recommendation and costs (unmeasured hypotheses) are in the research record's "Decision packet". Unity's Input System and Unreal's Enhanced Input are separate layers above the platform that map devices to named actions with dead-zone processing; Godot keeps actions in a project InputMap. Unity's editor releases a locked cursor on Escape; Unreal's Play-in-Editor takes the mouse on click and returns it with Shift+F1.

## Decision

1. **Home.** The platform layer gains the raw devices behind SDK-free headers: relative mouse motion from Win32 Raw Input (`WM_INPUT` after `RegisterRawInputDevices`), focus-loss clearing (no key or button stays held after the window loses focus), cursor capture and release, and a gamepad state. A new engine module `engine/input` (target `aurore_input`, namespace `aurore::input`) links `core` and `platform` only and turns device state into named actions: `move` and `look` (two-axis values) and `jump` (pressed, held, released). No ECS, physics, editor or ImGui concept in it. It is added to the `aurore_engine` umbrella.
2. **Gamepad through GameInput.** Gamepads are read through Microsoft GameInput obtained from vcpkg's `gameinput` port (version 3.4.218 at the pinned baseline, Microsoft's `Microsoft.GameInput` NuGet package), used only inside the platform's Windows source. GameInput is used for gamepads only; keyboard and mouse stay on Win32 messages and Raw Input. If the GameInput runtime is missing or fails to initialize, the editor and samples keep running without gamepads and log it once. Gamepad connection and disconnection are reported once each. A circular dead zone makes a resting stick read zero. End-user distribution of `GameInputRedist.msi` is out of scope until a standalone runtime or installer exists (recorded as a consequence).
3. **Mouse capture.** In Play, a click in a view captures the mouse: the cursor is hidden and confined to that view (`ClipCursor`, `ShowCursor`) and Raw Input motion drives `look`. Escape while captured releases the capture; Escape while not captured stops Play (ADR-0026). Pause, Stop, focus loss (Alt+Tab), minimizing and closing always release, and the platform releases the clip rectangle whenever the window deactivates, so the cursor can never stay trapped or hidden.
4. **Bindings.** Fixed defaults in code: `move` from W/A/S/D (diagonals normalized to length 1) and the left stick; `look` from relative mouse motion and the right stick; `jump` from Space and the bottom face button. Both devices drive the same actions at once. No binding file, rebinding or user setting in M27; each is a future approval.
5. **One tick clock in `aurore_simulation`.** A simulation tick clock owns the fixed step that ADR-0013 defined (1/60 s ticks, frame delta clamped to 0.25 s, at most 15 ticks per frame). For each tick it takes one action snapshot, runs the per-tick systems (none in M27; the M28 controller later), then advances physics by exactly one tick through an additive `PhysicsBackend` one-tick call (the existing `step(frame_delta)` stays for callers that do not use the clock, such as the physics sample). The snapshot rules: a press reaches exactly one tick even when it starts and ends between two ticks; a held input reads held on every tick; relative mouse motion accumulated since the previous tick is consumed by the next tick, so it is neither lost nor counted twice; a frame that runs no tick keeps its input for the next one. The `PlaySession` drives the clock and its measurement mirror of the backend accumulator is replaced by the clock's own tick count.
6. **Routing in Play.** Keyboard and mouse drive actions only while the mouse is captured. While captured, only Escape and Ctrl+P act on the editor, ImGui receives no mouse or keyboard input, and the orbit camera is suspended. The gamepad drives actions whenever Play runs and is not paused, except while an ImGui text field has keyboard focus. Outside Play, and in Play without capture, the editor's input works exactly as before (ADR-0018 section 3).
7. **Demo surface.** An editor "Input" panel, shown in Play, displays live `move` and `look` values, `jump` pressed/held/released, the device that last drove each action, the gamepad connection and the capture state. It is a debug view, ImGui-only; the state it shows comes from the ImGui-free action layer.
8. **Validation.** CPU tests, window-free and ImGui-free: binding resolution, diagonal normalization, the dead zone, combining devices, the R5 tick rules over recorded sequences with a fake clock, focus loss, capture/release state transitions and connection changes through a fake gamepad, and the one-tick backend call against `step`. Live V-GUI per the 0030 plan; every gamepad scenario stays pending until the human has a gamepad (none on 2026-12-04), never reported as passed.

## Consequences

- One engine module (`aurore_input`) and public headers are added; the platform layer gains Raw Input, focus handling, capture and a gamepad backend; `PhysicsBackend` gains an additive one-tick call (ADR-0013 amendment); `aurore_simulation` gains the tick clock.
- A new third-party dependency (vcpkg `gameinput`, a downloaded NuGet package) enters the manifest; CI builds against it but never needs the runtime (fake gamepad in tests). A future standalone game must ship or require `GameInputRedist.msi`.
- Escape in Play has two steps when the mouse is captured.
- Gamepad acceptance cannot complete until hardware is available; M27 can converge only with that scenario either observed or explicitly dispositioned by the human.
- Implementation split (0030 tasks, re-split by T000): T001 the action layer with keyboard, Raw Input relative mouse and focus loss; T001a the simulation tick clock, the one-tick backend call and the per-tick snapshot rules; T002 GameInput gamepads; T003 Play integration, capture and release, routing and the Input panel; T004 live acceptance; T005 convergence and the M28 handoff.

## Rejected alternatives

- Actions inside `aurore_simulation` (ties input to physics) or inside the platform layer (game vocabulary in the OS layer).
- XInput (the recommendation; not selected: the human chose GameInput's broader device support), SDL3 (a large dependency overlapping the window layer), the SDK's older in-box GameInput header (an API Microsoft is replacing), GameInput for keyboard and mouse (no input at all without the runtime).
- Unreal's Shift+F1 release and automatic capture at Play.
- A binding data file now (a new format before rebinding is needed).
- A mirrored tick counter in input (two clocks that can disagree) and per-frame-only input (fails R5).
- Keyboard routing by hovered view (WASD would reach editor shortcuts and fields).
- Moving the selected entity as the demo (gameplay code that M28 replaces).

## Future reconsideration criteria

- A rebinding UI or per-project bindings: a binding data format with its own approval.
- A standalone runtime or installer: GameInput redistributable packaging, or reconsider XInput as a no-install fallback.
- Gamepad acceptance blocked for long or a device GameInput reads badly: revisit the backend.
- More actions or contexts (menus, vehicles): Unreal-style mapping contexts with priorities.
- Measured input latency matters: process input closer to each tick.

## Convergence notes (0030:T005, 2026-12-04)

As built, with no deviation from the decisions above: the platform layer reads Raw Input relative mouse motion, clears held input on focus loss and confines/hides the cursor behind SDK-free headers (`capture_cursor`, `release_cursor`, released by the window itself on deactivation, resize, move and close), and the new `aurore_input` module (core and platform only) resolves `move`, `look` and `jump` with the fixed default bindings (T001, PR#175); `simulation::TickClock` owns the 1/60 s step with the backend's arithmetic and hands each tick one action snapshot, and `PhysicsBackend::step_one_tick` advances one tick bit-identically to `step` (T001a, PR#176); GameInput gamepads (vcpkg `gameinput` 3.4.218, private to `aurore_platform`) feed both sticks and the bottom face button with the circular 0.24 dead zone, connection changes logged once (T002, PR#177); the ImGui-free `editor/play_input.*` implements click-to-capture, every release path, the routing and the Input panel model, drawn by `editor/input_panel.*` (T003, PR#178). T004 (PR#179) proved V-GUI 1-6 live with a PS5 DualSense over USB, which GameInput reads as a gamepad, so section 8's pending gamepad scenario is observed, not dispositioned; the human reports intermittent stick drift on that pad, absorbed by the dead zone in the runs. No measurement was approved or performed (section 8); `PlaySession::run_tick` holds the per-tick slot section 5 reserves for the M28 controller.

## Amendment (2026-12-04, ADR-0028)

[ADR-0028](ADR-0028-character-controller.md) (human-approved in 0031:T000) fills the per-tick slot of section 5 with `simulation::CharacterSystem`, which reads `move` and `jump` from each tick's snapshot (jump on its pressed edge); `look` stays unused until M29. Actions, bindings, capture and routing are unchanged.

## Amendment (2026-12-04, ADR-0029)

[ADR-0029](ADR-0029-character-camera.md) (human-approved in 0032:T000) gives `look` its consumer: the per-tick `simulation::CameraSystem` turns each tick's `look` delta into yaw and pitch with the camera's `sensitivity` (radians per count, for both devices alike). Actions, bindings, capture, release and routing are unchanged. Not yet implemented (0032 T002).

## Amendment (2026-12-28, ADR-0057)

[ADR-0057](ADR-0057-skeletal-animation.md) Decision 6 adds the action `run`, as implemented in 0054:T005: it is held with either Shift key or the east face button (B on an Xbox pad), on both platforms, in scenarios and in the Input panel. Like `move` it is a state: every tick reads the latest frame's value, and either device holds it.
