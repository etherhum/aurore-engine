#include "sdl_gamepad.hpp"

#include <aurore/core/logging.hpp>

#include <SDL3/SDL_error.h>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <utility>

#include "sdl_events.hpp"

namespace aurore::platform::sdl {

namespace {

// How far a stick must move for its pad to count as used: a worn stick at rest stays below.
constexpr int kUsedAxisThreshold = SDL_JOYSTICK_AXIS_MAX / 4;

} // namespace

void SdlGamepads::on_event(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_GAMEPAD_ADDED: {
        std::unique_ptr<SDL_Gamepad, Close> gamepad(SDL_OpenGamepad(event.gdevice.which));
        if (!gamepad) {
            AURORE_LOG_WARN("Platform", "Cannot open a gamepad: {}", SDL_GetError());
            return;
        }
        // Not used yet: it does not take over from the pad in use.
        gamepads_.insert(gamepads_.begin(), std::move(gamepad));
        break;
    }
    case SDL_EVENT_GAMEPAD_REMOVED:
        std::erase_if(gamepads_, [&event](const auto& gamepad) {
            return SDL_GetGamepadID(gamepad.get()) == event.gdevice.which;
        });
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        mark_used(event.gbutton.which);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (std::abs(static_cast<int>(event.gaxis.value)) > kUsedAxisThreshold) {
            mark_used(event.gaxis.which);
        }
        break;
    default:
        break;
    }
}

GamepadReading SdlGamepads::poll(bool foreground) const {
    GamepadReading reading;
    if (gamepads_.empty()) {
        return reading;
    }
    reading.connected = true;
    if (!foreground) {
        return reading;
    }
    SDL_Gamepad* gamepad = gamepads_.back().get();
    const auto set_axis = [&reading, gamepad](GamepadAxis axis, SDL_GamepadAxis source,
                                              float sign) {
        reading.axes[static_cast<std::size_t>(axis)] =
            sign * axis_value(SDL_GetGamepadAxis(gamepad, source));
    };
    // SDL's vertical axes grow towards the player, the engine's away from them.
    set_axis(GamepadAxis::LeftX, SDL_GAMEPAD_AXIS_LEFTX, 1.0F);
    set_axis(GamepadAxis::LeftY, SDL_GAMEPAD_AXIS_LEFTY, -1.0F);
    set_axis(GamepadAxis::RightX, SDL_GAMEPAD_AXIS_RIGHTX, 1.0F);
    set_axis(GamepadAxis::RightY, SDL_GAMEPAD_AXIS_RIGHTY, -1.0F);
    reading.buttons[static_cast<std::size_t>(GamepadButton::South)] =
        SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
    reading.buttons[static_cast<std::size_t>(GamepadButton::East)] =
        SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_EAST);
    return reading;
}

void SdlGamepads::mark_used(SDL_JoystickID id) {
    const auto used = std::ranges::find_if(
        gamepads_, [id](const auto& gamepad) { return SDL_GetGamepadID(gamepad.get()) == id; });
    if (used != gamepads_.end()) {
        std::rotate(used, used + 1, gamepads_.end());
    }
}

} // namespace aurore::platform::sdl
