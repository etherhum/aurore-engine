// The movement of the particles on a real GPU against its C++ twin (0053:T002). Hidden
// (gpu_bench.hpp); run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/core/camera.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using rhi::BufferRange;

TEST_CASE("the GPU moves the particles like the C++ twin", "[.][gpu][scene_renderer][particles]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kCount = 2048;

        core::Camera camera;
        camera.position = {31.0F, 2.0F, -17.0F};
        camera.target = {30.0F, 1.0F, -30.0F};
        const ParticleParams params =
            make_particle_params({.dust = 1.0F,
                                  .pollen = 1.0F,
                                  .wind_velocity = {4.0F, 0.0F, 2.0F},
                                  .wind_gustiness = 0.5F},
                                 {}, camera, 1280, 720, 50.0F, 12.3, 0.05);
        const ParticleKind& kind = params.kinds[gpu_layouts::kParticlePollen];
        // The places before and after a step of the twin, and how far the GPU's are from the latter
        // in 1/10 mm: a rounding may bring a particle to the other side of the box.
        std::vector<glm::vec4> places;
        for (std::uint32_t slot = 0; slot < kCount; ++slot) {
            const core::Vec3 start = particle_start(kind, slot);
            places.emplace_back(start, 0.0F);
            places.emplace_back(particle_move(params, kind, start), 0.0F);
        }
        const rhi::PipelineHandle pipeline =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/particle_motion.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<ParticleParams> params;
    StructuredBuffer<float4> places;
    RWStructuredBuffer<uint> far;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const ParticleParams params = pass.params[0];
    const ParticleKind kind = params.kinds[kParticlePollen];
    const float3 moved = particle_move(kind, pass.places[id.x * 2].xyz, params.drift,
                                       params.camera_position, params.time, params.time_step);
    const float3 apart = particle_wrap(moved - pass.places[id.x * 2 + 1].xyz, float3(0.0, 0.0, 0.0),
                                       kind.box_size);
    pass.far[id.x] = uint(length(apart) * 10000.0);
}
)");
        const rhi::BufferHandle record = bench.buffer(std::as_bytes(std::span(&params, 1)));
        const rhi::BufferHandle input = bench.buffer(std::as_bytes(std::span(places)));
        const rhi::BufferHandle far = bench.buffer(std::size_t{kCount} * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(pipeline);
            cmd.bind_group(pipeline, "pass",
                           {{"params", BufferRange{.buffer = record}},
                            {"places", BufferRange{.buffer = input}},
                            {"far", BufferRange{.buffer = far}}});
            cmd.dispatch(kCount / 64, 1, 1);
        }));
        CHECK(bench.difference(far, std::vector<std::uint32_t>(kCount, 0U)) == "none");
        for (const rhi::BufferHandle buffer : {record, input, far}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
