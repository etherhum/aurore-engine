#include <aurore/lighting/environment.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace {

constexpr std::uint32_t kWidth = 64;
constexpr std::uint32_t kHeight = 32;
// A 64 x 32 source: the source cube face is the 64 minimum, so the chain has 7 mips.
constexpr std::uint32_t kSourceMips = 7;
constexpr std::size_t kJobsFirstBuild = 1 + (kSourceMips - 1) + 6 + 1;
constexpr std::size_t kJobsLaterBuild = kJobsFirstBuild - 1;

std::vector<float> sky(std::uint32_t width = kWidth, std::uint32_t height = kHeight) {
    std::vector<float> rgb(static_cast<std::size_t>(width) * height * 3);
    for (std::size_t i = 0; i < rgb.size(); ++i) {
        rgb[i] = 0.25F + static_cast<float>(i % 7);
    }
    return rgb;
}

EnvironmentSource source_of(const std::vector<float>& rgb, std::uint32_t width = kWidth,
                            std::uint32_t height = kHeight) {
    return {.rgb = rgb, .width = width, .height = height};
}

} // namespace

TEST_CASE("the source cube face follows the equirect width", "[scene_renderer][environment]") {
    CHECK(environment_source_face_size(1024) == 256);
    CHECK(environment_source_face_size(2048) == 512);
    CHECK(environment_source_face_size(4096) == 1024);
    CHECK(environment_source_face_size(2000) == 256);  // the power of two not above 500
    CHECK(environment_source_face_size(8192) == 1024); // capped
    CHECK(environment_source_face_size(100) == 64);    // 25 -> 16, raised to the minimum
    CHECK(environment_source_face_size(0) == 64);
    CHECK(environment_source_face_size(3) == 64);
}

TEST_CASE("a source that cannot be built is refused with a cause",
          "[scene_renderer][environment]") {
    const std::vector<float> rgb = sky();
    CHECK(environment_source_error(source_of(rgb)) == nullptr);
    CHECK(environment_source_error(source_of(rgb, 0, kHeight)) != nullptr);
    CHECK(environment_source_error(source_of(rgb, kWidth, 0)) != nullptr);
    CHECK(environment_source_error(source_of(rgb, kWidth + 1, kHeight)) != nullptr);
    CHECK(environment_source_error({.rgb = {}, .width = kWidth, .height = kHeight}) != nullptr);
    // An extent the device cannot sample (the decoder caps at 4096, the device at 8192).
    const std::vector<float> wide(static_cast<std::size_t>(rhi::kMaxTextureExtent + 2) * 1 * 3);
    CHECK(environment_source_error(source_of(wide, rhi::kMaxTextureExtent + 2, 1)) != nullptr);

    test::CountingDevice device;
    EnvironmentBuilder builder(device);
    const EnvironmentBuildResult refused = builder.build(source_of(rgb, kWidth + 1, kHeight));
    CHECK_FALSE(refused.map.has_value());
    CHECK_FALSE(refused.error.empty());
    CHECK(device.sampled_images_created() == 0);
    CHECK(device.compute_jobs_run() == 0);
}

TEST_CASE("a build runs the documented jobs and leaves only the cube and the lookup",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    {
        EnvironmentBuilder builder(device);
        // The image path's four pipelines and the sky path's two (0035:T002b).
        CHECK(device.compute_pipelines_created() == 6);
        CHECK_FALSE(builder.brdf_lookup().valid());

        const std::vector<float> rgb = sky();
        EnvironmentBuildResult first = builder.build(source_of(rgb));
        REQUIRE(first.map.has_value());
        CHECK(first.error.empty());
        CHECK(first.stats.jobs == kJobsFirstBuild);
        CHECK(first.stats.source_face_size == 64);
        CHECK(device.compute_jobs_run() == kJobsFirstBuild);
        CHECK(device.rejected_compute_jobs() == 0);

        // The last job is the roughness-1 prefilter of level 5: the specular mip goes
        // Undefined -> ComputeWrite -> ShaderReadOnly, every face.
        REQUIRE(device.last_job_transitions().size() == 2);
        const auto& write = device.last_job_transitions()[0];
        const auto& rest = device.last_job_transitions()[1];
        CHECK(write.image == first.map->specular_cube());
        CHECK(write.range.base_mip == lighting::kEnvironmentSpecularMipCount - 1);
        CHECK(write.range.mip_count == 1);
        CHECK(write.range.layer_count == 6);
        CHECK(write.before == rhi::ResourceState::Undefined);
        CHECK(write.after == rhi::ResourceState::ComputeWrite);
        CHECK(rest.before == rhi::ResourceState::ComputeWrite);
        CHECK(rest.after == rhi::ResourceState::ShaderReadOnly);

        // The persistent resources: the specular cube and the BRDF lookup. The equirect and the
        // source cube chain were released.
        CHECK(builder.brdf_lookup().valid());
        CHECK(device.live_sampled_images() == 2);
        const rhi::SampledImageDesc* cube = device.sampled_image_desc(first.map->specular_cube());
        REQUIRE(cube != nullptr);
        CHECK(cube->cube);
        CHECK(cube->width == lighting::kEnvironmentSpecularFaceSize);
        CHECK(cube->mip_levels == lighting::kEnvironmentSpecularMipCount);
        CHECK(cube->format == rhi::Format::R16G16B16A16_SFLOAT);
        const rhi::SampledImageDesc* lookup = device.sampled_image_desc(builder.brdf_lookup());
        REQUIRE(lookup != nullptr);
        CHECK(lookup->width == lighting::kEnvironmentBrdfLookupSize);
        CHECK(lookup->array_layers == 1);

        CHECK((first.map->params().flags & lighting::kEnvironmentFlagHasEnvironment) != 0);
        CHECK(first.map->params().mip_count == 6.0F);

        // A second build reuses the lookup and keeps both environments independent.
        EnvironmentBuildResult second = builder.build(source_of(rgb));
        REQUIRE(second.map.has_value());
        CHECK(second.stats.jobs == kJobsLaterBuild);
        CHECK(second.map->specular_cube() != first.map->specular_cube());
        CHECK(device.live_sampled_images() == 3);
        first.map.reset();
        CHECK(device.live_sampled_images() == 2);
    }
    CHECK(device.live_sampled_images() == 0);
    CHECK(device.invalid_destroys() == 0);
    CHECK(device.sampled_images_created() == device.sampled_images_destroyed());
}

TEST_CASE("the SH of a build is the SH of its source", "[scene_renderer][environment]") {
    test::CountingDevice device;
    EnvironmentBuilder builder(device);
    const std::vector<float> rgb = sky();
    const EnvironmentBuildResult result = builder.build(source_of(rgb));
    REQUIRE(result.map.has_value());
    const lighting::EnvironmentParams expected = lighting::make_environment_params(
        lighting::project_diffuse_sh(rgb, kWidth, kHeight), lighting::kEnvironmentSpecularMipCount);
    for (std::size_t i = 0; i < 9; ++i) {
        for (std::size_t c = 0; c < 4; ++c) {
            CHECK(result.map->params().diffuse_sh[i][c] == expected.diffuse_sh[i][c]);
        }
    }
}

TEST_CASE("a refused job or a failed creation fails the build and leaks nothing",
          "[scene_renderer][environment]") {
    const std::vector<float> rgb = sky();
    // Every job position of the first build, the lookup (job 1) included.
    for (std::size_t failing_job = 1; failing_job <= kJobsFirstBuild; ++failing_job) {
        CAPTURE(failing_job);
        test::CountingDevice device;
        {
            EnvironmentBuilder builder(device);
            device.fail_compute_job_at(failing_job);
            const EnvironmentBuildResult failed = builder.build(source_of(rgb));
            CHECK_FALSE(failed.map.has_value());
            CHECK_FALSE(failed.error.empty());
            // The lookup survives a later job's failure; a failed lookup job leaves none.
            CHECK(device.live_sampled_images() == (failing_job == 1 ? 0U : 1U));
            CHECK(builder.brdf_lookup().valid() == (failing_job != 1));

            // The builder recovers: the next build succeeds and releases its transients.
            const EnvironmentBuildResult retry = builder.build(source_of(rgb));
            REQUIRE(retry.map.has_value());
            CHECK(device.live_sampled_images() == 2);
        }
        CHECK(device.live_sampled_images() == 0);
        CHECK(device.invalid_destroys() == 0);
    }
    // Every image creation of the first build: the lookup, the equirect, the source cube, the cube.
    for (std::size_t failing_creation = 1; failing_creation <= 4; ++failing_creation) {
        CAPTURE(failing_creation);
        test::CountingDevice device;
        {
            EnvironmentBuilder builder(device);
            device.fail_sampled_image_at(failing_creation);
            const EnvironmentBuildResult failed = builder.build(source_of(rgb));
            CHECK_FALSE(failed.map.has_value());
            CHECK_FALSE(failed.error.empty());
            CHECK(device.live_sampled_images() == (failing_creation == 1 ? 0U : 1U));
        }
        CHECK(device.live_sampled_images() == 0);
        CHECK(device.invalid_destroys() == 0);
    }
}

TEST_CASE("an exception from a job propagates after the transient images were released",
          "[scene_renderer][environment]") {
    const std::vector<float> rgb = sky();
    test::CountingDevice device;
    {
        EnvironmentBuilder builder(device);
        device.throw_in_compute_job_at(5);
        CHECK_THROWS_AS(builder.build(source_of(rgb)), std::runtime_error);
        CHECK(device.live_sampled_images() == 1); // only the lookup, built by the first job
        const EnvironmentBuildResult retry = builder.build(source_of(rgb));
        CHECK(retry.map.has_value());
    }
    CHECK(device.live_sampled_images() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("the environment map outlives a destroyed builder and frees its cube once",
          "[scene_renderer][environment]") {
    test::CountingDevice device;
    std::optional<lighting::EnvironmentMap> kept;
    {
        EnvironmentBuilder builder(device);
        const std::vector<float> rgb = sky();
        kept = std::move(builder.build(source_of(rgb)).map);
    }
    REQUIRE(kept.has_value());
    CHECK(device.live_sampled_images() == 1); // the lookup went with the builder
    kept.reset();
    CHECK(device.live_sampled_images() == 0);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("every job moves what it writes and samples through the documented states",
          "[scene_renderer][environment]") {
    using rhi::ResourceState;
    test::CountingDevice device;
    EnvironmentBuilder builder(device);
    const std::vector<float> rgb = sky();
    const EnvironmentBuildResult result = builder.build(source_of(rgb));
    REQUIRE(result.map.has_value());
    const auto& log = device.job_log();
    REQUIRE(log.size() == kJobsFirstBuild);
    for (const auto& job : log) {
        CHECK(job.dispatches == 1);
    }

    // Job 0, the BRDF lookup: its single level, Undefined -> ComputeWrite -> ShaderReadOnly.
    REQUIRE(log[0].transitions.size() == 2);
    CHECK(log[0].transitions[0].image == builder.brdf_lookup());
    CHECK(log[0].transitions[0].range.layer_count == 1);
    CHECK(log[0].transitions[0].before == ResourceState::Undefined);
    CHECK(log[0].transitions[0].after == ResourceState::ComputeWrite);
    CHECK(log[0].transitions[1].before == ResourceState::ComputeWrite);
    CHECK(log[0].transitions[1].after == ResourceState::ShaderReadOnly);

    // Job 1, the equirect: the uploaded source moves to the compute-readable state, then mip 0 of
    // the source cube is written and left readable by the later jobs.
    REQUIRE(log[1].transitions.size() == 3);
    CHECK(log[1].transitions[0].before == ResourceState::ShaderReadOnly);
    CHECK(log[1].transitions[0].after == ResourceState::ComputeShaderReadOnly);
    const rhi::ImageHandle source_cube = log[1].transitions[1].image;
    CHECK(log[1].transitions[1].range.base_mip == 0);
    CHECK(log[1].transitions[1].range.layer_count == 6);
    CHECK(log[1].transitions[1].before == ResourceState::Undefined);
    CHECK(log[1].transitions[1].after == ResourceState::ComputeWrite);
    CHECK(log[1].transitions[2].before == ResourceState::ComputeWrite);
    CHECK(log[1].transitions[2].after == ResourceState::ComputeShaderReadOnly);

    // Jobs 2 to 7, one downsample per further mip of the source chain: the next mip only.
    for (std::uint32_t mip = 1; mip < kSourceMips; ++mip) {
        CAPTURE(mip);
        const auto& transitions = log[1 + mip].transitions;
        REQUIRE(transitions.size() == 2);
        CHECK(transitions[0].image == source_cube);
        CHECK(transitions[0].range.base_mip == mip);
        CHECK(transitions[0].range.mip_count == 1);
        CHECK(transitions[0].before == ResourceState::Undefined);
        CHECK(transitions[0].after == ResourceState::ComputeWrite);
        CHECK(transitions[1].range.base_mip == mip);
        CHECK(transitions[1].before == ResourceState::ComputeWrite);
        CHECK(transitions[1].after == ResourceState::ComputeShaderReadOnly);
    }

    // The last six jobs, the specular levels in order, each left in the fragment-readable state.
    for (std::uint32_t level = 0; level < lighting::kEnvironmentSpecularMipCount; ++level) {
        CAPTURE(level);
        const auto& transitions = log[kSourceMips + 1 + level].transitions;
        REQUIRE(transitions.size() == 2);
        CHECK(transitions[0].image == result.map->specular_cube());
        CHECK(transitions[0].range.base_mip == level);
        CHECK(transitions[0].range.layer_count == 6);
        CHECK(transitions[0].before == ResourceState::Undefined);
        CHECK(transitions[0].after == ResourceState::ComputeWrite);
        CHECK(transitions[1].before == ResourceState::ComputeWrite);
        CHECK(transitions[1].after == ResourceState::ShaderReadOnly);
    }
}

namespace {

// A sky view as the scene renderer makes it, and the diffuse output buffer of a sky build.
struct SkyInputs {
    rhi::ImageHandle sky_view;
    rhi::BufferHandle diffuse;
};

SkyInputs make_sky_inputs(test::CountingDevice& device) {
    return {.sky_view = device.create_sampled_image(
                {.width = lighting::kAtmosphereSkyViewWidth,
                 .height = lighting::kAtmosphereSkyViewHeight,
                 .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                {}),
            .diffuse = device.create_buffer({.size = rhi::kEnvironmentDiffuseShSize,
                                             .usage = rhi::BufferUsage::StorageBuffer})};
}

} // namespace

TEST_CASE("a sky build renders the cube from the sky view and projects the diffuse on the GPU",
          "[scene_renderer][environment][atmosphere]") {
    // 0035:T002b: the BRDF lookup (first build), the sky cube, the downsample chain of the 128 px
    // source (8 mips), the six prefilter levels and the diffuse projection.
    constexpr std::size_t kSkySourceMips = 8;
    constexpr std::size_t kSkyJobs = 1 + 1 + (kSkySourceMips - 1) + 6 + 1;
    static_assert(kSkyEnvironmentDiffuseFaceSize == 32);

    test::CountingDevice device;
    const SkyInputs inputs = make_sky_inputs(device);
    REQUIRE(inputs.sky_view.valid());
    REQUIRE(inputs.diffuse.valid());
    {
        EnvironmentBuilder builder(device);
        lighting::AtmosphereParams params =
            lighting::make_atmosphere_params(lighting::AtmosphereSettings{});
        params.sun_direction[1] = 1.0F;
        params.sun_illuminance[0] = params.sun_illuminance[1] = params.sun_illuminance[2] = 1.0e5F;
        EnvironmentBuildResult built = builder.build_sky(
            {.sky_view = inputs.sky_view, .params = params, .diffuse_output = inputs.diffuse});
        REQUIRE(built.map.has_value());
        CHECK(built.error.empty());
        CHECK(built.stats.jobs == kSkyJobs);
        CHECK(built.stats.source_face_size == kSkyEnvironmentSourceFaceSize);
        CHECK(device.compute_jobs_run() == kSkyJobs);
        CHECK(device.rejected_compute_jobs() == 0);

        // The sky cube job (after the BRDF lookup): the sky view is read in ComputeShaderReadOnly
        // and handed back in ShaderReadOnly, where the frames sample it.
        const auto& log = device.job_log();
        REQUIRE(log.size() == kSkyJobs);
        const auto& sky_job = log[1].transitions;
        REQUIRE(sky_job.size() == 4);
        CHECK(sky_job.front().image == inputs.sky_view);
        CHECK(sky_job.front().before == rhi::ResourceState::ShaderReadOnly);
        CHECK(sky_job.front().after == rhi::ResourceState::ComputeShaderReadOnly);
        CHECK(sky_job[1].range.layer_count == 6);
        CHECK(sky_job[1].after == rhi::ResourceState::ComputeWrite);
        CHECK(sky_job.back().image == inputs.sky_view);
        CHECK(sky_job.back().after == rhi::ResourceState::ShaderReadOnly);
        CHECK(log[1].dispatches == 1);
        // The projection is one workgroup and transitions nothing (its input chain rests in
        // ComputeShaderReadOnly).
        CHECK(log.back().transitions.empty());
        CHECK(log.back().dispatches == 1);

        // The CPU record carries no diffuse coefficients: the GPU buffer replaces them.
        const lighting::EnvironmentParams& record = built.map->params();
        for (const auto& coefficient : record.diffuse_sh) {
            for (const float value : coefficient) {
                CHECK(value == 0.0F);
            }
        }
        CHECK((record.flags & lighting::kEnvironmentFlagHasEnvironment) != 0);
        CHECK(record.mip_count == 6.0F);

        // Persistent: the sky view, the specular cube and the BRDF lookup; the source chain went.
        CHECK(device.live_sampled_images() == 3);
        const rhi::SampledImageDesc* cube = device.sampled_image_desc(built.map->specular_cube());
        REQUIRE(cube != nullptr);
        CHECK(cube->cube);
        CHECK(cube->width == lighting::kEnvironmentSpecularFaceSize);

        // A later build reuses the lookup.
        EnvironmentBuildResult again = builder.build_sky(
            {.sky_view = inputs.sky_view, .params = params, .diffuse_output = inputs.diffuse});
        REQUIRE(again.map.has_value());
        CHECK(again.stats.jobs == kSkyJobs - 1);
    }
    CHECK(device.live_sampled_images() == 1); // the caller's sky view
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a sky build without its inputs is refused with a cause",
          "[scene_renderer][environment][atmosphere]") {
    test::CountingDevice device;
    const SkyInputs inputs = make_sky_inputs(device);
    EnvironmentBuilder builder(device);
    const EnvironmentBuildResult no_view =
        builder.build_sky({.sky_view = {}, .params = {}, .diffuse_output = inputs.diffuse});
    CHECK_FALSE(no_view.map.has_value());
    CHECK_FALSE(no_view.error.empty());
    const EnvironmentBuildResult no_output =
        builder.build_sky({.sky_view = inputs.sky_view, .params = {}, .diffuse_output = {}});
    CHECK_FALSE(no_output.map.has_value());
    CHECK(device.compute_jobs_run() == 0);
    CHECK(device.live_sampled_images() == 1);
}