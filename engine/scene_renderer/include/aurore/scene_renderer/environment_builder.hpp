#pragma once

// The GPU build of an image-based environment (ADR-0023 section 3, 0024:T003): from a float RGB
// equirect image to the prefiltered specular cube, the diffuse spherical harmonics and (once) the
// split-sum BRDF lookup, through blocking one-shot compute jobs (Device::run_compute_job). It
// creates no frame work and holds no per-frame state; binding the result to the device
// (Device::bind_environment / update_environment) is done by SceneRenderer::begin_frame from
// FrameInput::environment, and the lit shader lights with it (0024:T003a).
//
// Jobs of one build, each a blocking submission: the equirect to mip 0 of a transient source cube,
// one box downsample per further source mip, one GGX prefilter per level of the specular chain
// (level i = perceptual roughness i / 5) and, on the first build only, the BRDF lookup. The
// transient images (the half-float equirect and the source cube chain) are released through the
// deferred queue as soon as the build ends, on every path.
//
// build_sky (ADR-0033 section 4, 0035:T002b) makes the computed sky's environment the same way from
// the per-frame sky-view lookup instead of an image, and projects its diffuse coefficients on the
// GPU into a caller buffer (Device::bind_environment_diffuse) instead of on the CPU.

#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/rhi/device.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace aurore::scene_renderer {

// Samples per texel of a prefiltered level and of a BRDF lookup texel (ADR-0023 bound recorded by
// 0024:T003).
inline constexpr std::uint32_t kEnvironmentPrefilterSamples = 512;
inline constexpr std::uint32_t kEnvironmentBrdfSamples = 1024;
inline constexpr std::uint32_t kEnvironmentMinSourceFaceSize = 64;
inline constexpr std::uint32_t kEnvironmentMaxSourceFaceSize = 1024;

// A decoded equirect environment: width * height * 3 floats, row-major, first scanline up.
struct EnvironmentSource {
    std::span<const float> rgb;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

// The sky environment's source cube (ADR-0033 section 4, 0035:T002b): its face size, and the face
// size of the level the GPU diffuse projection reads (mip 2 of the chain).
inline constexpr std::uint32_t kSkyEnvironmentSourceFaceSize = 128;
inline constexpr std::uint32_t kSkyEnvironmentDiffuseMip = 2;
inline constexpr std::uint32_t kSkyEnvironmentDiffuseFaceSize =
    kSkyEnvironmentSourceFaceSize >> kSkyEnvironmentDiffuseMip;

// What a sky environment is built from: the sky-view lookup a frame wrote (a single-layer 2D image
// in ShaderReadOnly, left there), that frame's atmosphere record (its camera, sun and planet rows),
// and the storage buffer the diffuse coefficients go to (kEnvironmentDiffuseShSize bytes at
// offset 0, created with BufferUsage::StorageBuffer; the caller binds it with
// Device::bind_environment_diffuse).
struct SkyEnvironmentSource {
    rhi::ImageHandle sky_view{};
    lighting::AtmosphereParams params{};
    rhi::BufferHandle diffuse_output{};
};

// The face size of the transient source cube for an equirect `width`: the largest power of two not
// above width / 4 (a face then covers about the angle a quarter of the width does), clamped to
// [kEnvironmentMinSourceFaceSize, kEnvironmentMaxSourceFaceSize].
[[nodiscard]] std::uint32_t environment_source_face_size(std::uint32_t width) noexcept;

// nullptr when `source` can be built, otherwise a static description of the first problem (empty
// or mismatched pixel data, an extent the device cannot sample).
[[nodiscard]] const char* environment_source_error(const EnvironmentSource& source) noexcept;

struct EnvironmentBuildStats {
    std::uint32_t jobs = 0; // compute jobs submitted by this build
    std::uint32_t source_face_size = 0;
    // Wall time of the CPU half (the diffuse projection and the half-float packing) and of the
    // rest of the build (image creation and upload plus every blocking job).
    double cpu_milliseconds = 0.0;
    double job_milliseconds = 0.0;
};

struct EnvironmentBuildResult {
    // Set on success: the specular cube and the parameter record (diffuse SH, mip count,
    // has_environment; intensity 1, yaw 0).
    std::optional<lighting::EnvironmentMap> map;
    // Set on failure (the cause), empty on success. A failed build leaves no image behind.
    std::string error;
    EnvironmentBuildStats stats;
};

class EnvironmentBuilder {
public:
    // Creates the four compute pipelines from `shader_directory` (empty = default_shader_directory
    // of scene_renderer.hpp). Throws and destroys what it created on failure.
    explicit EnvironmentBuilder(rhi::Device& device, std::filesystem::path shader_directory = {});
    // Destroys the pipelines and the BRDF lookup (deferred by the device).
    ~EnvironmentBuilder();

    EnvironmentBuilder(const EnvironmentBuilder&) = delete;
    EnvironmentBuilder& operator=(const EnvironmentBuilder&) = delete;
    EnvironmentBuilder(EnvironmentBuilder&&) = delete;
    EnvironmentBuilder& operator=(EnvironmentBuilder&&) = delete;

    // Builds `source`. Never throws for a refused source or a failed job (the cause is in the
    // result); a device exception from a job's recording propagates after the build's transient
    // images were released.
    [[nodiscard]] EnvironmentBuildResult build(const EnvironmentSource& source);

    // Builds the environment of the computed sky (ADR-0033 section 4, 0035:T002b) with blocking
    // jobs: the sky radiance from `source.sky_view` times the sun's top-of-atmosphere illuminance
    // into mip 0 of a kSkyEnvironmentSourceFaceSize source cube (without the sun disc), the same
    // downsample and prefilter chain as build(), and the diffuse projection of the source's
    // kSkyEnvironmentDiffuseMip level into `source.diffuse_output` on the GPU. The map's record
    // carries zero diffuse coefficients: the caller binds the buffer with
    // Device::bind_environment_diffuse, which copies the GPU ones over them. Never throws for a
    // refused job (the cause is in the result); a device exception propagates after the build's
    // transient images were released.
    [[nodiscard]] EnvironmentBuildResult build_sky(const SkyEnvironmentSource& source);

    // The split-sum BRDF lookup (kEnvironmentBrdfLookupSize square, scale in r, bias in g), in the
    // shader-read state; invalid until the first successful build, owned by the builder.
    [[nodiscard]] rhi::ImageHandle brdf_lookup() const noexcept {
        return brdf_lookup_;
    }

private:
    [[nodiscard]] bool ensure_brdf_lookup(EnvironmentBuildStats& stats, std::string& error);
    // Downsamples mip 0 of `source_cube` (in ComputeShaderReadOnly) through its chain and
    // prefilters every level of `specular` from it; the chain ends in ComputeShaderReadOnly and
    // `specular` in ShaderReadOnly. Returns false with `error` set when a job is refused.
    [[nodiscard]] bool filter_source_cube(rhi::ImageHandle source_cube, std::uint32_t source_face,
                                          std::uint32_t source_mips, rhi::ImageHandle specular,
                                          EnvironmentBuildStats& stats, std::string& error);

    rhi::Device& device_;
    rhi::PipelineHandle equirect_pipeline_{};
    rhi::PipelineHandle downsample_pipeline_{};
    rhi::PipelineHandle prefilter_pipeline_{};
    rhi::PipelineHandle brdf_pipeline_{};
    rhi::PipelineHandle sky_cube_pipeline_{};
    rhi::PipelineHandle diffuse_projection_pipeline_{};
    rhi::ImageHandle brdf_lookup_{};
};

} // namespace aurore::scene_renderer
