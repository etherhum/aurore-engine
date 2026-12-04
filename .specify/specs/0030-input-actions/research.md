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

## T000 research record (2026-12-04, main `6edab38`, accessed 2026-12-04)

Main re-verified the source baseline above against main `6edab38` (M26 complete) and read the official references below. Every cost is an unmeasured hypothesis.

### Source facts re-verified

- `platform::Application::run` calls `InputSystem::begin_frame()`, `Window::pump_events()`, then the frame callback with the measured delta; its own comment says there is no fixed-update/accumulator pattern (`engine/platform/include/aurore/platform/application.hpp`).
- `JoltPhysicsBackend::step(frame_delta)` owns the only fixed-step accumulator: it clamps the delta to 0.25 s and runs at most 15 ticks of 1/60 s, each submitting kinematic targets then one `PhysicsSystem::Update` (`engine/physics/jolt/src/jolt_physics_backend.cpp` lines 20-23 and 291-319). Nothing outside the backend can run code between two ticks, so a per-tick input snapshot (R5) and the M28 controller both need a tick owner outside `step`.
- `PlaySession` keeps a measurement-only mirror of that accumulator (`tick_accumulator_`, `editor/play_session.hpp`) for the session log line.
- The Win32 window has no `WM_INPUT`, focus-loss, `ClipCursor` or `ShowCursor` handling; the editor forwards every message to ImGui through `set_message_hook` first.
- Both installed Windows SDKs (10.0.26100.0 and 10.0.28000.0) contain `Xinput.h` and an older in-box `GameInput.h` with `gameinput.lib`. vcpkg's `gameinput` port is present at the manifest's pinned `builtin-baseline` (`b81cab7`) at version 3.4.218: it downloads Microsoft's `Microsoft.GameInput` NuGet package (header, import library) and installs `GameInputRedist.msi` under `tools`. The development machine already has the runtime (`System32\GameInput.dll`, `GameInputRedist.dll`, service `GameInputSvc`). Its version against the 3.4.218 API is not verified.
- The human has no gamepad on the development machine on 2026-12-04.

### Official references

- Microsoft, "Getting Started With XInput" (https://learn.microsoft.com/en-us/windows/win32/xinput/getting-started-with-xinput) and `XINPUT_GAMEPAD` (https://learn.microsoft.com/en-us/windows/desktop/api/xinput/ns-xinput-xinput_gamepad): sticks are signed 16-bit (-32768..32767), circular dead zones with defaults 7849 (left) and 8689 (right), the connection is the return value of `XInputGetState`, and empty slots should be polled only every few seconds.
- Microsoft GDK, "GameInput Installation for PC with NuGet" (https://learn.microsoft.com/en-us/gaming/gdk/_content/gc/input/overviews/input-nuget) and "GameInput versioning" (https://learn.microsoft.com/gaming/gdk/_content/gc/input/overviews/input-versioning): PC apps compile against the NuGet header/library and must install the redistributable (or newer) on the end-user machine; the installer never downgrades; the APIs stay backward compatible; Windows 10 19H1 or later. "GameInput PC v2.2" (https://developer.microsoft.com/en-us/games/articles/2025/09/gameinput-pc-update-adds-haptics-motion-and-more/) lists the broader device support.
- Microsoft, "Taking Advantage of High-Definition Mouse Movement" (https://docs.microsoft.com/windows/win32/dxtecharts/taking-advantage-of-high-dpi-mouse-movement) and "Using Raw Input" (https://learn.microsoft.com/en-au/windows/win32/inputdev/using-raw-input): `WM_INPUT` after `RegisterRawInputDevices` gives relative motion below one pixel and without pointer acceleration; `WM_MOUSEMOVE` loses sub-pixel motion.
- Microsoft, `ClipCursor` (https://learn.microsoft.com/en-us/windows/desktop/api/winuser/nf-winuser-clipcursor): the cursor is a shared resource; an application that confines it must release it (a null rectangle) before relinquishing control to another application.
- Unity Input System 1.18, "Optimize for fixed update" and "Select an update mode" (https://docs.unity3d.com/Packages/com.unity.inputsystem@1.18/manual/timing-optimize-fixed-update.html, https://docs.unity3d.com/Packages/com.unity.inputsystem@1.18/manual/timing-select-mode.html): fixed-update processing groups events by fixed step at the cost of latency; dynamic-update processing can miss or double discrete presses read in a fixed step. Unity Character Controller 1.2 "Input handling" (https://docs.unity3d.com/Packages/com.unity.charactercontroller@1.2/manual/input-handling.html): latch discrete presses since the last fixed update and reset after use. `Screen.lockCursor` (https://docs.unity.com/en-us/engine/6000.0/script-reference/unityengine/screen/lockcursor): the editor unlocks a locked cursor when Escape is pressed.
- Unreal Engine 5, "Enhanced Input" (https://dev.epicgames.com/documentation/en-us/unreal-engine/enhanced-input-in-unreal-engine): Input Actions, Mapping Contexts, Modifiers (the `UInputModifierDeadZone` remaps between a lower and upper threshold) and Triggers. "Playing and Simulating" (https://dev.epicgames.com/documentation/en-us/unreal-engine/playing-and-simulating-in-unreal-engine): the Play-in-Editor viewport takes the mouse on click; Shift+F1 returns it to the editor.
- Godot 4, `Input` (https://docs.godotengine.org/en/4.3/classes/class_input.html): actions from the project InputMap; `get_vector` with a dead zone; `MOUSE_MODE_CAPTURED` hides and locks the cursor and motion is read as relative events.

### Decision packet (options, recommendation, consequences)

Presented to the human on 2026-12-04 in two forms plus a hardware question (answers recorded in the [tasks receipt](tasks.md) and [ADR-0027](../../../docs/decisions/ADR-0027-input-actions.md)):

1. **Home.** (a) Devices in `aurore_platform` behind SDK-free headers and a new `aurore_input` module for actions (recommended; Unity's Input System package, Unreal's Enhanced Input plugin); (b) inside `aurore_simulation` (couples input to physics); (c) inside platform (game vocabulary in the OS layer).
2. **Gamepad backend.** (a) XInput (recommended: in the SDK, no redistributable; Xbox-compatible pads only); (b) GameInput (more devices; a NuGet dependency and a redistributable on user machines); (c) SDL3 (portable, a large dependency overlapping the window layer). The human chose (b).
3. **GameInput acquisition** (asked after the choice). (a) vcpkg `gameinput` 3.4.218 for gamepads only, mouse through Win32 Raw Input, the editor running without gamepads when the runtime is missing (recommended); (b) the SDK's older in-box header; (c) GameInput for keyboard and mouse too (no input at all without the runtime).
4. **Mouse capture.** (a) Click in the view captures, Escape releases first and stops Play second, Pause/Stop/focus loss always release (recommended; Unity editor); (b) Unreal's Shift+F1; (c) capture automatically at Play.
5. **Bindings.** (a) Fixed defaults in code (recommended); (b) a data file now (a new format).
6. **Ticks.** (a) One tick clock in `aurore_simulation` running input snapshot, (M28) character, then exactly one physics tick, with an additive one-tick backend call amending ADR-0013 (recommended; M28 needs it); (b) a mirrored clock in input (two clocks); (c) per frame only (fails R5).
7. **Routing.** (a) Keyboard/mouse drive actions only while captured, then only Escape and Ctrl+P reach the editor, ImGui ignores input and the orbit camera pauses; the gamepad drives actions while playing and not paused unless a text field is active (recommended); (b) the hovered view drives actions.
8. **Demo surface.** (a) An "Input" panel with live values, device and capture state (recommended); (b) move the selected kinematic entity.
9. **Validation.** CPU tests with a fake gamepad and recorded tick sequences; the live matrix with a real gamepad, pending while none is available.
