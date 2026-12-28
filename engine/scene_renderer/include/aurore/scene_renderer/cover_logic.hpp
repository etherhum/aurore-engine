#pragma once

// The map from above (ADR-0056 Decision 3, 0053:T003): where it lies and how to read it, and the
// wetness of what it leaves open (Decision 6, 0053:T005), tested window-free. The shaders read them
// with shaders/cover.slang and shaders/wet_surface.slang.

#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/cover.hpp>

#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>

namespace aurore::scene_renderer {

using gpu_layouts::CoverParams;
static_assert(sizeof(CoverParams) == 32);

// The map's side (m). Less one step on each side, it holds the largest box of particles, 60 m.
inline constexpr float kCoverExtent = 64.0F;
// The map follows the camera in steps of this many metres, a whole number of texels at every
// quality, so that a place always falls on the same part of a texel.
inline constexpr float kCoverStep = 2.0F;
// The heights it holds, half of them above its centre, and the step of the centre's height.
inline constexpr float kCoverDepthRange = 512.0F;
inline constexpr float kCoverHeightStep = 64.0F;

// A pose that changes and nothing else draws the map again after this time (s) at the earliest.
inline constexpr double kCoverPoseSeconds = 0.1;

// The heaviest rain wets a dry scene in this time (s), a lighter one in proportion more slowly. The
// scene dries in the second one.
inline constexpr float kWettingSeconds = 8.0F;
inline constexpr float kDryingSeconds = 60.0F;
// From this amount of rain on, all that lies open gets wet through.
inline constexpr float kSoakingRain = 0.25F;

// The centre of the map for a camera: `last`, unless the camera went further from it than a step.
[[nodiscard]] core::Vec3 cover_center(const std::optional<core::Vec3>& last,
                                      const core::Vec3& camera) noexcept;

// Looks straight down on the map, x to the right and z down the image, with a depth of 0 at the
// top and 1 at the bottom.
[[nodiscard]] core::Mat4 cover_view_projection(const core::Vec3& center) noexcept;

// The record of a readable map of `size` texels per side.
[[nodiscard]] CoverParams make_cover_params(const core::Vec3& center, std::uint32_t size) noexcept;

// The twin of shaders/cover.slang: the texel of a place (world x and z), none outside the map, and
// the height that a depth in it stands for.
[[nodiscard]] std::optional<glm::uvec2> cover_texel(const CoverParams& params,
                                                    const glm::vec2& place) noexcept;
[[nodiscard]] float cover_height(const CoverParams& params, float depth) noexcept;

// The wetness of open ground, [0, 1], that an amount of rain settles at, and that of the next frame
// after `seconds`. The way there does not depend on the frame rate. An amount that is no number
// counts as no rain, and a clock that goes back as one that stands still.
[[nodiscard]] float settled_wetness(float rain) noexcept;
[[nodiscard]] float next_wetness(float wetness, float rain, double seconds) noexcept;

} // namespace aurore::scene_renderer
