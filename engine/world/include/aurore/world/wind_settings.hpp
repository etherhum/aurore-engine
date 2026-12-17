#pragma once

// The scene's wind (ADR-0037 section 5, 0038:T002): one shared wind, always present, saved as the
// root entry `wind` of scene format version 5. The fog's noise drifts with its velocity (it
// replaces scene format version 4's `fog.wind`, which the version 4 to 5 migration moves here) and
// the plants bend in it (0038:T003a).

#include <array>

namespace aurore::world {

struct WindSettings {
    // The wind's velocity (m/s), finite per axis. The default is version 4's fog drift default.
    std::array<float, 3> velocity{1.0F, 0.0F, 0.0F};
    // How strongly gusts vary the wind, in [0, 1] (0: steady).
    float gustiness = 0.25F;

    [[nodiscard]] friend bool operator==(const WindSettings&, const WindSettings&) = default;
};

} // namespace aurore::world
