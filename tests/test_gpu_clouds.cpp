// 0052:T003 (ADR-0055): the shaders compute the clouds' images and density as their CPU reference
// (aurore/lighting/clouds.hpp) does.
#include <aurore/lighting/clouds.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <span>
#include <tuple>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using rhi::ResourceState;

namespace {

constexpr std::uint32_t kPoints = 512;

// The points cross both layers over the whole map.
glm::vec4 point(std::uint32_t i) {
    const auto n = static_cast<float>(i);
    return {std::fmod(n * 7919.0F, 60000.0F) - 30000.0F,
            i % 2 == 0 ? 1210.0F + std::fmod(n * 37.0F, 1100.0F)
                       : 4505.0F + std::fmod(n * 13.0F, 190.0F),
            std::fmod(n * 5003.0F, 60000.0F) - 30000.0F, 0.0F};
}

} // namespace

TEST_CASE("the clouds of the GPU are those of the CPU reference", "[.][gpu][clouds]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const auto image = [&](std::uint32_t size, std::uint32_t depth) {
            const rhi::ImageHandle created = device.create_sampled_image(
                {.width = size,
                 .height = size,
                 .format = rhi::Format::R8G8B8A8_UNORM,
                 .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                 .depth = depth},
                {});
            REQUIRE(created.valid());
            return created;
        };
        const auto pipeline = [&](const char* file, std::uint32_t push_constant_size) {
            const auto shader = bench.compile_file(rhi::ShaderStage::Compute, file);
            return device.create_compute_pipeline(
                {.compute_shader = shader.module_desc(), .push_constant_size = push_constant_size});
        };
        const rhi::ImageHandle shape = image(lighting::kCloudShapeSize, lighting::kCloudShapeSize);
        const rhi::ImageHandle detail =
            image(lighting::kCloudDetailSize, lighting::kCloudDetailSize);
        const rhi::ImageHandle map = image(lighting::kCloudMapSize, 1);
        const rhi::PipelineHandle noise =
            pipeline("cloud_noise.comp.slang", sizeof(gpu_layouts::CloudNoisePushConstants));
        const rhi::PipelineHandle make_map =
            pipeline("cloud_map.comp.slang", sizeof(gpu_layouts::CloudMapPushConstants));
        // Its extinction, and whether the same without the detail noise is there too.
        const rhi::ImageHandle thin = image(lighting::kCloudThinMapSize, 1);
        const rhi::PipelineHandle make_thin =
            pipeline("cloud_thin_map.comp.slang", sizeof(gpu_layouts::CloudThinMapPushConstants));
        const rhi::PipelineHandle read_thin = bench.compute_pipeline(R"(
struct PassResources {
    Texture2D<float4> thin;
    StructuredBuffer<float2> expected;
    RWStructuredBuffer<uint> wrong;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const int3 texel = int3(int((id.x * 37) % 1024), int((id.x * 91) % 1024), 0);
    const float2 error = abs(pass.thin.Load(texel).rg - pass.expected[id.x]);
    pass.wrong[id.x] = max(error.x, error.y) < 0.01 ? 0 : 1 + uint(max(error.x, error.y) * 1000.0);
}
)");
        const rhi::PipelineHandle read =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/cloud_common.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<CloudParams> clouds;
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    SamplerState linear_repeat;
    StructuredBuffer<float4> points;
    StructuredBuffer<float> expected;
    RWStructuredBuffer<uint> wrong;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    CloudImages images;
    images.params = pass.clouds[0];
    images.map = pass.map;
    images.shape = pass.shape;
    images.detail = pass.detail;
    images.linear_repeat = pass.linear_repeat;
    const float3 p = pass.points[id.x].xyz;
    const float found = cloud_extinction(images, float3(p.x, 0.0, p.z), p.y, true);
    const float coarse = cloud_extinction(images, float3(p.x, 0.0, p.z), p.y, false);
    // In parts of the density of a heart. A sampler may filter with 8 bits.
    const float error = abs(found - pass.expected[id.x]) / images.params.density;
    pass.wrong[id.x] = error < 0.06 && !(found > 0.0 && coarse <= 0.0) ? 0 : 1 + uint(error * 1000.0);
}
)");

        const rhi::PipelineHandle shade =
            pipeline("cloud_shadow.comp.slang", sizeof(gpu_layouts::CloudShadowPushConstants));
        // The visibility that the map gives to points on the ground and above the clouds, against
        // short steps from there towards the sun.
        const rhi::PipelineHandle read_shadow =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/cloud_common.slang\"\n"
                                   "#include \"" AURORE_SHADERS_DIR "/cloud_shadow.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<CloudParams> clouds;
    StructuredBuffer<CloudShadowParams> shadow;
    Texture2D<float4> map;
    Texture3D<float4> shape;
    Texture3D<float4> detail;
    Texture2D<float4> shadow_map;
    SamplerState linear_repeat;
    SamplerState linear_clamp;
    RWStructuredBuffer<uint> wrong;
};
ParameterBlock<PassResources> pass;
static const float kRadius = 6360000.0;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    CloudImages images;
    images.params = pass.clouds[0];
    images.map = pass.map;
    images.shape = pass.shape;
    images.detail = pass.detail;
    images.linear_repeat = pass.linear_repeat;
    const CloudShadowParams shadow = pass.shadow[0];
    // The centre of a texel, so that no filter counts, on the ground.
    const float2 uv = (float2((id.x * 37) % 230 + 13, (id.x * 91) % 230 + 13) + 0.5) / 256.0;
    const float2 plane = (uv - 0.5 - shadow.centre_offset) / shadow.inverse_extent;
    float3 offset = shadow.right * plane.x + shadow.up * plane.y;
    offset -= shadow.toward_sun * ((shadow.origin.y + offset.y) / shadow.toward_sun.y);
    const float above = 6000.0 / shadow.toward_sun.y;
    float optical_depth = 0.0;
    for (uint s = 0; s < 1000; ++s) {
        const float3 there = offset + shadow.toward_sun * ((float(s) + 0.5) * above / 1000.0);
        optical_depth += cloud_extinction(images, shadow.origin + there,
                                          cloud_altitude(there, shadow.origin.y, kRadius), false) *
                         above / 1000.0;
    }
    const float found = cloud_shadow_visibility(shadow, pass.shadow_map, pass.linear_clamp,
                                                shadow.origin + offset);
    const float over = cloud_shadow_visibility(shadow, pass.shadow_map, pass.linear_clamp,
                                               shadow.origin + offset + shadow.toward_sun * above);
    const float error = max(abs(found - exp(-optical_depth)), 1.0 - over);
    pass.wrong[id.x] = error < 0.15 ? 0 : 1 + uint(error * 1000.0);
    // The points see shadow and light.
    if (optical_depth > 3.0) {
        pass.wrong[512] = 1;
    } else if (optical_depth < 0.01) {
        pass.wrong[513] = 1;
    }
}
)");

        const lighting::CloudSettings settings{.low = {.coverage = 0.6F},
                                               .high = {.coverage = 0.8F, .base_height = 4500.0F}};
        const lighting::CloudParams params =
            lighting::make_cloud_params(settings, {1234.5, 0.0, 30011.0});
        std::vector<glm::vec4> points(kPoints);
        std::vector<float> expected(kPoints);
        std::uint32_t clouds = 0;
        for (std::uint32_t i = 0; i < kPoints; ++i) {
            points[i] = point(i);
            expected[i] =
                lighting::cloud_extinction(params, {points[i].x, 0.0F, points[i].z}, points[i].y);
            clouds += expected[i] > 0.0F ? 1U : 0U;
        }
        CHECK(clouds > kPoints / 5); // the comparison sees clouds and empty air
        CHECK(clouds < kPoints - (kPoints / 10));

        const rhi::BufferHandle record = bench.buffer(std::as_bytes(std::span(&params, 1)));
        const rhi::BufferHandle point_buffer = bench.buffer(std::as_bytes(std::span(points)));
        const rhi::BufferHandle expected_buffer = bench.buffer(std::as_bytes(std::span(expected)));
        const rhi::BufferHandle wrong = bench.buffer(std::size_t{kPoints} * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            const std::array images{shape, detail, map};
            for (const rhi::ImageHandle written : images) {
                cmd.transition_image(written, ResourceState::Undefined,
                                     ResourceState::ComputeWrite);
            }
            cmd.bind_pipeline(noise);
            for (const auto& [target, kind, size] :
                 {std::tuple{shape, gpu_layouts::kCloudNoiseShape, lighting::kCloudShapeSize},
                  std::tuple{detail, gpu_layouts::kCloudNoiseDetail, lighting::kCloudDetailSize}}) {
                cmd.bind_group(noise, "pass",
                               {{"destination", rhi::StorageTextureView{.image = target}}});
                const gpu_layouts::CloudNoisePushConstants push{.kind = kind, .size = size};
                cmd.push_constants(noise, &push, sizeof(push));
                cmd.dispatch(size / 4, size / 4, size / 4);
            }
            cmd.bind_pipeline(make_map);
            cmd.bind_group(make_map, "pass",
                           {{"destination", rhi::StorageTextureView{.image = map}}});
            const gpu_layouts::CloudMapPushConstants push{
                .coverage = {settings.low.coverage, settings.high.coverage},
                .size = lighting::kCloudMapSize};
            cmd.push_constants(make_map, &push, sizeof(push));
            cmd.dispatch(lighting::kCloudMapSize / 8, lighting::kCloudMapSize / 8, 1);
            for (const rhi::ImageHandle written : images) {
                cmd.transition_image(written, ResourceState::ComputeWrite,
                                     ResourceState::ComputeShaderReadOnly);
            }
            cmd.bind_pipeline(read);
            cmd.bind_group(read, "pass",
                           {{"clouds", rhi::BufferRange{.buffer = record}},
                            {"map", rhi::SampledTextureView{.image = map}},
                            {"shape", rhi::SampledTextureView{.image = shape}},
                            {"detail", rhi::SampledTextureView{.image = detail}},
                            {"linear_repeat", rhi::StaticSampler::LinearRepeat},
                            {"points", rhi::BufferRange{.buffer = point_buffer}},
                            {"expected", rhi::BufferRange{.buffer = expected_buffer}},
                            {"wrong", rhi::BufferRange{.buffer = wrong}}});
            cmd.dispatch(kPoints / 64, 1, 1);
        }));
        CHECK(bench.difference(wrong, std::vector<std::uint32_t>(kPoints, 0)) == "none");

        std::vector<glm::vec2> pattern(kPoints);
        for (std::uint32_t i = 0; i < kPoints; ++i) {
            pattern[i] = lighting::cloud_thin_texel(
                (glm::vec2((i * 37) % 1024, (i * 91) % 1024) + 0.5F) / 1024.0F);
        }
        const rhi::BufferHandle pattern_buffer = bench.buffer(std::as_bytes(std::span(pattern)));
        const rhi::BufferHandle wrong_thin = bench.buffer(std::size_t{kPoints} * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.transition_image(thin, ResourceState::Undefined, ResourceState::ComputeWrite);
            cmd.bind_pipeline(make_thin);
            cmd.bind_group(make_thin, "pass",
                           {{"destination", rhi::StorageTextureView{.image = thin}}});
            const gpu_layouts::CloudThinMapPushConstants push{.size = lighting::kCloudThinMapSize};
            cmd.push_constants(make_thin, &push, sizeof(push));
            cmd.dispatch(lighting::kCloudThinMapSize / 8, lighting::kCloudThinMapSize / 8, 1);
            cmd.transition_image(thin, ResourceState::ComputeWrite,
                                 ResourceState::ComputeShaderReadOnly);
            cmd.bind_pipeline(read_thin);
            cmd.bind_group(read_thin, "pass",
                           {{"thin", rhi::SampledTextureView{.image = thin}},
                            {"expected", rhi::BufferRange{.buffer = pattern_buffer}},
                            {"wrong", rhi::BufferRange{.buffer = wrong_thin}}});
            cmd.dispatch(kPoints / 64, 1, 1);
        }));
        CHECK(bench.difference(wrong_thin, std::vector<std::uint32_t>(kPoints, 0)) == "none");

        lighting::CloudShadowParams shadow = lighting::make_cloud_shadow_params(
            settings, {310.0F, 40.0F, -95.0F}, glm::normalize(glm::vec3(0.5F, 0.6F, -0.3F)), 256);
        shadow.flags = lighting::kCloudShadowReadable;
        const rhi::BufferHandle shadow_record = bench.buffer(std::as_bytes(std::span(&shadow, 1)));
        const rhi::BufferHandle errors = bench.buffer(std::size_t{kPoints + 2} * 4);
        const rhi::ImageHandle shadow_map = device.create_sampled_image(
            {.width = 256,
             .height = 256,
             .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
            {});
        REQUIRE(shadow_map.valid());
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.transition_image(shadow_map, ResourceState::Undefined, ResourceState::ComputeWrite);
            cmd.bind_pipeline(shade);
            cmd.bind_group(shade, "pass",
                           {{"clouds", rhi::BufferRange{.buffer = record}},
                            {"shadow", rhi::BufferRange{.buffer = shadow_record}},
                            {"map", rhi::SampledTextureView{.image = map}},
                            {"shape", rhi::SampledTextureView{.image = shape}},
                            {"detail", rhi::SampledTextureView{.image = detail}},
                            {"linear_repeat", rhi::StaticSampler::LinearRepeat},
                            {"destination", rhi::StorageTextureView{.image = shadow_map}}});
            const gpu_layouts::CloudShadowPushConstants push{
                .size = 256, .radius = 6360000.0F, .most_steps = 20.0F};
            cmd.push_constants(shade, &push, sizeof(push));
            cmd.dispatch(32, 32, 1);
            cmd.transition_image(shadow_map, ResourceState::ComputeWrite,
                                 ResourceState::ComputeShaderReadOnly);
            cmd.bind_pipeline(read_shadow);
            cmd.bind_group(read_shadow, "pass",
                           {{"clouds", rhi::BufferRange{.buffer = record}},
                            {"shadow", rhi::BufferRange{.buffer = shadow_record}},
                            {"map", rhi::SampledTextureView{.image = map}},
                            {"shape", rhi::SampledTextureView{.image = shape}},
                            {"detail", rhi::SampledTextureView{.image = detail}},
                            {"shadow_map", rhi::SampledTextureView{.image = shadow_map}},
                            {"linear_repeat", rhi::StaticSampler::LinearRepeat},
                            {"linear_clamp", rhi::StaticSampler::LinearClamp},
                            {"wrong", rhi::BufferRange{.buffer = errors}}});
            cmd.dispatch(kPoints / 64, 1, 1);
        }));
        std::vector<std::uint32_t> right(kPoints + 2, 0);
        right[kPoints] = 1;
        right[kPoints + 1] = 1;
        CHECK(bench.difference(errors, right) == "none");

        for (const rhi::BufferHandle buffer :
             {record, point_buffer, expected_buffer, wrong, shadow_record, errors}) {
            device.destroy_buffer(buffer);
        }
        for (const rhi::ImageHandle created : {shape, detail, map, shadow_map}) {
            device.destroy_image(created);
        }
        for (const rhi::PipelineHandle created : {noise, make_map, read, shade, read_shadow}) {
            device.destroy_pipeline(created);
        }
    }
    log.check_clean();
}
