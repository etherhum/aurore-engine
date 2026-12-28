#include <aurore/gpu_layouts/shadows.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/quality.hpp>

namespace aurore::scene_renderer {

namespace {
constexpr std::uint64_t kMebibyte = std::uint64_t{1} << 20U;
constexpr std::uint64_t kDepthTexelBytes = 4; // D32_SFLOAT
} // namespace

const char* quality_level_name(QualityLevel level) noexcept {
    switch (level) {
    case QualityLevel::Low:
        return "low";
    case QualityLevel::Medium:
        return "medium";
    case QualityLevel::High:
        return "high";
    case QualityLevel::Ultra:
        return "ultra";
    }
    return "";
}

std::optional<QualityLevel> quality_level_named(std::string_view name) noexcept {
    for (const QualityLevel level : kQualityLevels) {
        if (name == quality_level_name(level)) {
            return level;
        }
    }
    return std::nullopt;
}

QualityProfile quality_profile(QualityLevel level) noexcept {
    switch (level) {
    case QualityLevel::Low:
        return {.shadows = {.cascades = 3,
                            .map_size = 1024,
                            .distance_scale = 0.5F,
                            .spot_map_size = 512},
                .fog = {.tile_size = 16, .slices = 64},
                .clouds = {.every_pixel = false,
                           .step_scale = 1.5F,
                           .max_steps = 96,
                           .light_steps = 4,
                           .shadow_size = 384,
                           .sky_light_rest = 25},
                .sky = {.view_width = 96, .view_height = 54, .view_steps = 16},
                .terrain = {.lod_distance_scale = 1.0F, .finest_lod = 1},
                .vegetation = {.distance_scale = 0.6F, .version_error_pixels = 2.0F},
                .grass = {.distance_scale = 0.6F, .density_scale = 0.5F},
                .particles = {.dust_slots = 4096,
                              .pollen_slots = 512,
                              .leaf_slots = 2048,
                              .rain_slots = 8192,
                              .snow_slots = 16384,
                              .cover_size = 512},
                .residency = {.memory_bytes = 512 * kMebibyte,
                              .texture_slots = 2048,
                              .upload_bytes_per_frame = 4 * kMebibyte}};
    case QualityLevel::Medium:
        return {.shadows = {.cascades = 4, .map_size = 1536, .distance_scale = 0.75F},
                .fog = {.tile_size = 12, .slices = 96},
                .clouds = {.every_pixel = false,
                           .max_steps = 128,
                           .light_steps = 5,
                           .shadow_size = 512,
                           .sky_light_rest = 15},
                .sky = {.view_width = 144, .view_height = 81, .view_steps = 24},
                .terrain = {},
                .vegetation = {.distance_scale = 0.8F, .version_error_pixels = 1.5F},
                .grass = {.distance_scale = 0.8F, .density_scale = 0.75F},
                .particles = {.dust_slots = 8192,
                              .pollen_slots = 1024,
                              .leaf_slots = 4096,
                              .rain_slots = 16384,
                              .snow_slots = 32768},
                .residency = {.memory_bytes = 1536 * kMebibyte,
                              .texture_slots = 4096,
                              .upload_bytes_per_frame = 8 * kMebibyte}};
    case QualityLevel::High:
        break;
    case QualityLevel::Ultra:
        return {.shadows = {.cascades = 4,
                            .map_size = 4096,
                            .distance_scale = 1.0F,
                            .spot_map_size = 2048},
                .fog = {.tile_size = 8, .slices = 192},
                .clouds = {.step_scale = 0.6F,
                           .max_steps = 320,
                           .light_steps = 7,
                           .shadow_size = 1024,
                           .sky_light_rest = 0},
                .sky = {.view_width = 256, .view_height = 144, .view_steps = 48},
                .terrain = {.lod_distance_scale = 1.5F, .finest_lod = 0},
                .vegetation = {.distance_scale = 1.5F,
                               .version_error_pixels = 0.5F,
                               .shadow_version_error_texels = 1.0F},
                .grass = {.distance_scale = 1.25F, .density_scale = 1.0F},
                .particles = {.dust_slots = 32768,
                              .pollen_slots = 4096,
                              .leaf_slots = 16384,
                              .rain_slots = 65536,
                              .snow_slots = 131072,
                              .cover_size = 2048},
                .residency = {.memory_bytes = 6144 * kMebibyte,
                              .texture_slots = 16384,
                              .upload_bytes_per_frame = 8 * kMebibyte}};
    }
    return {};
}

QualityLevel default_quality_level(const rhi::DeviceCapabilities& capabilities,
                                   const rhi::MemoryBudget& budget) noexcept {
    constexpr std::uint64_t kGibibyte = std::uint64_t{1} << 30U;
    constexpr std::uint64_t kHighBytes = 6 * kGibibyte;
    // Less than the discrete limit, so that a 16 GB Mac (a budget of 11.8 GiB) starts at High.
    constexpr std::uint64_t kSharedHighBytes = 5 * kGibibyte;
    constexpr std::uint64_t kMediumBytes = 3 * kGibibyte;
    if (budget.budget_bytes == 0) {
        return QualityLevel::Medium;
    }
    const std::uint64_t bytes =
        capabilities.unified_memory ? budget.budget_bytes / 2 : budget.budget_bytes;
    if (bytes >= (capabilities.unified_memory ? kSharedHighBytes : kHighBytes)) {
        return QualityLevel::High;
    }
    return bytes >= kMediumBytes ? QualityLevel::Medium : QualityLevel::Low;
}

std::uint64_t shadow_map_bytes(const ShadowQuality& quality) noexcept {
    return std::uint64_t{quality.map_size} * quality.map_size * quality.cascades * kDepthTexelBytes;
}

std::uint64_t spot_shadow_map_bytes(const ShadowQuality& quality) noexcept {
    return std::uint64_t{quality.spot_map_size} * quality.spot_map_size *
           gpu_layouts::kSpotShadowCount * kDepthTexelBytes;
}

std::uint64_t fog_volume_bytes(const FogQuality& quality, std::uint32_t width,
                               std::uint32_t height) noexcept {
    const auto tiles = [&quality](std::uint32_t pixels) {
        return (pixels + quality.tile_size - 1) / quality.tile_size;
    };
    return 3 * std::uint64_t{rhi::sampled_image_data_bytes(
                   {.width = tiles(width), .height = tiles(height), .depth = quality.slices})};
}

} // namespace aurore::scene_renderer
