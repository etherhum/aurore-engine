#pragma once

#include <aurore/platform/input.hpp>

#include <optional>
#include <variant>

namespace aurore::platform {

// A window size. Empty while minimized or before the first size is known.
struct Extent {
    int width = 0;
    int height = 0;

    [[nodiscard]] bool empty() const noexcept {
        return width <= 0 || height <= 0;
    }
    friend bool operator==(const Extent&, const Extent&) = default;
};

// The two sizes of a window's client area (ADR-0047 Decision 2). `logical` is the size in the
// operating system's window coordinates; `pixels` is the drawable size that swapchains and
// rendering use. They differ on a scaled display (a Mac Retina screen, or Windows at 150%); a
// Windows process that is not DPI aware sees them equal. Pointer positions are in pixels.
struct WindowGeometry {
    Extent logical;
    Extent pixels;

    // Pixels per logical unit along x, 1 when the logical width is unknown.
    [[nodiscard]] float pixel_scale() const noexcept {
        return logical.width > 0
                   ? static_cast<float>(pixels.width) / static_cast<float>(logical.width)
                   : 1.0F;
    }
    friend bool operator==(const WindowGeometry&, const WindowGeometry&) = default;
};

// The portable window events a platform backend translates its native events into, in the
// order the operating system delivers them. No SDK type appears here; raw native events reach
// only the private UI hooks of the backends (the editor's ImGui adapter).

// A physical key went down or up. Keys never carry text: text arrives as TextEvent, so a
// layout, a dead key or an input method changes the text without changing the key.
struct KeyEvent {
    Key key = Key::Unknown;
    bool down = false;
};

// One Unicode scalar value of typed text (already composed by the OS).
struct TextEvent {
    char32_t code_point = 0;
};

// The absolute pointer position in pixels from the client area's top-left corner.
struct PointerMoveEvent {
    float x = 0.0F;
    float y = 0.0F;
};

struct PointerButtonEvent {
    MouseButton button = MouseButton::Left;
    bool down = false;
};

// Wheel notches, positive away from the user.
struct ScrollEvent {
    float delta = 0.0F;
};

// Relative motion of the mouse itself, not of the cursor (see InputState::mouse_delta_x()).
struct RelativeMotionEvent {
    float dx = 0.0F;
    float dy = 0.0F;
};

// The client area changed size, was minimized (empty extents) or restored, or its scale changed.
struct ResizeEvent {
    WindowGeometry geometry;
};

// The window moved on the desktop.
struct MoveEvent {};

// The window gained or lost the keyboard focus.
struct FocusEvent {
    bool gained = false;
};

// The user asked to close the window (close button, Alt+F4, Cmd+Q).
struct CloseEvent {};

using WindowEvent =
    std::variant<KeyEvent, TextEvent, PointerMoveEvent, PointerButtonEvent, ScrollEvent,
                 RelativeMotionEvent, ResizeEvent, MoveEvent, FocusEvent, CloseEvent>;

// The rules every backend shares (ADR-0027 sections 1 and 3, ADR-0047 Decision 2): applies the
// events to the input system and the window state in order, so a press and a release in one
// pump both reach the frame's snapshot. Gamepads are polled, not routed.
class WindowEventRouter {
public:
    WindowEventRouter(InputSystem& input, const WindowGeometry& geometry) noexcept
        : input_(input), geometry_(geometry) {}

    // Applies one event. Returns true when a cursor capture must be released now: on focus
    // loss, on any move, resize or minimize (the confining rectangle is stale) and on close.
    [[nodiscard]] bool dispatch(const WindowEvent& event) noexcept;

    [[nodiscard]] const WindowGeometry& geometry() const noexcept {
        return geometry_;
    }
    [[nodiscard]] bool close_requested() const noexcept {
        return close_requested_;
    }
    void request_close() noexcept {
        close_requested_ = true;
    }
    void cancel_close() noexcept {
        close_requested_ = false;
    }

private:
    InputSystem& input_;
    WindowGeometry geometry_;
    bool close_requested_ = false;
};

// Reassembles text that arrives in UTF-16 code units (Win32 WM_CHAR). A lone or out-of-order
// surrogate is dropped; nothing else is lost.
class Utf16TextDecoder {
public:
    [[nodiscard]] std::optional<char32_t> push(char16_t unit) noexcept;

private:
    char16_t high_ = 0;
};

} // namespace aurore::platform
