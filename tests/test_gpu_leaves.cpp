// The life of the leaves on a real GPU (0053:T007): over a slope and a roof beside it, in calm air
// and then in a storm. Hidden (gpu_bench.hpp); run it with `aurore_gpu_tests "[gpu][leaves]"`.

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
constexpr std::size_t kCalmSteps = 400;
constexpr std::size_t kStepsPerJob = 100;
constexpr std::size_t kRecordStride = 256;
static_assert(sizeof(LeafParams) <= kRecordStride);

// The ground map's depths. The ground rises along x. The roof is a block of 6 m from z = 8 to 14
// and x = -10 to 10. The check below has the same.
constexpr const char* kGround = "#include \"" AURORE_SHADERS_DIR "/cover.slang\"\n"
                                R"(
struct PassResources {
    StructuredBuffer<CoverParams> cover;
};
ParameterBlock<PassResources> pass;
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
    output.depth = (cover.top - (roof ? 6.0 : 0.3 * at.x)) / cover.depth_range;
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
    if (leaf.size > 0.0 && abs(roof) > 0.15) {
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
        if (params.wind.z > 0.0) ++seen.storm_rises; else ++seen.calm_rises;
    }
    if (!first && seen.state == kLeafFlying && leaf.state == kLeafLying) ++seen.falls;
    seen.state = leaf.state;
    seen.size = leaf.size;
    pass.seen[id.x] = seen;
}
)";
constexpr const char* kSum = R"(
struct Seen { uint state; float size; uint wrong; uint calm_rises; uint storm_rises; uint falls; };
struct PassResources {
    StructuredBuffer<Seen> seen;
    RWStructuredBuffer<uint> result;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main() {
    uint wrong = 0, shown = 0, calm = 0, storm = 0, falls = 0;
    for (uint i = 0; i < 2048; ++i) {
        const Seen seen = pass.seen[i];
        wrong |= seen.wrong;
        shown += seen.size > 0.0 ? 1 : 0;
        calm += seen.calm_rises;
        storm += seen.storm_rises;
        falls += seen.falls;
    }
    pass.result[0] = wrong;
    pass.result[1] = shown > 500 ? 1 : 0;
    pass.result[2] = calm;
    pass.result[3] = storm > 200 ? 1 : 0;
    pass.result[4] = falls > 200 ? 1 : 0;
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
        const rhi::ImageHandle map = device.create_image(
            {.width = kMapSize,
             .height = kMapSize,
             .format = rhi::Format::D32_SFLOAT,
             .usage = rhi::ImageUsage::DepthStencilAttachment | rhi::ImageUsage::Sampled,
             .memory = rhi::MemoryUsage::GpuOnly});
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
        const rhi::PipelineHandle ground = device.create_graphics_pipeline(draw_ground);
        REQUIRE(bench.draw_into(
            {.color_image = color, .depth_image = map, .depth_ops = {.store = rhi::StoreOp::Store}},
            [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(ground);
                cmd.bind_group(ground, "pass", {{"cover", BufferRange{.buffer = cover_record}}});
                cmd.draw(3);
            }));
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.transition_image(map, ResourceState::DepthAttachmentWrite,
                                 ResourceState::ShaderReadOnly);
        }));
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
        for (std::size_t step = 0; step < kSteps; ++step) {
            const bool storm = step >= kCalmSteps;
            const LeafParams params =
                make_leaf_params({.leaves = 1.0F,
                                  .wind_velocity = {0.0F, 0.0F, storm ? 10.0F : 0.0F},
                                  .wind_gustiness = 0.8F},
                                 kSlots, crowns, core::Vec3{0.0F, 2.0F, 0.0F},
                                 static_cast<double>(step) / 60.0, 1.0 / 60.0, step == 0);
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
        const rhi::BufferHandle result = bench.buffer(5 * sizeof(std::uint32_t));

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
                        cmd.bind_pipeline(simulation);
                        cmd.bind_group(simulation, "pass",
                                       {{"params", record},
                                        {"crowns", BufferRange{.buffer = crown_records}},
                                        {"leaves", BufferRange{.buffer = leaves.at(run)}},
                                        {"cover", BufferRange{.buffer = cover_record}},
                                        {"ground_map", rhi::SampledTextureView{.image = map}}});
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
        // Nothing wrong, many shown, none that rises in calm air, many in the storm, many falls.
        CHECK(bench.difference(result, std::vector<std::uint32_t>{0, 1, 0, 1, 1}) == "none");
        CHECK(bench.difference(leaves[0], leaves[1], nothing.size()) == "none");

        device.destroy_image(map);
        device.destroy_image(color);
        for (const rhi::BufferHandle buffer : {params, crown_records, cover_record, leaves[0],
                                               leaves[1], seen[0], seen[1], result}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
