// The skinning pass on a real GPU against its C++ twin (0054:T002). Hidden (gpu_bench.hpp); run it
// with `aurore_gpu_tests "[gpu][skinning]"`.

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using rhi::BufferRange;

TEST_CASE("the GPU moves the vertices like the C++ twin", "[.][gpu][scene_renderer][skinning]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kCount = 1000; // not a multiple of the group: the rest is untouched
        constexpr std::uint32_t kSlots = 1024;
        constexpr std::uint32_t kJoints = 256;
        constexpr std::uint32_t kFirstJoint = 5; // another mesh's come before
        constexpr float kUntouched = 77.0F;

        std::mt19937 random(54);
        std::uniform_real_distribution<float> unit(-1.0F, 1.0F);
        const auto vector = [&] { return core::Vec3{unit(random), unit(random), unit(random)}; };
        const auto direction = [&] {
            return glm::normalize(vector() + core::Vec3{0.0F, 0.0F, 2.0F});
        };

        std::vector<SkinningJoint> joints(kFirstJoint);
        for (std::uint32_t i = 0; i < kJoints; ++i) {
            const core::Mat4 matrix =
                glm::scale(glm::rotate(glm::translate(core::Mat4{1.0F}, vector()),
                                       3.0F * unit(random), direction()),
                           core::Vec3{1.5F} + (0.5F * vector()));
            joints.push_back(make_skinning_joint(matrix));
        }
        std::vector<float> positions;
        std::vector<SkinningAttributes> attributes(kCount);
        std::vector<SkinningWeights> weights(kCount);
        std::vector<float> expected; // 12 for each vertex: position, normal, uv, tangent
        const std::span<const SkinningJoint> own = std::span(joints).subspan(kFirstJoint);
        for (std::uint32_t i = 0; i < kCount; ++i) {
            const core::Vec3 position = vector();
            const core::Vec3 normal = direction();
            const core::Vec3 tangent = direction();
            positions.insert(positions.end(), {position.x, position.y, position.z});
            attributes[i] = {
                .normal = {normal.x, normal.y, normal.z},
                .uv = {unit(random), unit(random)},
                .tangent = {tangent.x, tangent.y, tangent.z, i % 2 == 0 ? 1.0F : -1.0F}};
            weights[i].joints = static_cast<std::uint32_t>(random());
            weights[i].weights[0] = 0.4F;
            weights[i].weights[1] = 0.3F;
            weights[i].weights[2] = 0.2F;
            weights[i].weights[3] = 0.1F;
            const MovedVertex moved = move_vertex(own, weights[i], position, normal, tangent);
            expected.insert(expected.end(),
                            {moved.position.x, moved.position.y, moved.position.z, moved.normal.x,
                             moved.normal.y, moved.normal.z, attributes[i].uv[0],
                             attributes[i].uv[1], moved.tangent.x, moved.tangent.y, moved.tangent.z,
                             attributes[i].tangent[3]});
        }
        expected.resize(std::size_t{kSlots} * 12, kUntouched);

        rhi::ComputePipelineDesc desc{};
        const auto shader = bench.compile_file(rhi::ShaderStage::Compute, "skinning.comp.slang");
        desc.compute_shader = shader.module_desc();
        desc.push_constant_size = sizeof(gpu_layouts::SkinningPushConstants);
        const rhi::PipelineHandle skinning = device.create_compute_pipeline(desc);
        // How far each vertex is from the twin's, in 1/100 mm.
        const rhi::PipelineHandle compare = bench.compute_pipeline(R"(
struct PassResources {
    StructuredBuffer<float> positions;
    StructuredBuffer<float> attributes;
    StructuredBuffer<float> expected;
    RWStructuredBuffer<uint> far;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    float worst = 0.0;
    for (uint i = 0; i < 3; ++i) {
        worst = max(worst, abs(pass.positions[id.x * 3 + i] - pass.expected[id.x * 12 + i]));
    }
    for (uint i = 0; i < 9; ++i) {
        worst = max(worst, abs(pass.attributes[id.x * 9 + i] - pass.expected[id.x * 12 + 3 + i]));
    }
    pass.far[id.x] = worst < 1000.0 ? uint(worst * 100000.0) : 0xffffffffu;
}
)");
        const std::vector<float> untouched(std::size_t{kSlots} * 9, kUntouched);
        const rhi::BufferHandle joint_buffer = bench.buffer(std::as_bytes(std::span(joints)));
        const rhi::BufferHandle position_buffer = bench.buffer(std::as_bytes(std::span(positions)));
        const rhi::BufferHandle attribute_buffer =
            bench.buffer(std::as_bytes(std::span(attributes)));
        const rhi::BufferHandle weight_buffer = bench.buffer(std::as_bytes(std::span(weights)));
        const rhi::BufferHandle moved_positions =
            bench.buffer(std::as_bytes(std::span(untouched).first(std::size_t{kSlots} * 3)));
        const rhi::BufferHandle moved_attributes =
            bench.buffer(std::as_bytes(std::span(untouched)));
        const rhi::BufferHandle expected_buffer = bench.buffer(std::as_bytes(std::span(expected)));
        const rhi::BufferHandle far = bench.buffer(std::size_t{kSlots} * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(skinning);
            cmd.bind_group(skinning, "pass",
                           {{"positions", BufferRange{.buffer = position_buffer}},
                            {"attributes", BufferRange{.buffer = attribute_buffer}},
                            {"weights", BufferRange{.buffer = weight_buffer}},
                            {"joints", BufferRange{.buffer = joint_buffer}},
                            {"moved_positions", BufferRange{.buffer = moved_positions}},
                            {"moved_attributes", BufferRange{.buffer = moved_attributes}}});
            const gpu_layouts::SkinningPushConstants push{.vertex_count = kCount,
                                                          .first_joint = kFirstJoint};
            cmd.push_constants(skinning, &push, sizeof(push));
            cmd.dispatch(kSlots / 64, 1, 1);
        }));
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(compare);
            cmd.bind_group(compare, "pass",
                           {{"positions", BufferRange{.buffer = moved_positions}},
                            {"attributes", BufferRange{.buffer = moved_attributes}},
                            {"expected", BufferRange{.buffer = expected_buffer}},
                            {"far", BufferRange{.buffer = far}}});
            cmd.dispatch(kSlots / 64, 1, 1);
        }));
        CHECK(bench.difference(far, std::vector<std::uint32_t>(kSlots, 0U)) == "none");
        for (const rhi::BufferHandle buffer :
             {joint_buffer, position_buffer, attribute_buffer, weight_buffer, moved_positions,
              moved_attributes, expected_buffer, far}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_pipeline(skinning);
    }
    log.check_clean();
}
