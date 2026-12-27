// The life of the leaves on a real GPU (0053:T007, T008): over a slope and a roof beside it, in
// calm air, beside a character that stands and then walks, and in a storm. Hidden (gpu_bench.hpp);
// run it with `aurore_gpu_tests "[gpu][leaves]"`.

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/cover_logic.hpp>
#include <aurore/scene_renderer/leaf_logic.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using rhi::BufferRange;
using rhi::ResourceState;

namespace {

constexpr std::uint32_t kSlots = 2048;
constexpr std::uint32_t kMapSize = 1024;
constexpr std::size_t kSteps = 1200;
// The character comes at the first, walks from the second on and is gone at the third.
constexpr std::size_t kStandStep = 200;
constexpr std::size_t kWalkStep = 400;
constexpr std::size_t kStormStep = 700;
constexpr std::size_t kStepsPerJob = 100;
constexpr std::size_t kRecordStride = 256;
static_assert(sizeof(LeafParams) <= kRecordStride);

// The ground map's depths. The ground rises along x. The roof is a block of 6 m from z = 8 to 14
// and x = -10 to 10. The check below has the same. The map of a standing character has a body
// of 1.8 m.
constexpr const char* kGround = "#include \"" AURORE_SHADERS_DIR "/cover.slang\"\n"
                                R"(
struct PassResources {
    StructuredBuffer<CoverParams> cover;
};
ParameterBlock<PassResources> pass;
[[vk::push_constant]] cbuffer Push { uint body; };
struct Output {
    float4 color : SV_Target;
    float depth : SV_Depth;
};
[shader("fragment")] Output main(float4 position : SV_Position) {
    const CoverParams cover = pass.cover[0];
    const float2 at = (position.xy / float(cover.size) - 0.5) / cover.inverse_extent + cover.center;
    const bool roof = abs(at.x) < 10.0 && abs(at.y - 11.0) < 3.0;
    Output output;
    output.color = float4(0.0, 0.0, 0.0, 1.0);
    const float height = body != 0 && distance(at, float2(0.0, 4.0)) < 0.4 ? 1.8 : 0.3 * at.x;
    output.depth = (cover.top - (roof ? 6.0 : height)) / cover.depth_range;
    return output;
}
)";

// What each step does wrong, by slot, and at the end the sums of what must have happened.
constexpr const char* kCheck = "#include \"" AURORE_SHADERS_DIR "/layouts/leaves.slang\"\n"
                               R"(
struct Seen {
    uint state;
    float size;
    uint wrong;
    uint calm_rises;
    uint storm_rises;
    uint walk_rises;
    uint falls;
};
struct PassResources {
    StructuredBuffer<LeafParams> params;
    StructuredBuffer<Leaf> leaves;
    RWStructuredBuffer<Seen> seen;
};
ParameterBlock<PassResources> pass;
float3 turned(float4 q, float3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const LeafParams params = pass.params[0];
    const Leaf leaf = pass.leaves[id.x];
    Seen seen = pass.seen[id.x];
    const float3 p = leaf.position;
    const bool first = (params.flags & kLeavesSpread) != 0u;
    const float roof = max(abs(p.x) - 10.0, abs(p.z - 11.0) - 3.0);
    const float height = roof < 0.0 ? 6.0 : 0.3 * p.x;
    const float from_feet = params.feet_radius > 0.0 ? distance(p.xz, params.feet.xz) : 1000.0;
    // One that flew under the roof goes on there until it is gone.
    const bool under = leaf.state == kLeafFlying && leaf.left > 0.0 && leaf.left <= 1.0;
    if (leaf.size > 0.0 && abs(roof) > 0.15 && from_feet > 0.7 && !under) {
        if (p.y < height - 0.02) seen.wrong |= 1u;
        if (leaf.state == kLeafLying) {
            if (p.y > height + 0.02) seen.wrong |= 2u;
            const float3 up = roof < 0.0 ? float3(0.0, 1.0, 0.0) : normalize(float3(-0.3, 1.0, 0.0));
            if (leaf.age > 0.6 && dot(turned(leaf.rotation, float3(0.0, 0.0, 1.0)), up) < 0.99) {
                seen.wrong |= 4u;
            }
        }
    }
    if (!first && abs(leaf.size - seen.size) > 0.004) seen.wrong |= 8u; // it appears, or goes away
    if (abs(length(leaf.rotation) - 1.0) > 0.01 && leaf.size > 0.0) seen.wrong |= 16u;
    if (!first && seen.state == kLeafLying && leaf.state == kLeafFlying) {
        const bool walks = length(params.feet_velocity) > 0.0;
        if (params.wind.z > 0.0) ++seen.storm_rises;
        else if (walks && from_feet < 1.0) ++seen.walk_rises;
        else ++seen.calm_rises;
    }
    if (!first && seen.state == kLeafFlying && leaf.state == kLeafLying) ++seen.falls;
    seen.state = leaf.state;
    seen.size = leaf.size;
    pass.seen[id.x] = seen;
}
)";
constexpr const char* kSum = R"(
struct Seen { uint state; float size; uint wrong; uint calm_rises; uint storm_rises; uint walk_rises; uint falls; };
struct PassResources {
    StructuredBuffer<Seen> seen;
    RWStructuredBuffer<uint> result;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main() {
    uint wrong = 0, shown = 0, calm = 0, storm = 0, walk = 0, falls = 0;
    for (uint i = 0; i < 2048; ++i) {
        const Seen seen = pass.seen[i];
        wrong |= seen.wrong;
        shown += seen.size > 0.0 ? 1 : 0;
        calm += seen.calm_rises;
        storm += seen.storm_rises;
        walk += seen.walk_rises;
        falls += seen.falls;
    }
    pass.result[0] = wrong;
    pass.result[1] = shown > 500 ? 1 : 0;
    pass.result[2] = calm;
    pass.result[3] = storm > 200 ? 1 : 0;
    pass.result[4] = falls > 200 ? 1 : 0;
    pass.result[5] = walk > 20 ? 1 : 0;
}
)";

} // namespace

TEST_CASE("leaves fall from the crowns, lie on what is below and rise in a gust",
          "[.][gpu][scene_renderer][leaves]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const CoverParams cover = make_cover_params(core::Vec3{0.0F}, kMapSize);
        const rhi::BufferHandle cover_record = bench.buffer(std::as_bytes(std::span(&cover, 1)));
        const rhi::ImageHandle color = bench.target(kMapSize);
        const auto full_screen =
            bench.compile_file(rhi::ShaderStage::Vertex, "environment_background.vert.slang");
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, kGround);
        rhi::GraphicsPipelineDesc draw_ground;
        draw_ground.vertex_shader = full_screen.module_desc();
        draw_ground.fragment_shader = fragment.module_desc();
        draw_ground.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
        draw_ground.depth_attachment_format = rhi::Format::D32_SFLOAT;
        draw_ground.depth_test_enable = true;
        draw_ground.depth_write_enable = true;
        draw_ground.cull_mode = rhi::CullMode::None;
        draw_ground.push_constant_size = sizeof(std::uint32_t);
        const rhi::PipelineHandle ground = device.create_graphics_pipeline(draw_ground);
        std::array<rhi::ImageHandle, 2> maps{}; // without and with the standing character
        for (std::uint32_t body = 0; body < maps.size(); ++body) {
            const rhi::ImageHandle map = device.create_image(
                {.width = kMapSize,
                 .height = kMapSize,
                 .format = rhi::Format::D32_SFLOAT,
                 .usage = rhi::ImageUsage::DepthStencilAttachment | rhi::ImageUsage::Sampled,
                 .memory = rhi::MemoryUsage::GpuOnly});
            maps.at(body) = map;
            REQUIRE(bench.draw_into({.color_image = color,
                                     .depth_image = map,
                                     .depth_ops = {.store = rhi::StoreOp::Store}},
                                    [&](rhi::CommandList& cmd) {
                                        cmd.bind_pipeline(ground);
                                        cmd.bind_group(
                                            ground, "pass",
                                            {{"cover", BufferRange{.buffer = cover_record}}});
                                        cmd.push_constants(ground, &body, sizeof(body));
                                        cmd.draw(3);
                                    }));
            REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                cmd.transition_image(map, ResourceState::DepthAttachmentWrite,
                                     ResourceState::ShaderReadOnly);
            }));
        }
        std::vector<LeafCrown> crowns(2);
        const auto crown = [](LeafCrown& to, const std::array<float, 3>& center) {
            std::ranges::copy(center, std::begin(to.center));
            to.half_width = 5.0F;
            to.half_height = 2.0F;
        };
        crown(crowns[0], {0.0F, 9.0F, 4.0F});
        crown(crowns[1], {-6.0F, 6.0F, -12.0F});
        crowns = crowns_near(crowns, core::Vec3{0.0F, 2.0F, 0.0F});

        std::vector<std::byte> records(kSteps * kRecordStride);
        GrassTrail trail;
        float x = 0.0F; // of the character
        for (std::size_t step = 0; step < kSteps; ++step) {
            const bool storm = step >= kStormStep;
            const double time = static_cast<double>(step) / 60.0;
            std::vector<GrassPusher> pushers;
            if (step >= kStandStep && !storm) {
                // It walks to and fro below a crown.
                const bool back = ((step - kStandStep) / 100) % 2 == 1;
                x += step < kWalkStep ? 0.0F : (back ? -4.0F : 4.0F) / 60.0F;
                trail.record(x, 4.0F, 0.3F, time);
                pushers = trail.pushers(time);
            }
            const LeafParams params = make_leaf_params(
                {.leaves = 1.0F,
                 .wind_velocity = {0.0F, 0.0F, storm ? 10.0F : 0.0F},
                 .wind_gustiness = 0.8F,
                 .pushers = pushers,
                 .feet_height = 0.3F * x},
                kSlots, crowns, core::Vec3{0.0F, 2.0F, 0.0F}, time, 1.0 / 60.0, step == 0);
            std::memcpy(&records[step * kRecordStride], &params, sizeof(params));
        }
        const rhi::PipelineHandle simulation = device.create_compute_pipeline(
            {.compute_shader =
                 bench.compile_file(rhi::ShaderStage::Compute, "leaves.comp.slang").module_desc()});
        const rhi::PipelineHandle check = bench.compute_pipeline(kCheck);
        const rhi::PipelineHandle sum = bench.compute_pipeline(kSum);
        const rhi::BufferHandle params = bench.buffer(std::span(records));
        const rhi::BufferHandle crown_records = bench.buffer(std::as_bytes(std::span(crowns)));
        const std::vector<std::byte> nothing(kSlots * sizeof(Leaf));
        const std::array leaves{bench.buffer(std::span(nothing)), bench.buffer(std::span(nothing))};
        const std::array seen{bench.buffer(std::span(nothing)), bench.buffer(std::span(nothing))};
        const rhi::BufferHandle result = bench.buffer(6 * sizeof(std::uint32_t));

        for (std::size_t run = 0; run < leaves.size(); ++run) {
            for (std::size_t start = 0; start < kSteps; start += kStepsPerJob) {
                REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                    const auto wait = [&](rhi::BufferHandle buffer) {
                        const std::array barrier{
                            rhi::BufferBarrier{.buffer = buffer,
                                               .before = ResourceState::ComputeReadWrite,
                                               .after = ResourceState::ComputeReadWrite}};
                        cmd.barriers({}, barrier, {});
                    };
                    for (std::size_t step = start; step < start + kStepsPerJob; ++step) {
                        const BufferRange record{.buffer = params,
                                                 .offset = step * kRecordStride,
                                                 .size = sizeof(LeafParams)};
                        const bool body = step >= kStandStep && step < kWalkStep;
                        cmd.bind_pipeline(simulation);
                        cmd.bind_group(simulation, "pass",
                                       {{"params", record},
                                        {"crowns", BufferRange{.buffer = crown_records}},
                                        {"leaves", BufferRange{.buffer = leaves.at(run)}},
                                        {"cover", BufferRange{.buffer = cover_record}},
                                        {"ground_map",
                                         rhi::SampledTextureView{.image = maps.at(body ? 1 : 0)}}});
                        cmd.dispatch(kSlots / gpu_layouts::kLeafGroupSize, 1, 1);
                        wait(leaves.at(run));
                        cmd.bind_pipeline(check);
                        cmd.bind_group(check, "pass",
                                       {{"params", record},
                                        {"leaves", BufferRange{.buffer = leaves.at(run)}},
                                        {"seen", BufferRange{.buffer = seen.at(run)}}});
                        cmd.dispatch(kSlots / 64, 1, 1);
                        wait(seen.at(run));
                        wait(leaves.at(run));
                    }
                }));
            }
        }
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(sum);
            cmd.bind_group(sum, "pass",
                           {{"seen", BufferRange{.buffer = seen[0]}},
                            {"result", BufferRange{.buffer = result}}});
            cmd.dispatch(1, 1, 1);
        }));
        // Nothing wrong, many shown, none that rises in calm air, many in the storm, many falls and
        // many that rise beside the walking character.
        CHECK(bench.difference(result, std::vector<std::uint32_t>{0, 1, 0, 1, 1, 1}) == "none");
        CHECK(bench.difference(leaves[0], leaves[1], nothing.size()) == "none");

        for (const rhi::ImageHandle map : maps) {
            device.destroy_image(map);
        }
        device.destroy_image(color);
        for (const rhi::BufferHandle buffer : {params, crown_records, cover_record, leaves[0],
                                               leaves[1], seen[0], seen[1], result}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
