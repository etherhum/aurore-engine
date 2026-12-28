// SDL's events and units as the portable platform events (spec 0047 R4, 0047:T009): physical
// keys, text, pixels on a Retina display and stick axes. Pure functions, no SDL state.

#include <aurore/platform/events.hpp>
#include <aurore/platform/input.hpp>

#include <SDL3/SDL_mouse.h>
#include <catch2/catch_test_macros.hpp>
#include <variant>
#include <vector>

#include "sdl_events.hpp"

using namespace aurore::platform;

namespace {

std::vector<WindowEvent> translate(const SDL_Event& event, float pixel_scale = 1.0F) {
    std::vector<WindowEvent> events;
    sdl::translate_input(event, pixel_scale,
                         [&events](const WindowEvent& portable) { events.push_back(portable); });
    return events;
}

SDL_Event text_event(const char* text) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = text;
    return event;
}

} // namespace

TEST_CASE("SDL key events carry the physical key", "[platform][sdl]") {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_W;
    event.key.key = SDLK_Z; // what a French layout types with it
    event.key.down = true;
    const auto events = translate(event);
    REQUIRE(events.size() == 1);
    CHECK(std::get<KeyEvent>(events[0]).key == Key::W);
    CHECK(std::get<KeyEvent>(events[0]).down);

    event.type = SDL_EVENT_KEY_UP;
    event.key.down = false;
    CHECK_FALSE(std::get<KeyEvent>(translate(event).at(0)).down);

    CHECK(sdl::key_from_scancode(SDL_SCANCODE_LCTRL) == Key::Control);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_RCTRL) == Key::Control);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_LGUI) == Key::Command);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_RGUI) == Key::Command);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_LSHIFT) == Key::Shift);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_RSHIFT) == Key::Shift);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_ESCAPE) == Key::Escape);
    CHECK(sdl::key_from_scancode(SDL_SCANCODE_F1) == Key::Unknown);
}

TEST_CASE("SDL text becomes one event per Unicode scalar value", "[platform][sdl]") {
    std::u32string text;
    for (const WindowEvent& event : translate(text_event("z\u00E9\U0001F600"))) {
        text += std::get<TextEvent>(event).code_point;
    }
    CHECK(text == U"z\u00E9\U0001F600");
    CHECK(translate(text_event("")).empty());
    CHECK(translate(text_event(nullptr)).empty());
}

TEST_CASE("SDL pointer positions become pixels once", "[platform][sdl]") {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 100.5F;
    event.motion.y = 20.0F;
    event.motion.xrel = 3.0F;
    event.motion.yrel = -2.0F;
    const auto events = translate(event, 2.0F);
    REQUIRE(events.size() == 2);
    CHECK(std::get<PointerMoveEvent>(events[0]).x == 201.0F);
    CHECK(std::get<PointerMoveEvent>(events[0]).y == 40.0F);
    // Relative motion is the mouse's own: no display scale.
    CHECK(std::get<RelativeMotionEvent>(events[1]).dx == 3.0F);
    CHECK(std::get<RelativeMotionEvent>(events[1]).dy == -2.0F);

    // The way back, for the capture rectangle.
    const SDL_Rect retina = sdl::to_window_coordinates(200, 100, 640, 360, 2.0F);
    CHECK(retina.x == 100);
    CHECK(retina.y == 50);
    CHECK(retina.w == 320);
    CHECK(retina.h == 180);
    const SDL_Rect thin = sdl::to_window_coordinates(0, 0, 1, 1, 4.0F);
    CHECK(thin.w == 1);
    CHECK(thin.h == 1);
}

TEST_CASE("SDL mouse buttons and wheel", "[platform][sdl]") {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.down = true;
    event.button.button = SDL_BUTTON_RIGHT;
    CHECK(std::get<PointerButtonEvent>(translate(event).at(0)).button == MouseButton::Right);
    event.button.button = SDL_BUTTON_MIDDLE;
    CHECK(std::get<PointerButtonEvent>(translate(event).at(0)).button == MouseButton::Middle);
    event.button.button = SDL_BUTTON_LEFT;
    CHECK(std::get<PointerButtonEvent>(translate(event).at(0)).button == MouseButton::Left);
    event.button.button = SDL_BUTTON_X1;
    CHECK(translate(event).empty());

    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = -0.5F;
    CHECK(std::get<ScrollEvent>(translate(wheel).at(0)).delta == -0.5F);
}

TEST_CASE("SDL stick values reach both ends without a dead zone", "[platform][sdl]") {
    CHECK(sdl::axis_value(SDL_JOYSTICK_AXIS_MAX) == 1.0F);
    CHECK(sdl::axis_value(SDL_JOYSTICK_AXIS_MIN) == -1.0F);
    CHECK(sdl::axis_value(0) == 0.0F);
    CHECK(sdl::axis_value(100) > 0.0F);
}
