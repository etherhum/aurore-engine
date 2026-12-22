#pragma once

#include <aurore/platform/input.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <memory>
#include <vector>

namespace aurore::platform::sdl {

// The gamepads of the Mac backend (ADR-0047 Decision 2), with the rules of the Windows one
// (ADR-0027 section 2): one local player, the pad used last, polled once per frame. Needs
// SDL's gamepad subsystem from construction to destruction.
class SdlGamepads {
public:
    // Follows connections and which pad was used last; ignores every other event.
    void on_event(const SDL_Event& event);

    // The connected gamepad used last. With `foreground` false it still reads connected but
    // its sticks and buttons read idle, so the game receives no input in the background.
    [[nodiscard]] GamepadReading poll(bool foreground) const;

private:
    struct Close {
        void operator()(SDL_Gamepad* gamepad) const noexcept {
            SDL_CloseGamepad(gamepad);
        }
    };

    void mark_used(SDL_JoystickID id);

    // From the least to the most recently used.
    std::vector<std::unique_ptr<SDL_Gamepad, Close>> gamepads_;
};

} // namespace aurore::platform::sdl
