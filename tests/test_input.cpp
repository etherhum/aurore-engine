#include <aurore/platform/input.hpp>

#include <catch2/catch_test_macros.hpp>

using aurore::platform::InputSystem;
using aurore::platform::Key;
using aurore::platform::MouseButton;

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
