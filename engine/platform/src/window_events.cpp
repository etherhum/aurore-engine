#include <aurore/platform/events.hpp>

#include <type_traits>

namespace aurore::platform {

bool WindowEventRouter::dispatch(const WindowEvent& event) noexcept {
    return std::visit(
        [this](const auto& value) noexcept -> bool {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, KeyEvent>) {
                input_.on_key_event(value.key, value.down);
                return false;
            } else if constexpr (std::is_same_v<T, TextEvent>) {
                input_.on_text(value.code_point);
                return false;
            } else if constexpr (std::is_same_v<T, PointerMoveEvent>) {
                input_.on_mouse_move(value.x, value.y);
                return false;
            } else if constexpr (std::is_same_v<T, PointerButtonEvent>) {
                input_.on_mouse_button(value.button, value.down);
                return false;
            } else if constexpr (std::is_same_v<T, ScrollEvent>) {
                input_.on_mouse_scroll(value.delta);
                return false;
            } else if constexpr (std::is_same_v<T, RelativeMotionEvent>) {
                input_.on_mouse_relative(value.dx, value.dy);
                return false;
            } else if constexpr (std::is_same_v<T, ResizeEvent>) {
                // A new size, a scale change or a minimize leaves the confining rectangle stale.
                geometry_ = value.geometry;
                return true;
            } else if constexpr (std::is_same_v<T, MoveEvent>) {
                return true;
            } else if constexpr (std::is_same_v<T, FocusEvent>) {
                if (value.gained) {
                    return false;
                }
                // Nothing stays held once the OS stops delivering releases (ADR-0027 section 1).
                input_.on_focus_lost();
                return true;
            } else {
                static_assert(std::is_same_v<T, CloseEvent>);
                close_requested_ = true;
                return true;
            }
        },
        event);
}

std::optional<char32_t> Utf16TextDecoder::push(char16_t unit) noexcept {
    const bool high = unit >= 0xD800U && unit <= 0xDBFFU;
    const bool low = unit >= 0xDC00U && unit <= 0xDFFFU;
    if (high) {
        // A second high surrogate replaces an unpaired first one.
        high_ = unit;
        return std::nullopt;
    }
    if (low) {
        if (high_ == 0) {
            return std::nullopt;
        }
        const char32_t value = 0x10000U + ((static_cast<char32_t>(high_) - 0xD800U) << 10U) +
                               (static_cast<char32_t>(unit) - 0xDC00U);
        high_ = 0;
        return value;
    }
    high_ = 0;
    return static_cast<char32_t>(unit);
}

} // namespace aurore::platform
