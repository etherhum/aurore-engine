#pragma once

// Numbers of the scene-level entries, shared by their parsers.

#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>

namespace aurore::scene_io {

inline constexpr float kUnbounded = std::numeric_limits<float>::infinity();

// A finite JSON number that fits a float; nullopt for anything else.
[[nodiscard]] inline std::optional<float> finite_number(const nlohmann::json& value) {
    if (!value.is_number()) {
        return std::nullopt;
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || std::abs(number) > 3.0e38) {
        return std::nullopt;
    }
    return static_cast<float>(number);
}

// Reads the optional number `key` of `object` into `out` when it lies in [low, high] (and above
// `low` when `exclusive_low`); returns false when it is present and does not.
[[nodiscard]] inline bool read_number(const nlohmann::json& object, const char* key, float low,
                                      float high, bool exclusive_low, float& out) {
    const auto member = object.find(key);
    if (member == object.end()) {
        return true;
    }
    const std::optional<float> number = finite_number(*member);
    if (!number.has_value() || *number < low || *number > high ||
        (exclusive_low && *number <= low)) {
        return false;
    }
    out = *number;
    return true;
}

} // namespace aurore::scene_io
