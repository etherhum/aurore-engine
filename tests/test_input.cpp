#include <aurore/platform/input.hpp>

#include <catch2/catch_test_macros.hpp>

using aurore::platform::GamepadAxis;
using aurore::platform::GamepadButton;
using aurore::platform::GamepadChange;
using aurore::platform::GamepadReading;
using aurore::platform::InputSystem;
using aurore::platform::Key;
using aurore::platform::MouseButton;

namespace {

// A fake gamepad (spec 0030 T002): the readings a backend would poll.
GamepadReading pad(bool south = false, float left_x = 0.0F, float left_y = 0.0F) {
    GamepadReading reading;
    reading.connected = true;
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftX)] = left_x;
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftY)] = left_y;
    reading.buttons[static_cast<std::size_t>(GamepadButton::South)] = south;
    return reading;
}

} // namespace

TEST_CASE("InputSystem tracks key down/up transitions", "[input]") {
    InputSystem input;

    input.begin_frame();
    input.on_key_event(Key::W, true);

    REQUIRE(input.state().is_down(Key::W));
    REQUIRE(input.state().was_pressed(Key::W));
    REQUIRE_FALSE(input.state().was_released(Key::W));

    // Next frame: still down, but no longer freshly "pressed".
    input.begin_frame();
    REQUIRE(input.state().is_down(Key::W));
    REQUIRE_FALSE(input.state().was_pressed(Key::W));

    input.on_key_event(Key::W, false);
    REQUIRE_FALSE(input.state().is_down(Key::W));
    REQUIRE(input.state().was_released(Key::W));
}

TEST_CASE("InputSystem tracks mouse position and buttons", "[input]") {
    InputSystem input;

    input.on_mouse_move(12.0F, 34.0F);
    REQUIRE(input.state().mouse_x() == 12.0F);
    REQUIRE(input.state().mouse_y() == 34.0F);

    input.on_mouse_button(MouseButton::Left, true);
    REQUIRE(input.state().is_mouse_down(MouseButton::Left));
    REQUIRE_FALSE(input.state().is_mouse_down(MouseButton::Right));

    input.on_mouse_button(MouseButton::Left, false);
    REQUIRE_FALSE(input.state().is_mouse_down(MouseButton::Left));
}

TEST_CASE("InputSystem accumulates relative mouse motion per frame, apart from the cursor",
          "[input]") {
    InputSystem input;

    input.begin_frame();
    input.on_mouse_move(5.0F, 5.0F);
    input.on_mouse_relative(3.0F, -2.0F);
    input.on_mouse_relative(4.5F, 1.0F);
    // The cursor pinned at a window edge: no absolute change, motion still counts.
    input.on_mouse_move(5.0F, 5.0F);
    input.on_mouse_relative(10.0F, 0.0F);

    REQUIRE(input.state().mouse_delta_x() == 17.5F);
    REQUIRE(input.state().mouse_delta_y() == -1.0F);
    REQUIRE(input.state().mouse_x() == 5.0F);
    REQUIRE(input.state().mouse_y() == 5.0F);

    // The next frame starts from zero motion.
    input.begin_frame();
    REQUIRE(input.state().mouse_delta_x() == 0.0F);
    REQUIRE(input.state().mouse_delta_y() == 0.0F);
}

TEST_CASE("InputSystem focus loss releases every held key and mouse button", "[input]") {
    InputSystem input;

    input.begin_frame();
    input.on_key_event(Key::W, true);
    input.on_key_event(Key::Space, true);
    input.on_mouse_button(MouseButton::Right, true);
    input.on_mouse_move(40.0F, 60.0F);

    input.begin_frame();
    input.on_focus_lost();

    REQUIRE_FALSE(input.state().is_down(Key::W));
    REQUIRE_FALSE(input.state().is_down(Key::Space));
    REQUIRE(input.state().was_released(Key::W));
    REQUIRE(input.state().was_released(Key::Space));
    // A key that was not held does not report a release.
    REQUIRE_FALSE(input.state().was_released(Key::D));
    REQUIRE_FALSE(input.state().is_mouse_down(MouseButton::Right));
    REQUIRE(input.state().mouse_x() == 40.0F);

    // After refocusing nothing is held, and a new press works normally.
    input.begin_frame();
    REQUIRE_FALSE(input.state().is_down(Key::W));
    REQUIRE_FALSE(input.state().was_released(Key::W));
    input.on_key_event(Key::W, true);
    REQUIRE(input.state().was_pressed(Key::W));
}

TEST_CASE("InputSystem reports each gamepad connection change once", "[input][gamepad]") {
    InputSystem input;
    REQUIRE_FALSE(input.state().gamepad_connected());

    // No gamepad: polls keep reading nothing and report nothing.
    for (int frame = 0; frame < 3; ++frame) {
        input.begin_frame();
        REQUIRE(input.on_gamepad(GamepadReading{}) == GamepadChange::None);
    }

    input.begin_frame();
    REQUIRE(input.on_gamepad(pad()) == GamepadChange::Connected);
    REQUIRE(input.state().gamepad_connected());
    for (int frame = 0; frame < 3; ++frame) {
        input.begin_frame();
        REQUIRE(input.on_gamepad(pad(frame == 1, 0.5F)) == GamepadChange::None);
    }

    input.begin_frame();
    REQUIRE(input.on_gamepad(GamepadReading{}) == GamepadChange::Disconnected);
    REQUIRE_FALSE(input.state().gamepad_connected());
    input.begin_frame();
    REQUIRE(input.on_gamepad(GamepadReading{}) == GamepadChange::None);

    // Reconnecting is reported again, once.
    input.begin_frame();
    REQUIRE(input.on_gamepad(pad()) == GamepadChange::Connected);
    input.begin_frame();
    REQUIRE(input.on_gamepad(pad()) == GamepadChange::None);
}

TEST_CASE("InputSystem tracks gamepad buttons and sticks per poll", "[input][gamepad]") {
    InputSystem input;

    input.begin_frame();
    input.on_gamepad(pad(true, 0.25F, -0.75F));
    REQUIRE(input.state().is_gamepad_down(GamepadButton::South));
    REQUIRE(input.state().was_gamepad_pressed(GamepadButton::South));
    REQUIRE_FALSE(input.state().was_gamepad_released(GamepadButton::South));
    REQUIRE(input.state().gamepad_axis(GamepadAxis::LeftX) == 0.25F);
    REQUIRE(input.state().gamepad_axis(GamepadAxis::LeftY) == -0.75F);
    REQUIRE(input.state().gamepad_axis(GamepadAxis::RightX) == 0.0F);

    // Held: no new edge; begin_frame clears the previous one.
    input.begin_frame();
    input.on_gamepad(pad(true));
    REQUIRE(input.state().is_gamepad_down(GamepadButton::South));
    REQUIRE_FALSE(input.state().was_gamepad_pressed(GamepadButton::South));
    REQUIRE(input.state().gamepad_axis(GamepadAxis::LeftX) == 0.0F);

    input.begin_frame();
    input.on_gamepad(pad(false));
    REQUIRE_FALSE(input.state().is_gamepad_down(GamepadButton::South));
    REQUIRE(input.state().was_gamepad_released(GamepadButton::South));

    input.begin_frame();
    input.on_gamepad(pad(false));
    REQUIRE_FALSE(input.state().was_gamepad_released(GamepadButton::South));
}

TEST_CASE("InputSystem releases the gamepad on disconnection and focus loss", "[input][gamepad]") {
    InputSystem input;
    input.begin_frame();
    input.on_gamepad(pad(true, 1.0F, 1.0F));

    // Unplugged while held: released once, sticks at zero.
    input.begin_frame();
    input.on_gamepad(GamepadReading{});
    REQUIRE_FALSE(input.state().is_gamepad_down(GamepadButton::South));
    REQUIRE(input.state().was_gamepad_released(GamepadButton::South));
    REQUIRE(input.state().gamepad_axis(GamepadAxis::LeftX) == 0.0F);
    REQUIRE(input.state().gamepad_axis(GamepadAxis::LeftY) == 0.0F);

    // Focus loss with the pad held: released, sticks at zero, still connected.
    input.begin_frame();
    input.on_gamepad(pad(true, -1.0F, 0.0F));
    input.begin_frame();
    input.on_focus_lost();
    REQUIRE(input.state().gamepad_connected());
    REQUIRE_FALSE(input.state().is_gamepad_down(GamepadButton::South));
    REQUIRE(input.state().was_gamepad_released(GamepadButton::South));
    REQUIRE(input.state().gamepad_axis(GamepadAxis::LeftX) == 0.0F);
}