#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <aurore/core/logging.hpp>

#include <cstdint>
#include <gameinput.h>
#include <wrl/client.h>

#include "win32_gamepad.hpp"

namespace aurore::platform {

namespace gi = GameInput::v3;
using Microsoft::WRL::ComPtr;

struct GameInputGamepad::Impl {
    ComPtr<gi::IGameInput> game_input;
};

GameInputGamepad::GameInputGamepad() : impl_(std::make_unique<Impl>()) {
    const HRESULT result = gi::GameInputCreate(impl_->game_input.GetAddressOf());
    if (FAILED(result)) {
        impl_->game_input.Reset();
        AURORE_LOG_WARN("Platform",
                        "Gamepad input unavailable: GameInputCreate failed (HRESULT {:#010x}); "
                        "running without gamepads (install or update the GameInput runtime)",
                        static_cast<std::uint32_t>(result));
        return;
    }
    AURORE_LOG_INFO("Platform", "Gamepad input ready (GameInput API v{})", GAMEINPUT_API_VERSION);
}

GameInputGamepad::~GameInputGamepad() = default;

GamepadReading GameInputGamepad::poll(bool foreground) const {
    GamepadReading reading;
    if (!impl_->game_input) {
        return reading;
    }

    // With no device given, GameInput returns the latest gamepad reading of
    // any device; GAMEINPUT_E_READING_NOT_FOUND means no gamepad yet.
    ComPtr<gi::IGameInputReading> current;
    if (FAILED(impl_->game_input->GetCurrentReading(gi::GameInputKindGamepad, nullptr,
                                                    current.GetAddressOf()))) {
        return reading;
    }
    // The latest reading can belong to a pad that has since been unplugged.
    // With two pads, unplugging the last one used reads "disconnected" until
    // the other one sends input (one local player, ADR-0027; a hardware
    // check for T004).
    ComPtr<gi::IGameInputDevice> device;
    current->GetDevice(device.GetAddressOf());
    if (!device || (device->GetDeviceStatus() & gi::GameInputDeviceConnected) == 0) {
        return reading;
    }
    reading.connected = true;
    if (!foreground) {
        return reading;
    }

    gi::GameInputGamepadState state{};
    if (!current->GetGamepadState(&state)) {
        return reading;
    }
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftX)] = state.leftThumbstickX;
    reading.axes[static_cast<std::size_t>(GamepadAxis::LeftY)] = state.leftThumbstickY;
    reading.axes[static_cast<std::size_t>(GamepadAxis::RightX)] = state.rightThumbstickX;
    reading.axes[static_cast<std::size_t>(GamepadAxis::RightY)] = state.rightThumbstickY;
    reading.buttons[static_cast<std::size_t>(GamepadButton::South)] =
        (state.buttons & gi::GameInputGamepadA) != 0;
    reading.buttons[static_cast<std::size_t>(GamepadButton::East)] =
        (state.buttons & gi::GameInputGamepadB) != 0;
    return reading;
}

} // namespace aurore::platform
