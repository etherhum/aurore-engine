#pragma once

#include <aurore/platform/input.hpp>

#include <memory>

namespace aurore::platform {

// The gamepad backend over Microsoft GameInput (spec 0030-input-actions T002,
// ADR-0027 section 2). Private to the platform's Windows source: no GameInput
// or Win32 type leaves win32_gamepad.cpp. Gamepads only; keyboard and mouse
// stay on Win32 messages and Raw Input.
//
// If the GameInput runtime is missing, too old or fails to initialize, the
// constructor logs one line and every poll reads "no gamepad"; the
// application keeps running. Main thread only, polled once per frame; no
// GameInput callback is registered, so no GameInput thread calls into the
// engine.
class GameInputGamepad {
public:
    GameInputGamepad();
    ~GameInputGamepad();

    GameInputGamepad(const GameInputGamepad&) = delete;
    GameInputGamepad& operator=(const GameInputGamepad&) = delete;
    GameInputGamepad(GameInputGamepad&&) = delete;
    GameInputGamepad& operator=(GameInputGamepad&&) = delete;

    // The most recently used connected gamepad. With `foreground` false the
    // gamepad still reads connected but its sticks and buttons read idle, so
    // the game never receives input while the window is in the background.
    [[nodiscard]] GamepadReading poll(bool foreground) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace aurore::platform
