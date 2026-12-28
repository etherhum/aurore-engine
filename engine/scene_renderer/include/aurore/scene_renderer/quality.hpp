#pragma once

// The renderer's quality profiles (ADR-0044 Decision 4, 0045:T007): what each level spends, by
// group. A profile only holds sizes, counts and scales the shaders read at run time, so a switch
// needs no pipeline. A default-constructed profile is High, the one the golden images are made
// with.

#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace aurore::scene_renderer {

struct ShadowQuality {
    std::uint32_t cascades = shadows::kCascadeCount; // 1 to kCascadeCount
    std::uint32_t map_size = shadows::kShadowMapResolution;
    float distance_scale = 1.0F;        // of FrameInput::shadow_distance
    std::uint32_t spot_map_size = 1024; // of each spot's map (spot_shadow_logic.hpp)
    friend bool operator==(const ShadowQuality&, const ShadowQuality&) = default;
};

struct FogQuality {
    std::uint32_t tile_size = lighting::kFogVolumeTileSize; // pixels per froxel, x and y
    std::uint32_t slices = lighting::kFogVolumeSliceCount;
    friend bool operator==(const FogQuality&, const FogQuality&) = default;
};

// The clouds' march (ADR-0055). A pixel here is one of half the render size.
struct CloudQuality {
    bool every_pixel = true; // each frame; otherwise one of 2 x 2, and the last frames the others
    float step_scale = 1.0F; // of the steps' length
    std::uint32_t max_steps = 192;
    std::uint32_t light_steps = 6;   // lookups towards the sun for each step
    std::uint32_t shadow_size = 768; // texels per side of the clouds' shadow map
    // While the clouds move, the frames from one build of the sky's light to the next.
    std::uint32_t sky_light_rest = 5;
    friend bool operator==(const CloudQuality&, const CloudQuality&) = default;
};

// The sky-view lookup, which the background and the sky's environment sample.
struct SkyQuality {
    std::uint32_t view_width = lighting::kAtmosphereSkyViewWidth;
    std::uint32_t view_height = lighting::kAtmosphereSkyViewHeight;
    std::uint32_t view_steps = lighting::kAtmosphereSkyViewSteps;
    friend bool operator==(const SkyQuality&, const SkyQuality&) = default;
};

struct TerrainQuality {
    // At least 1: shorter level ranges than terrain_lod_base_distance's would open cracks.
    float lod_distance_scale = 1.0F;
    std::uint32_t finest_lod = 0; // chunks never draw a finer level
    friend bool operator==(const TerrainQuality&, const TerrainQuality&) = default;
};

struct VegetationQuality {
    float distance_scale = 1.0F; // of each plant type's draw distance
    // How far a simplified version may be from the original (ADR-0053): in the main view in pixels,
    // in a shadow cascade in its texels, whose size follows the level already.
    float version_error_pixels = 1.0F;
    float shadow_version_error_texels = 1.5F;
    friend bool operator==(const VegetationQuality&, const VegetationQuality&) = default;
};

struct GrassQuality {
    float distance_scale = 1.0F;
    float density_scale = 1.0F; // at most 1: a scene may already ask for the largest density
    friend bool operator==(const GrassQuality&, const GrassQuality&) = default;
};

// The slots around the camera that an amount of 1 fills, and the map from above (ADR-0056).
struct ParticleQuality {
    std::uint32_t dust_slots = 16384;
    std::uint32_t pollen_slots = 2048;
    std::uint32_t leaf_slots = 8192;
    std::uint32_t rain_slots = 32768;
    std::uint32_t snow_slots = 65536;
    std::uint32_t cover_size = 1024; // texels per side of the map
    friend bool operator==(const ParticleQuality&, const ParticleQuality&) = default;
};

// What loaded assets may take (ADR-0045 Decision 4). The renderer does not read it: the host gives
// it to the residency manager.
struct ResidencyQuality {
    std::uint64_t memory_bytes = std::uint64_t{3} << 30U; // textures and meshes
    std::uint32_t texture_slots = 8192;                   // of the bindless table
    std::uint64_t upload_bytes_per_frame = std::uint64_t{8} << 20U;
    friend bool operator==(const ResidencyQuality&, const ResidencyQuality&) = default;
};

struct QualityProfile {
    ShadowQuality shadows{};
    FogQuality fog{};
    CloudQuality clouds{};
    SkyQuality sky{};
    TerrainQuality terrain{};
    VegetationQuality vegetation{};
    GrassQuality grass{};
    ParticleQuality particles{};
    ResidencyQuality residency{};
    friend bool operator==(const QualityProfile&, const QualityProfile&) = default;
};

enum class QualityLevel : std::uint8_t { Low, Medium, High, Ultra };
inline constexpr std::array<QualityLevel, 4> kQualityLevels = {
    QualityLevel::Low, QualityLevel::Medium, QualityLevel::High, QualityLevel::Ultra};

// "low", "medium", "high", "ultra".
[[nodiscard]] const char* quality_level_name(QualityLevel level) noexcept;
[[nodiscard]] std::optional<QualityLevel> quality_level_named(std::string_view name) noexcept;

[[nodiscard]] QualityProfile quality_profile(QualityLevel level) noexcept;

// The level for a device nobody has chosen one for, from its memory budget; a GPU that shares its
// memory with the CPU counts half of it, and needs a little less for High. Never Ultra, and Medium
// when the budget is unknown.
[[nodiscard]] QualityLevel default_quality_level(const rhi::DeviceCapabilities& capabilities,
                                                 const rhi::MemoryBudget& budget) noexcept;

// The device memory of the sun's shadow map, of the spots' while a scene has them, and of the three
// fog volumes of a render size in pixels.
[[nodiscard]] std::uint64_t shadow_map_bytes(const ShadowQuality& quality) noexcept;
[[nodiscard]] std::uint64_t spot_shadow_map_bytes(const ShadowQuality& quality) noexcept;
[[nodiscard]] std::uint64_t fog_volume_bytes(const FogQuality& quality, std::uint32_t width,
                                             std::uint32_t height) noexcept;

} // namespace aurore::scene_renderer
