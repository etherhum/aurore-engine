#pragma once

// The shadows of the spots (ADR-0058 Decision 6), without a device: which spots have a shadow map,
// what a map shows, and how far its surfaces read it from themselves.

#include <aurore/core/math.hpp>
#include <aurore/gpu_layouts/shadows.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

using gpu_layouts::SpotShadowData;

// The side of a map in texels.
inline constexpr std::uint32_t kSpotShadowMapSize = 1024;

// A spot of FrameInput::lights that asks for a shadow.
struct SpotShadowRequest {
    std::uint32_t light = 0; // its index there
    std::uint64_t key = 0;   // the same in every frame, and another for every other light
};

// The spot that has each map, by its key.
using SpotShadowSlots = std::array<std::optional<std::uint64_t>, kSpotShadowCount>;

struct SpotShadowCandidate {
    std::uint64_t key = 0;
    float distance = 0.0F; // from the camera to the light (m)
};

struct SpotShadowChoice {
    SpotShadowSlots slots;
    std::vector<std::uint64_t> without; // the candidates that have no map, the nearest first
};

// A light without a map takes one only when it is nearer than this share of the distance of the
// light that has it, so a camera between two lights does not make their shadows flicker.
inline constexpr float kSpotShadowKeepShare = 0.8F;

// Gives the maps to the nearest candidates. One that had a map in `held` stays in its slot.
[[nodiscard]] SpotShadowChoice choose_spot_shadows(std::span<const SpotShadowCandidate> candidates,
                                                   const SpotShadowSlots& held);

// Whether a spot can cast a shadow at all: it gives light and its cone and range are usable.
[[nodiscard]] bool casts_spot_shadow(const lighting::LightData& light) noexcept;

// Whether a camera may see a place that the spot lights, by the box around its cone.
[[nodiscard]] bool spot_in_view(const lighting::LightData& light,
                                const core::Mat4& view_projection) noexcept;

// The record of the map of a spot, `map_size` texels a side: a square view from the light along its
// axis, a little wider than its cone, so the filter finds texels up to the cone's edge.
[[nodiscard]] SpotShadowData make_spot_shadow(const lighting::LightData& light,
                                              std::uint32_t map_size) noexcept;

// The twin of shaders/spot_shadow.slang: how far (m) along its normal a surface is moved before it
// is compared with the map. `depth` (m) is along the light's axis, `cosine` between the normal and
// the axis. The filter reads texels up to 2 * sqrt(2) texels away. A plane that is tilted to the
// map comes nearer to the light there by that way times the sine: no more is needed to keep a
// surface out of its own shadow, whatever the cone, and no less.
[[nodiscard]] float spot_shadow_offset(const SpotShadowData& shadow, float depth,
                                       float cosine) noexcept;

} // namespace aurore::scene_renderer
