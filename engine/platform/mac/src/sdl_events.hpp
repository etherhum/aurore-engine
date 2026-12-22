#pragma once

// SDL's input events and units as the portable platform events (ADR-0047 Decision 2). Pure
// functions, private to the Mac backend and its tests.

#include <aurore/platform/events.hpp>
#include <aurore/platform/input.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_stdinc.h>
#include <functional>

namespace aurore::platform::sdl {

// The physical key, whatever the keyboard layout: Key::W is the key a US keyboard labels W.
[[nodiscard]] Key key_from_scancode(SDL_Scancode scancode) noexcept;

using EventSink = std::function<void(const WindowEvent&)>;

// Passes the portable events of one keyboard, text or mouse event to `route`, in order; other
// events pass nothing. SDL gives pointer positions in window coordinates: this is the only
// place that multiplies them by `pixel_scale`. Relative motion and the wheel have no scale.
void translate_input(const SDL_Event& event, float pixel_scale, const EventSink& route);

// A rectangle of the client area in pixels as SDL's window coordinates, at least 1 x 1.
[[nodiscard]] SDL_Rect to_window_coordinates(int x, int y, int width, int height,
                                             float pixel_scale) noexcept;

// A stick axis in [-1, 1], without a dead zone. SDL's vertical axes grow downwards; the caller
// negates them.
[[nodiscard]] float axis_value(Sint16 raw) noexcept;

} // namespace aurore::platform::sdl
