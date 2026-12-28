// The light culling pass and the falloff of the lights on a real GPU, against their C++ twins
// (0025:T002). Hidden (gpu_bench.hpp); run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/core/camera.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/lighting/light_culling.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::lighting;
using rhi::BufferRange;

TEST_CASE("the GPU lists the lights of each cluster as the twin does",
          "[.][gpu][lighting][light_culling]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        core::Camera camera;
        camera.position = {2.0F, 3.0F, 9.0F};
        camera.target = {-1.0F, 1.0F, 0.0F};
        camera.aspect = 16.0F / 9.0F;
        const ClusterView view{.view = camera.view(),
                               .near_plane = 0.1F,
                               .far_plane = 120.0F,
                               .tan_half_fov_y = std::tan(camera.fov_radians * 0.5F),
                               .aspect = camera.aspect};

        // The sun, then spots from 1 to 170 degrees and point lights in turn. The lists never fill.
        std::mt19937 random(52);
        std::uniform_real_distribution<float> unit(0.0F, 1.0F);
        std::vector<LightData> lights(1);
        for (std::uint32_t i = 0; i < kMaxLightsPerCluster; ++i) {
            LightData light;
            const bool point = i % 4 == 3;
            light.type = static_cast<std::uint32_t>(point ? LightType::Point : LightType::Spot);
            light.range = 5.0F + (unit(random) * 40.0F);
            const glm::vec3 axis = glm::normalize(
                glm::vec3(unit(random), unit(random), unit(random)) - glm::vec3(0.5F));
            for (int k = 0; k < 3; ++k) {
                light.position_or_direction[k] = (unit(random) - 0.5F) * 30.0F;
                light.direction[k] = axis[k];
            }
            const float outer = std::pow(170.0F, unit(random));
            const SpotCone cone = spot_cone(outer * unit(random), outer);
            light.cone_scale = cone.scale;
            light.cone_offset = cone.offset;
            light.fog_strength = 3.0F * unit(random);
            lights.push_back(light);
        }

        // One bit for each light, as the lists keep their order.
        std::vector<std::uint32_t> expected(kClusterCount, 0);
        std::uint32_t kept = 0;
        for (std::uint32_t cell = 0; cell < kClusterCount; ++cell) {
            const ClusterBounds bounds =
                cluster_bounds(view, cell % kClusterGridX, cell / kClusterGridX % kClusterGridY,
                               cell / (kClusterGridX * kClusterGridY));
            for (std::uint32_t i = 1; i < lights.size(); ++i) {
                if (light_reaches_cluster(lights[i], view.view, bounds)) {
                    expected[cell] |= 1U << (i - 1);
                    ++kept;
                }
            }
        }
        CHECK(kept > kClusterCount / 4);

        gpu_layouts::CullingPushConstants push{};
        std::memcpy(push.view, glm::value_ptr(view.view), sizeof(push.view));
        push.near_plane = view.near_plane;
        push.far_plane = view.far_plane;
        push.tan_half_fov_y = view.tan_half_fov_y;
        push.aspect = view.aspect;
        push.light_count = static_cast<std::uint32_t>(lights.size());
        const rhi::PipelineHandle cull = bench.compute_pipeline(
            "#include \"" AURORE_SHADERS_DIR "/light_culling.comp.slang\"\n", sizeof(push));
        const rhi::PipelineHandle read =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/punctual_light.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<ClusterLightRange> cluster_ranges;
    StructuredBuffer<uint> light_indices;
    RWStructuredBuffer<uint> found;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const ClusterLightRange range = pass.cluster_ranges[id.x];
    uint bits = 0;
    for (uint i = 0; i < range.count; ++i) {
        bits |= 1u << (pass.light_indices[range.offset + i] - 1);
    }
    pass.found[id.x] = bits;
}
)");
        const auto bytes = [](const auto& values) { return std::as_bytes(std::span(values)); };
        const rhi::BufferHandle records = bench.buffer(bytes(lights));
        const rhi::BufferHandle ranges = bench.buffer(kClusterCount * sizeof(ClusterLightRange));
        const rhi::BufferHandle indices =
            bench.buffer(kLightIndexListCapacity * sizeof(std::uint32_t));
        const rhi::BufferHandle found = bench.buffer(bytes(expected).size());
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(cull);
            cmd.bind_group(cull, "pass",
                           {{"lights", BufferRange{.buffer = records}},
                            {"cluster_ranges", BufferRange{.buffer = ranges}},
                            {"light_indices", BufferRange{.buffer = indices}}});
            cmd.push_constants(cull, &push, sizeof(push));
            cmd.dispatch(kClusterGridX, kClusterGridY, kClusterGridZ);
        }));
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(read);
            cmd.bind_group(read, "pass",
                           {{"cluster_ranges", BufferRange{.buffer = ranges}},
                            {"light_indices", BufferRange{.buffer = indices}},
                            {"found", BufferRange{.buffer = found}}});
            cmd.dispatch(kClusterCount / 64, 1, 1);
        }));
        CHECK(bench.difference(found, expected) == "none");

        // The falloff at places around the lights, and what they bring to the fog there.
        const FogParams fog = make_fog_params(FogSettings{.density = 0.1F, .anisotropy = 0.6F});
        std::vector<glm::vec4> places; // the place, and what the twin says
        std::vector<float> scattered;
        for (std::uint32_t i = 0; i < 4096; ++i) {
            const LightData& light = lights[1 + (i % (lights.size() - 1))];
            const glm::vec3 position{light.position_or_direction[0], light.position_or_direction[1],
                                     light.position_or_direction[2]};
            const glm::vec3 axis{light.direction[0], light.direction[1], light.direction[2]};
            const glm::vec3 beside =
                (glm::vec3(unit(random), unit(random), unit(random)) - 0.5F) * unit(random);
            const glm::vec3 place =
                position + (glm::normalize(axis + beside) * (unit(random) * light.range));
            const glm::vec3 to_light = position - place;
            const float distance = glm::length(to_light);
            places.emplace_back(place, punctual_light_attenuation(
                                           light, to_light / std::max(distance, 1e-4F), distance));
            scattered.push_back(
                fog_light_radiance(fog, light, place, glm::normalize(place - camera.position)).x);
        }
        const rhi::PipelineHandle shine =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/fog_common.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<LightData> lights;
    StructuredBuffer<float4> places;
    StructuredBuffer<float> scattered;
    StructuredBuffer<FogParams> fog;
    RWStructuredBuffer<uint> wrong;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const LightData light = pass.lights[1 + id.x % 32];
    const float4 place = pass.places[id.x];
    const float3 to_light = light.position_or_direction - place.xyz;
    const float distance = length(to_light);
    const float found = punctual_light_attenuation(light, to_light / max(distance, 1e-4), distance);
    // The rounding of a narrow cone's cosine is what its falloff can be off by.
    const float allowed = 2e-6 + 1e-6 * light.cone_scale / (distance * distance + 1.0);
    pass.wrong[id.x] = abs(found - place.w) <= allowed ? 0 : 1;
    const float3 camera = float3(2.0, 3.0, 9.0);
    const float in_fog =
        fog_light_radiance(pass.fog[0], light, place.xyz, normalize(place.xyz - camera)).x;
    // The phase is at most 0.8 and the strength 3.
    if (abs(in_fog - pass.scattered[id.x]) > 3.0 * allowed + 1e-4 * in_fog) {
        pass.wrong[id.x] |= 2;
    }
}
)");
        const rhi::BufferHandle where = bench.buffer(bytes(places));
        const rhi::BufferHandle in_fog = bench.buffer(bytes(scattered));
        const rhi::BufferHandle fog_record = bench.buffer(std::as_bytes(std::span(&fog, 1)));
        const rhi::BufferHandle wrong = bench.buffer(places.size() * sizeof(std::uint32_t));
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(shine);
            cmd.bind_group(shine, "pass",
                           {{"lights", BufferRange{.buffer = records}},
                            {"places", BufferRange{.buffer = where}},
                            {"scattered", BufferRange{.buffer = in_fog}},
                            {"fog", BufferRange{.buffer = fog_record}},
                            {"wrong", BufferRange{.buffer = wrong}}});
            cmd.dispatch(static_cast<std::uint32_t>(places.size() / 64), 1, 1);
        }));
        CHECK(bench.difference(wrong, std::vector<std::uint32_t>(places.size(), 0)) == "none");
        for (const rhi::BufferHandle buffer :
             {records, ranges, indices, found, where, in_fog, fog_record, wrong}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
