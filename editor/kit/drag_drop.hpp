#pragma once

// Dragging a value from one widget to another. The value travels as a copy, so it must be plain
// data; `type` names what it is.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <type_traits>

#include "layout.hpp"

namespace aurore::editor::kit {

enum class Drop : std::uint8_t {
    None,
    Over,     // the value is above the widget
    Released, // and was let go this frame
};

// Whether anything is being dragged.
[[nodiscard]] bool dragging();

// While the last widget is dragged; the content is what follows the pointer.
Scope drag_source(const char* type, std::span<const std::byte> value);
// While something is dragged over the last widget.
Scope drop_target();
// Inside drop_target(): takes a value of `type`. `outline` marks the widget.
Drop drop(const char* type, bool outline = true);
// The value being dragged, empty when there is none of this type.
[[nodiscard]] std::span<const std::byte> dragged_bytes(const char* type);

template <typename T>
    requires std::is_trivially_copyable_v<T>
Scope drag_source(const char* type, const T& value) {
    return drag_source(type, std::as_bytes(std::span(&value, 1)));
}

template <typename T>
    requires std::is_trivially_copyable_v<T>
[[nodiscard]] std::optional<T> dragged(const char* type) {
    const std::span<const std::byte> bytes = dragged_bytes(type);
    if (bytes.size() != sizeof(T)) {
        return std::nullopt;
    }
    T value{};
    std::memcpy(&value, bytes.data(), sizeof(T));
    return value;
}

} // namespace aurore::editor::kit
