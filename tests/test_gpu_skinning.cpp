// The skinning pass on a real GPU against its C++ twin (0054:T002), and where a frame puts what it
// moved (0054:T003). Hidden (gpu_bench.hpp); run it
// with `aurore_gpu_tests "[gpu][skinning]"`.

#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>

#include <array>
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

TEST_CASE("a click and the map from above find a mesh where its joints put it",
          "[.][gpu][scene_renderer][skinning][cover]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kSize = 128;
        constexpr std::array<std::uint32_t, 2> kEntity{7, 3};
        constexpr std::array<std::uint32_t, 2> kNothing{9, 9};
        // A level slab of two metres, stored at the origin and moved to the side and up.
        const std::array<float, 12> square{-1, 0, -1, 1, 0, -1, -1, 0, 1, 1, 0, 1};
        std::array<SkinningAttributes, 4> attributes{};
        std::array<SkinningWeights, 4> weights{};
        for (std::size_t i = 0; i < 4; ++i) {
            attributes.at(i).normal[1] = 1.0F;
            weights.at(i).weights[0] = 1.0F;
        }
        const core::Vec3 place{4.0F, 3.0F, 0.0F};
        const std::array joints{glm::translate(core::Mat4{1.0F}, place)};

        const auto stream = rhi::BufferUsage::VertexBuffer | rhi::BufferUsage::StorageBuffer;
        const rhi::BufferHandle positions = bench.buffer(std::as_bytes(std::span(square)), stream);
        const rhi::BufferHandle shading =
            bench.buffer(std::as_bytes(std::span(attributes)), stream);
        const rhi::BufferHandle weight_buffer = bench.buffer(std::as_bytes(std::span(weights)));
        const rhi::BufferHandle indices = bench.buffer(std::as_bytes(std::span(test::kQuadIndices)),
                                                       rhi::BufferUsage::IndexBuffer);
        const std::array<std::byte, 4> white{std::byte{255}, std::byte{255}, std::byte{255},
                                             std::byte{255}};
        const rhi::Texture texture = device.create_texture({.width = 1, .height = 1}, white);
        const rhi::ImageHandle color = bench.target(kSize);
        const rhi::ImageHandle ids = device.create_image(
            {.width = kSize,
             .height = kSize,
             .format = rhi::Format::R32G32_UINT,
             .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc,
             .memory = rhi::MemoryUsage::GpuOnly});

        Draw draw;
        draw.position_buffer = positions;
        draw.attribute_buffer = shading;
        draw.index_buffer = indices;
        draw.index_count = 6;
        draw.bindless_texture_index = texture.bindless_index;
        draw.double_sided = true;
        draw.entity_index = kEntity[0];
        draw.entity_generation = kEntity[1];
        draw.skinned = 0;
        draw.bounds = {.min = place - core::Vec3{1.0F, 0.0F, 1.0F},
                       .max = place + core::Vec3{1.0F, 0.0F, 1.0F},
                       .valid = true};
        const std::array draws{draw};
        const std::array skinned{SkinnedMesh{.key = 1,
                                             .position_buffer = positions,
                                             .attribute_buffer = shading,
                                             .weight_buffer = weight_buffer,
                                             .vertex_count = 4,
                                             .joints = joints}};
        const std::array<gpu_layouts::MaterialParams, 1> materials{};
        const ParticleInput rain{.rain = 1.0F};
        FrameInput input;
        input.camera.aspect = 1.0F;
        input.camera.position = {2.0F, 9.0F, 9.0F};
        input.camera.target = {2.0F, 1.5F, 0.0F};
        input.render_width = input.render_height = kSize;
        input.draws = draws;
        input.skinned = skinned;
        input.materials = materials;
        input.particles = &rain;

        SceneRendererDesc desc;
        desc.color_format = rhi::Format::R8G8B8A8_SRGB;
        desc.entity_id_output = true;
        {
            SceneRenderer renderer(device, desc);
            render_graph::TransientPool pool(device);
            renderer.begin_frame(input);
            REQUIRE(renderer.frame_stats().cover_drawn);
            REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                pool.begin_frame();
                render_graph::RenderGraph graph(pool);
                const auto import = [&](rhi::ImageHandle image, rhi::ResourceState rest) {
                    return graph.import_image("output",
                                              {.image = image,
                                               .initial_state = rhi::ResourceState::Undefined,
                                               .final_state = rest});
                };
                renderer.add_passes(
                    graph, {.color = import(color, rhi::ResourceState::ShaderReadOnly),
                            .entity_id = import(ids, rhi::ResourceState::ColorAttachmentWrite),
                            .entity_id_clear = {kNothing[0], kNothing[1], 0, 0}});
                graph.compile();
                graph.execute(cmd);
            }));

            const auto id_at = [&](const core::Vec3& world) {
                const glm::vec4 clip = input.camera.view_projection() * glm::vec4(world, 1.0F);
                const auto pixel = [&](float ndc) {
                    return static_cast<std::uint32_t>((ndc * 0.5F + 0.5F) * float{kSize});
                };
                return device.read_image_pixel_uint2_sync(ids, pixel(clip.x / clip.w),
                                                          pixel(clip.y / clip.w));
            };
            for (const float side : {-0.8F, 0.0F, 0.8F}) {
                CAPTURE(side);
                CHECK(id_at(place + core::Vec3{side, 0.0F, -side}) == kEntity);
                CHECK(id_at({side, 0.0F, -side}) == kNothing); // where it is stored
            }

            // The height in 1/1000 m over the middle of the slab, near its edge and beside it, and
            // over the place where it is stored.
            const CoverMap map = renderer.cover_map();
            REQUIRE(map.image.valid());
            const rhi::BufferHandle params = bench.buffer(std::as_bytes(std::span(&map.params, 1)));
            const rhi::BufferHandle heights = bench.buffer(std::size_t{4 * 4});
            const rhi::PipelineHandle read =
                bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/cover.slang\"\n"
                                       R"(
struct PassResources {
    StructuredBuffer<CoverParams> params;
    Texture2D<float> cover_map;
    RWStructuredBuffer<uint> heights;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const float2 places[4] = {float2(4.0, 0.0), float2(4.9, 0.9), float2(5.2, 0.0), float2(0.0, 0.0)};
    const float height = cover_height(pass.params[0], pass.cover_map, places[id.x]);
    pass.heights[id.x] = height > 0.0 ? uint(height * 1000.0 + 0.5) : 0u;
}
)");
            REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(read);
                cmd.bind_group(read, "pass",
                               {{"params", BufferRange{.buffer = params}},
                                {"cover_map", rhi::SampledTextureView{.image = map.image}},
                                {"heights", BufferRange{.buffer = heights}}});
                cmd.dispatch(4, 1, 1);
            }));
            CHECK(bench.difference(heights, std::vector<std::uint32_t>{3000, 3000, 0, 0}) ==
                  "none");
            device.destroy_buffer(params);
            device.destroy_buffer(heights);
        }
        for (const rhi::BufferHandle buffer : {positions, shading, weight_buffer, indices}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_image(color);
        device.destroy_image(ids);
        device.destroy_texture(texture);
    }
    log.check_clean();
}
