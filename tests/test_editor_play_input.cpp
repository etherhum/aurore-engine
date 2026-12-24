// Spec 0030-input-actions T003 (ADR-0027 sections 3, 6 and 7): the editor's Play input rules -
// click-to-capture, every release, Escape releasing before it stops Play, which devices drive
// the actions, Ctrl+P while captured and the Input panel's model. ImGui-free and window-free.

#include <aurore/input/actions.hpp>
#include <aurore/platform/input.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>

#include "../editor/play_input.hpp"

using aurore::editor::ActionDevice;
using aurore::editor::ActionRouting;
using aurore::editor::CaptureFrame;
using aurore::editor::CaptureRelease;
using aurore::editor::CaptureUpdate;
using aurore::editor::FrameActions;
using aurore::editor::InputPanelModel;
using aurore::editor::kShortcutKey;
using aurore::editor::PlayMouseCapture;
using aurore::platform::GamepadAxis;
using aurore::platform::GamepadButton;
using aurore::platform::GamepadReading;
using aurore::platform::InputSystem;
using aurore::platform::Key;

namespace {

// Play running, focused, the window holding the capture.
CaptureFrame running() {
    return CaptureFrame{.playing = true,
                        .paused = false,
                        .focused = true,
                        .minimized = false,
                        .escape_pressed = false,
                        .window_captured = true};
}

PlayMouseCapture captured_capture() {
    PlayMouseCapture capture;
    REQUIRE(capture.click_in_view(running()));
    REQUIRE(capture.captured());
    return capture;
}

GamepadReading pad(float left_y, bool south) {
    GamepadReading reading;
    reading.connected = true;
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftY)] = left_y;
    reading.buttons[static_cast<std::size_t>(GamepadButton::South)] = south;
    return reading;
}

} // namespace

TEST_CASE("A click in a view captures only while Play runs", "[editor][play_input]") {
    PlayMouseCapture edit_mode;
    CaptureFrame frame = running();
    frame.playing = false;
    REQUIRE_FALSE(edit_mode.click_in_view(frame));
    REQUIRE_FALSE(edit_mode.captured());

    PlayMouseCapture paused;
    frame = running();
    frame.paused = true;
    REQUIRE_FALSE(paused.click_in_view(frame));

    PlayMouseCapture unfocused;
    frame = running();
    frame.focused = false;
    REQUIRE_FALSE(unfocused.click_in_view(frame));

    PlayMouseCapture minimized;
    frame = running();
    frame.minimized = true;
    REQUIRE_FALSE(minimized.click_in_view(frame));

    PlayMouseCapture capture = captured_capture();
    // A second click while captured does nothing more.
    REQUIRE_FALSE(capture.click_in_view(running()));
    REQUIRE(capture.captured());

    // A refused window capture leaves nothing captured.
    capture.capture_failed();
    REQUIRE_FALSE(capture.captured());
}

TEST_CASE("Escape releases the capture first and then stops Play", "[editor][play_input]") {
    PlayMouseCapture capture = captured_capture();

    CaptureFrame frame = running();
    frame.escape_pressed = true;
    const CaptureUpdate first = capture.begin_frame(frame);
    REQUIRE(first.release == CaptureRelease::Escape);
    REQUIRE(first.escape_consumed);
    REQUIRE_FALSE(capture.captured());

    // The next Escape is not consumed: Main stops Play with it (ADR-0026).
    const CaptureUpdate second = capture.begin_frame(frame);
    REQUIRE(second.release == CaptureRelease::None);
    REQUIRE_FALSE(second.escape_consumed);

    // Recapture works after a release.
    REQUIRE(capture.click_in_view(running()));
}

TEST_CASE("Pause, Stop, focus loss, minimize and the window always release",
          "[editor][play_input]") {
    struct Case {
        CaptureFrame frame;
        CaptureRelease expected;
    };
    CaptureFrame stopped = running();
    stopped.playing = false;
    CaptureFrame paused = running();
    paused.paused = true;
    CaptureFrame unfocused = running();
    unfocused.focused = false;
    CaptureFrame minimized = running();
    minimized.minimized = true;
    CaptureFrame window_lost = running();
    window_lost.window_captured = false;

    for (const Case& test :
         {Case{stopped, CaptureRelease::Stopped}, Case{paused, CaptureRelease::Paused},
          Case{unfocused, CaptureRelease::FocusLost}, Case{minimized, CaptureRelease::Minimized},
          Case{window_lost, CaptureRelease::WindowLost}}) {
        PlayMouseCapture capture = captured_capture();
        // Escape pressed in the same frame is still consumed: it never also stops Play or closes
        // the editor (Play stopped by Ctrl+P earlier in that frame, for example).
        CaptureFrame frame = test.frame;
        frame.escape_pressed = true;
        const CaptureUpdate update = capture.begin_frame(frame);
        REQUIRE(update.release == test.expected);
        REQUIRE(update.escape_consumed);
        REQUIRE_FALSE(capture.captured());
        // Released once: the next frame reports nothing, and its Escape is not consumed.
        const CaptureUpdate next = capture.begin_frame(frame);
        REQUIRE(next.release == CaptureRelease::None);
        REQUIRE_FALSE(next.escape_consumed);
    }

    // A captured, running, focused frame without Escape keeps the capture.
    PlayMouseCapture capture = captured_capture();
    REQUIRE(capture.begin_frame(running()).release == CaptureRelease::None);
    REQUIRE(capture.captured());
}

TEST_CASE("Keyboard and mouse drive actions only while captured, the gamepad while running",
          "[editor][play_input]") {
    const ActionRouting captured = aurore::editor::route_actions(true, true, false, false);
    REQUIRE(captured.keyboard_mouse);
    REQUIRE(captured.gamepad);

    const ActionRouting free_cursor = aurore::editor::route_actions(false, true, false, false);
    REQUIRE_FALSE(free_cursor.keyboard_mouse);
    REQUIRE(free_cursor.gamepad);

    const ActionRouting typing = aurore::editor::route_actions(false, true, false, true);
    REQUIRE_FALSE(typing.keyboard_mouse);
    REQUIRE_FALSE(typing.gamepad);

    const ActionRouting paused = aurore::editor::route_actions(true, true, true, false);
    REQUIRE_FALSE(paused.keyboard_mouse);
    REQUIRE_FALSE(paused.gamepad);

    const ActionRouting edit_mode = aurore::editor::route_actions(false, false, false, false);
    REQUIRE_FALSE(edit_mode.keyboard_mouse);
    REQUIRE_FALSE(edit_mode.gamepad);
}

TEST_CASE("Routed frame actions ignore unrouted devices", "[editor][play_input]") {
    InputSystem input;
    input.begin_frame();
    input.on_key_event(Key::W, true);
    input.on_key_event(Key::Space, true);
    input.on_mouse_relative(5.0F, 0.0F);
    input.on_gamepad(pad(-1.0F, false));

    // Not captured (typing WASD in the editor): only the gamepad moves, backwards.
    const FrameActions free_cursor = aurore::editor::resolve_frame_actions(
        input.state(), aurore::editor::route_actions(false, true, false, false), 1.0F / 60.0F);
    REQUIRE(free_cursor.combined.move.y == Catch::Approx(-1.0F));
    REQUIRE(free_cursor.combined.look.x == 0.0F);
    REQUIRE_FALSE(free_cursor.combined.jump.held);

    // Captured: both devices; W and the stick cancel, Space jumps, the mouse looks.
    const FrameActions both = aurore::editor::resolve_frame_actions(
        input.state(), aurore::editor::route_actions(true, true, false, false), 1.0F / 60.0F);
    REQUIRE(both.combined.move.y == Catch::Approx(0.0F));
    REQUIRE(both.combined.look.x == 5.0F);
    REQUIRE(both.combined.jump.pressed);

    // Nothing routed: nothing at all.
    const FrameActions none = aurore::editor::resolve_frame_actions(
        input.state(), ActionRouting{.keyboard_mouse = false, .gamepad = false}, 1.0F / 60.0F);
    REQUIRE(none.combined.move.y == 0.0F);
    REQUIRE_FALSE(none.combined.jump.held);
}

TEST_CASE("Play's shortcut is read from the platform keys while captured", "[editor][play_input]") {
    InputSystem input;
    input.begin_frame();
    input.on_key_event(Key::P, true);
    REQUIRE_FALSE(aurore::editor::captured_play_shortcut(input.state())); // P alone

    input.begin_frame();
    input.on_key_event(Key::P, false);
    input.on_key_event(kShortcutKey, true);
    REQUIRE_FALSE(aurore::editor::captured_play_shortcut(input.state())); // Ctrl or Cmd alone

    input.begin_frame();
    input.on_key_event(Key::P, true);
    REQUIRE(aurore::editor::captured_play_shortcut(input.state()));

    // Held, not pressed again: once.
    input.begin_frame();
    REQUIRE_FALSE(aurore::editor::captured_play_shortcut(input.state()));

    // The modifier of the other system does nothing.
    InputSystem other;
    other.begin_frame();
    other.on_key_event(kShortcutKey == Key::Command ? Key::Control : Key::Command, true);
    other.on_key_event(Key::P, true);
    REQUIRE_FALSE(aurore::editor::captured_play_shortcut(other.state()));
}

TEST_CASE("Input panel model keeps the last device and jump edges", "[editor][play_input]") {
    InputPanelModel model;
    REQUIRE(model.move_device() == ActionDevice::None);

    FrameActions keyboard;
    keyboard.keyboard_mouse.move = {.x = 0.0F, .y = 1.0F};
    keyboard.keyboard_mouse.look = {.x = 3.0F, .y = 0.0F};
    keyboard.keyboard_mouse.jump = {.held = true, .pressed = true, .released = false};
    keyboard.combined = keyboard.keyboard_mouse;
    model.add_frame(keyboard);
    REQUIRE(model.move_device() == ActionDevice::KeyboardMouse);
    REQUIRE(model.look_device() == ActionDevice::KeyboardMouse);
    REQUIRE(model.jump_device() == ActionDevice::KeyboardMouse);
    REQUIRE(model.jump_presses() == 1);
    REQUIRE(model.latest().move.y == 1.0F);

    // An idle frame keeps the devices; a release is counted.
    FrameActions released;
    released.keyboard_mouse.jump = {.held = false, .pressed = false, .released = true};
    released.combined = released.keyboard_mouse;
    model.add_frame(released);
    REQUIRE(model.move_device() == ActionDevice::KeyboardMouse);
    REQUIRE(model.jump_releases() == 1);
    REQUIRE(model.latest().move.y == 0.0F);

    FrameActions gamepad;
    gamepad.gamepad.move = {.x = 0.5F, .y = 0.0F};
    gamepad.combined = gamepad.gamepad;
    model.add_frame(gamepad);
    REQUIRE(model.move_device() == ActionDevice::Gamepad);
    REQUIRE(model.look_device() == ActionDevice::KeyboardMouse);

    model.clear();
    REQUIRE(model.move_device() == ActionDevice::None);
    REQUIRE(model.jump_presses() == 0);
}
