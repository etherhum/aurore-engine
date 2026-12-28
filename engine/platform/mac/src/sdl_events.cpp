#include "sdl_events.hpp"

#include <SDL3/SDL_mouse.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

namespace aurore::platform::sdl {

namespace {

std::optional<MouseButton> button_from_sdl(Uint8 button) noexcept {
    switch (button) {
    case SDL_BUTTON_LEFT:
        return MouseButton::Left;
    case SDL_BUTTON_RIGHT:
        return MouseButton::Right;
    case SDL_BUTTON_MIDDLE:
        return MouseButton::Middle;
    default:
        return std::nullopt;
    }
}

} // namespace

Key key_from_scancode(SDL_Scancode scancode) noexcept {
    switch (scancode) {
    case SDL_SCANCODE_W:
        return Key::W;
    case SDL_SCANCODE_A:
        return Key::A;
    case SDL_SCANCODE_S:
        return Key::S;
    case SDL_SCANCODE_D:
        return Key::D;
    case SDL_SCANCODE_G:
        return Key::G;
    case SDL_SCANCODE_H:
        return Key::H;
    case SDL_SCANCODE_J:
        return Key::J;
    case SDL_SCANCODE_K:
        return Key::K;
    case SDL_SCANCODE_SPACE:
        return Key::Space;
    case SDL_SCANCODE_ESCAPE:
        return Key::Escape;
    case SDL_SCANCODE_UP:
        return Key::Up;
    case SDL_SCANCODE_DOWN:
        return Key::Down;
    case SDL_SCANCODE_LEFT:
        return Key::Left;
    case SDL_SCANCODE_RIGHT:
        return Key::Right;
    case SDL_SCANCODE_P:
        return Key::P;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL:
        return Key::Control;
    case SDL_SCANCODE_LGUI:
    case SDL_SCANCODE_RGUI:
        return Key::Command;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT:
        return Key::Shift;
    default:
        return Key::Unknown;
    }
}

void translate_input(const SDL_Event& event, float pixel_scale, const EventSink& route) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        route(KeyEvent{.key = key_from_scancode(event.key.scancode), .down = event.key.down});
        break;

    case SDL_EVENT_TEXT_INPUT: {
        const char* text = event.text.text;
        std::size_t length = text != nullptr ? SDL_strlen(text) : 0;
        while (length > 0) {
            route(TextEvent{.code_point = static_cast<char32_t>(SDL_StepUTF8(&text, &length))});
        }
        break;
    }

    case SDL_EVENT_MOUSE_MOTION:
        route(
            PointerMoveEvent{.x = event.motion.x * pixel_scale, .y = event.motion.y * pixel_scale});
        route(RelativeMotionEvent{.dx = event.motion.xrel, .dy = event.motion.yrel});
        break;

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (const auto button = button_from_sdl(event.button.button)) {
            route(PointerButtonEvent{.button = *button, .down = event.button.down});
        }
        break;

    case SDL_EVENT_MOUSE_WHEEL:
        // Already in the direction the user chose in the system settings ("natural" or not).
        route(ScrollEvent{.delta = event.wheel.y});
        break;

    default:
        break;
    }
}

SDL_Rect to_window_coordinates(int x, int y, int width, int height, float pixel_scale) noexcept {
    const auto convert = [pixel_scale](int pixels) {
        return static_cast<int>(std::lround(static_cast<float>(pixels) / pixel_scale));
    };
    return SDL_Rect{.x = convert(x),
                    .y = convert(y),
                    .w = std::max(convert(width), 1),
                    .h = std::max(convert(height), 1)};
}

float axis_value(Sint16 raw) noexcept {
    // -32768 has no positive counterpart: both ends reach exactly 1.
    return std::max(static_cast<float>(raw) / static_cast<float>(SDL_JOYSTICK_AXIS_MAX), -1.0F);
}

} // namespace aurore::platform::sdl
