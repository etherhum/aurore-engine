# Research: 0030 - Input actions (M27 / Phase 13d-input)

Status: DRAFT (2026-12-04) — source facts and unselected options recorded by 0029:T005 so that T000 starts from a verified baseline. Nothing here is a decision or an approval; T000 re-verifies every fact against the then-current source and presents the options to the human.

## Source baseline (main `7599458`, 2026-12-04, after M26's T004)

- **Platform input is keys and an absolute mouse.** `engine/platform/include/aurore/platform/input.hpp` (146 lines): `enum class Key` lists 14 keys (W, A, S, D, G, H, J, K, Space, Escape, the four arrows; its comment says gamepad and an exhaustive keyboard are "added later, when a feature needs them"); `MouseButton` Left/Right/Middle; `InputState` is a per-frame snapshot (`is_down`, `was_pressed`, `was_released`, `is_mouse_down`, absolute `mouse_x`/`mouse_y` in client pixels, `mouse_scroll_delta`); `InputSystem::begin_frame()` clears the edges and the scroll once per frame before the pump. No gamepad, no relative mouse, no action, binding, dead zone or focus concept.
- **Win32 feed.** `engine/platform/src/win32_window.cpp` (240 lines): `WM_KEYDOWN/UP` (and the SYS variants) through `key_from_vk`, `WM_MOUSEMOVE` (client coordinates), the three button pairs and `WM_MOUSEWHEEL`. There is no `WM_INPUT` (raw input), `WM_KILLFOCUS`/`WM_ACTIVATE` handling, `SetCapture`, `ClipCursor` or `ShowCursor`: a key held while the window loses focus stays down until its key-up arrives. `Window::set_message_hook` (spec 0012) runs a raw hook first; the editor forwards every message to Dear ImGui's Win32 backend through it.
- **Editor input is mostly ImGui.** `editor/main.cpp` reads `InputState` for Escape (gated on `WantTextInput` and open popups; stops Play while playing, ADR-0026 section 5) and for the orbit camera (absolute-position deltas while a view panel is hovered: right drag orbits, middle drag pans, wheel zooms). Ctrl+Z/Y, Ctrl+D, Ctrl+P, F and the gizmo keys (T/E/R) are read through `ImGui::IsKeyPressed` behind the shortcut gate (ADR-0018 section 3). Samples read `was_pressed` for Escape and a few toggles.
- **The runtime context is Play (M26).** `editor/play_session.*` (ImGui-free) owns the runtime scene, a `physics::PhysicsBackend`, the `simulation::PhysicsSync` and the Play history; the editor calls `advance` once per frame with the frame delta and the backend's own accumulator runs 0-15 fixed 1/60 s ticks (0.25 s clamp). There is no per-tick callback for gameplay code yet: the ticks happen inside `PhysicsBackend::step`, so a per-tick input snapshot needs either a tick loop owned outside the backend or a per-tick hook (an `aurore_simulation` or backend-contract question for T000, ADR-0013's 1/60 s tick stands).
- **Modules.** `aurore_platform` links core and Win32; `aurore_simulation` links ecs, scene and physics (ADR-0026 section 1 expects the playable-character runtime systems, input among them, to live there, each with its own approval). The vcpkg manifest has no input or gamepad library; the Windows SDK in use provides XInput and Raw Input headers (availability of GameInput in the installed SDK is unverified).
- **Tests.** Platform input is covered by `tests/test_input.cpp` (pure `InputSystem` state transitions, no window); there is no fake gamepad or fake clock for input.

## Candidate options per decision area (unselected)

- **Home and API of actions.** (a) In `aurore_platform` next to `InputState` (lowest coupling to the editor, but mixes device mapping with gameplay vocabulary); (b) a new `aurore_input` module above platform (a clean public API; one more module); (c) inside `aurore_simulation` (where ADR-0026 expects the runtime systems; couples input to the simulation module). Action identity as an enum, a string name or a handle; the snapshot owned by the action layer or by the Play session.
- **Gamepad backend.** XInput (Windows SDK, Xbox-compatible pads, four slots, polling; no new third-party dependency, a system library link); GameInput (Microsoft's newer API, broader devices; redistributable and SDK availability to verify); Raw Input / HID (any device, needs per-device mapping); SDL3 (portable gamepad database, a large new dependency). Any library is its own approval.
- **Relative mouse and capture.** Raw Input `WM_INPUT` mouse deltas with `ClipCursor` and a hidden cursor (the common Windows game approach); recentring with `SetCursorPos` each frame (simpler, loses precision, fights ImGui); capture only while a mouse button is held. Release triggers: Stop, Pause, focus loss, Escape or another key (Escape currently stops Play), and a click to recapture.
- **Binding model.** Default bindings in code only (smallest); a data table in code with an override file (a new file format, a serialization gate); a per-project asset. Rebinding UI is a non-goal unless approved.
- **Snapshot and ticks.** Sample the devices once per frame and replay the same snapshot to every tick of the frame with edges consumed by the first tick; accumulate per-tick queues; split relative mouse across ticks or give it all to the first tick. Who calls the per-tick gameplay code (a tick loop in `aurore_simulation`, or the backend exposing ticks) is coupled to M28.
- **Routing in Play.** Gameplay reads actions only while the view has focus and the mouse is captured; ImGui keeps keyboard focus otherwise; which editor shortcuts stay live while captured (Ctrl+P, the release key) and whether the orbit camera is suspended in Play.
- **Demo surface.** A small ImGui "Input" panel in Play showing each action's live value and source device; or moving a selected kinematic entity by `move` (closer to M28, but gameplay-like); or a log line per jump. The panel is the least scope; the entity is the most visible.

## Known constraints and risks to carry

- ADR-0003: no Win32/XInput type in engine headers; the platform header stays SDK-free.
- A captured cursor must always be releasable (focus loss, Stop, an always-live key); a trapped cursor on a crash is a real usability risk (`ClipCursor` is cleared by the OS when the process exits, to verify).
- ImGui's Win32 backend also reads raw messages through the hook (and has its own gamepad navigation, disabled today); double handling must be avoided.
- Focus loss currently leaves keys held (no `WM_KILLFOCUS`); R2 requires clearing them.
- High-DPI and multi-monitor clipping (the live machine runs 2560x1440 at 176%).
- The physics tick lives inside `PhysicsBackend::step`; a per-tick input contract may require a tick-driving change that M28 also needs (the controller steps per tick). T000 should decide it once for both.
- Hardware: the live acceptance needs a real gamepad on the test machine; without one R3/R7 stay blocked, not green.

## Measurement scenarios (unmeasured hypotheses)

- Input latency from device to the action snapshot is expected to be at most one frame plus one tick; not measured, and no mechanism to measure it exists (TD-0007 notes the absence of a committed frame-timing hook).
- Gamepad polling cost per frame is expected to be negligible; measure only if T000 approves a mechanism.
