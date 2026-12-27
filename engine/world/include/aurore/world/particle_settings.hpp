#pragma once

// The scene's particles (ADR-0056, 0053:T001): plain data saved as the optional entry `particles`
// of scene format version 8, in the scene and in each state of its weather.

#include <array>

namespace aurore::world {

// Every member is a number that a change of weather can blend.
struct ParticleSettings {
    // How much of each kind is in the air, in [0, 1] (0: none).
    float dust = 0.0F;
    float pollen = 0.0F;
    float leaves = 0.0F;
    float rain = 0.0F;
    float snow = 0.0F;
    // Each leaf has a colour between these two: linear RGB, each in [0, 1].
    std::array<float, 3> leaf_color_first{0.10F, 0.12F, 0.03F};
    std::array<float, 3> leaf_color_second{0.30F, 0.14F, 0.03F};

    [[nodiscard]] friend bool operator==(const ParticleSettings&,
                                         const ParticleSettings&) = default;
};

} // namespace aurore::world
