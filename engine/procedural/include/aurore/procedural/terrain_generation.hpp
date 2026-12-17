#pragma once

#include <aurore/world/terrain_data.hpp>

#include <cstdint>
#include <vector>

namespace aurore::procedural {

// Fractal Brownian motion of 2D gradient noise over the terrain's sample positions, normalized to
// the full 16-bit range (a flat result is all 0). Deterministic for the inputs. Preconditions:
// valid sample count, spacing and generator (validate_terrain_settings).
[[nodiscard]] std::vector<std::uint16_t>
generate_terrain_heights(std::uint32_t sample_count, float spacing,
                         const world::TerrainGenerator& generator);

// `settings` with heights from its generator and weights from its rules. Precondition:
// validate_terrain_settings(settings) succeeds.
[[nodiscard]] world::Terrain make_generated_terrain(world::Terrain settings);

} // namespace aurore::procedural
