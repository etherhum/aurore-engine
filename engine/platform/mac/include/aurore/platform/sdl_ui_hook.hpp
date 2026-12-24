#pragma once

// The Mac backend's private UI hook (ADR-0047 Decision 2), the counterpart of
// win32_ui_hook.hpp: tool code that drives a third-party UI backend (Dear ImGui's SDL3 one)
// receives the raw SDL events here; nothing in the portable platform contract exposes them.
// Only targets that link the Mac backend (aurore_platform) can include this header.

#include <aurore/platform/window.hpp>

#include <functional>

// SDL's own types, declared here so this header does not include SDL.
union SDL_Event;
struct SDL_Window;

namespace aurore::platform::sdl {

// Runs first in Window::pump_events() for every event of SDL's queue, including those of
// windows the UI library opened itself. Returning true means the hook handled the event fully
// and the window's own processing (the engine's events) is skipped. Gamepads are polled, so
// the hook cannot hide them.
using UiEventHook = std::function<bool(const SDL_Event& event)>;

// Installs the hook of a window that Window::create made on a Mac, replacing any previous
// one; an empty hook removes it. Remove it before whatever it calls into is destroyed, and
// never from inside the hook. Throws std::invalid_argument for a window from another backend.
void set_ui_event_hook(Window& window, UiEventHook hook);

// The SDL window behind a Window, for the UI library to initialize with. Borrowed: it lives as
// long as the Window. Throws std::invalid_argument for a window from another backend.
[[nodiscard]] SDL_Window* sdl_window(Window& window);

} // namespace aurore::platform::sdl
