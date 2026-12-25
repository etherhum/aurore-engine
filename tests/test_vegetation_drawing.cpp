// 0038:T003 (ADR-0037 sections 3 and 8): the GPU vegetation's CPU side - the culling, fade and
// transform maths the culling shader mirrors, the vegetation buffer's layout and arguments, the
// VegetationParams record, and the scene renderer's culling pass and indirect draws on the fakes;
// 0038:T003a (ADR-0037 section 5): the wind's clock, record, foliage word and bending maths that
// shaders/wind.slang mirrors, and the FOLIAGE pipelines the plants draw with; 0038:T004a: a tree's
// trunk body agrees with the drawn plant.

#include <aurore/core/camera.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "counting_device.hpp"
#include "fake_rhi.hpp"
#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

core::Camera looking_down_minus_z() {
    core::Camera camera;
    camera.position = {0.0F, 0.0F, 0.0F};
    camera.target = {0.0F, 0.0F, -1.0F};
    camera.aspect = 1.0F;
    camera.near_plane = 0.1F;
    camera.far_plane = 500.0F;
    return camera;
}

VegetationDrawInput part(std::uint32_t first_index, std::uint32_t index_count,
                         bool alpha_masked = true) {
    VegetationDrawInput draw;
    draw.position_buffer = {.id = 101};
    draw.attribute_buffer = {.id = 102};
    draw.index_buffer = {.id = 103};
    draw.first_index = first_index;
    draw.index_count = index_count;
    draw.alpha_masked = alpha_masked;
    draw.double_sided = alpha_masked;
    return draw;
}

VegetationInstance plant(std::uint32_t type, float x, float z, float scale = 1.0F) {
    return {.plant_type = type, .position = {x, 0.0F, z}, .yaw = 0.0F, .scale = scale};
}

template <class T> T read(const std::vector<std::byte>& bytes, std::uint64_t offset) {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    return value;
}

} // namespace

TEST_CASE("the vegetation fade is 1 inside the band, linear over the last tenth and 0 past it",
          "[scene_renderer][vegetation]") {
    CHECK(vegetation_fade(0.0F, 100.0F) == 1.0F);
    CHECK(vegetation_fade(90.0F, 100.0F) == Approx(1.0F));
    CHECK(vegetation_fade(95.0F, 100.0F) == Approx(0.5F));
    CHECK(vegetation_fade(100.0F, 100.0F) == 0.0F);
    CHECK(vegetation_fade(150.0F, 100.0F) == 0.0F);
    CHECK(vegetation_fade(1.0F, 0.0F) == 0.0F);
    CHECK(vegetation_fade(1.0F, -5.0F) == 0.0F);
}

TEST_CASE("a plant's model is translate * rotate_y(yaw) * scale * part",
          "[scene_renderer][vegetation]") {
    const VegetationInstance instance{
        .plant_type = 0, .position = {3.0F, 1.0F, -2.0F}, .yaw = 0.7F, .scale = 1.5F};
    const core::Mat4 part_transform = glm::translate(core::Mat4{1.0F}, {0.0F, 0.5F, 0.25F});
    const core::Mat4 expected = glm::translate(core::Mat4{1.0F}, {3.0F, 1.0F, -2.0F}) *
                                glm::rotate(core::Mat4{1.0F}, 0.7F, {0.0F, 1.0F, 0.0F}) *
                                glm::scale(core::Mat4{1.0F}, {1.5F, 1.5F, 1.5F}) * part_transform;
    const core::Mat4 model = vegetation_instance_model(instance, part_transform);
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            CAPTURE(column, row);
            CHECK(model[column][row] == Approx(expected[column][row]).margin(1e-5));
        }
    }
}

TEST_CASE("sphere_outside_view rejects spheres beside, behind and past the view",
          "[scene_renderer][vegetation]") {
    const core::Camera camera = looking_down_minus_z();
    const core::Mat4 vp = camera.view_projection();
    CHECK_FALSE(sphere_outside_view(vp, {0.0F, 0.0F, -10.0F}, 1.0F, true));
    CHECK(sphere_outside_view(vp, {0.0F, 0.0F, 10.0F}, 1.0F, true));    // behind
    CHECK(sphere_outside_view(vp, {100.0F, 0.0F, -10.0F}, 1.0F, true)); // far to the side
    CHECK(sphere_outside_view(vp, {0.0F, 0.0F, -900.0F}, 1.0F, true));  // past the far plane
    // Without the depth planes (a cascade's casters) only the x/y planes cull.
    CHECK_FALSE(sphere_outside_view(vp, {0.0F, 0.0F, -900.0F}, 1.0F, false));
    // A sphere that straddles a side plane is kept.
    const float half = std::tan(camera.fov_radians * 0.5F) * 10.0F;
    CHECK_FALSE(sphere_outside_view(vp, {half + 0.5F, 0.0F, -10.0F}, 1.0F, true));
    CHECK(sphere_outside_view(vp, {half + 5.0F, 0.0F, -10.0F}, 1.0F, true));
}

TEST_CASE("vegetation_visible applies the draw distance, the caster flag and the view's planes",
          "[scene_renderer][vegetation]") {
    const core::Camera camera = looking_down_minus_z();
    const std::vector<VegetationTypeInput> types = {
        {.draw_distance = 50.0F, .radius = 1.0F},
        {.draw_distance = 50.0F, .cast_shadows = false, .radius = 1.0F}};
    const std::vector<VegetationDrawInput> draws = {part(0, 3)};
    VegetationInput input{.types = types, .draws = draws, .instances = {}};
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(input, bases);
    // One cascade whose view is the camera's own, so its x/y planes match.
    shadows::ShadowCascadeData cascade{};
    const core::Mat4 vp = camera.view_projection();
    std::memcpy(cascade.view_projection, glm::value_ptr(vp), sizeof(cascade.view_projection));
    const VegetationParams params =
        make_vegetation_params(input, layout, vp, {&cascade, 1}, camera.position);
    REQUIRE(params.view_count == 2);
    const VegetationTypeRecord caster{.draw_distance = 50.0F,
                                      .cast_shadows = 1,
                                      .radius = 1.0F,
                                      .first_draw = 0,
                                      .draw_count = 1,
                                      .first_instance = 0,
                                      .instance_count = 0,
                                      .flexibility = 0.0F};
    VegetationTypeRecord non_caster = caster;
    non_caster.cast_shadows = 0;

    CHECK(vegetation_visible(params, caster, plant(0, 0.0F, -10.0F), 0));
    CHECK(vegetation_visible(params, caster, plant(0, 0.0F, -10.0F), 1));
    CHECK(vegetation_visible(params, non_caster, plant(1, 0.0F, -10.0F), 0));
    CHECK_FALSE(vegetation_visible(params, non_caster, plant(1, 0.0F, -10.0F), 1));
    // Past the draw distance in every view.
    CHECK_FALSE(vegetation_visible(params, caster, plant(0, 0.0F, -60.0F), 0));
    CHECK_FALSE(vegetation_visible(params, caster, plant(0, 0.0F, -60.0F), 1));
    // Behind the camera: culled by the main view; a cascade has no depth planes but the same x/y
    // planes still reject what they exclude.
    CHECK_FALSE(vegetation_visible(params, caster, plant(0, 0.0F, 10.0F), 0));
    // The scale grows the sphere: a plant just outside a side plane at scale 1 is kept at scale 4.
    const float half = std::tan(camera.fov_radians * 0.5F) * 10.0F;
    CHECK_FALSE(vegetation_visible(params, caster, plant(0, half + 2.0F, -10.0F, 1.0F), 0));
    CHECK(vegetation_visible(params, caster, plant(0, half + 2.0F, -10.0F, 4.0F), 0));
    // A view past the record's count is never visible.
    CHECK_FALSE(vegetation_visible(params, caster, plant(0, 0.0F, -10.0F), 2));
}

TEST_CASE("the vegetation buffer sorts plants by type and gives each draw a slot range",
          "[scene_renderer][vegetation]") {
    const std::vector<VegetationTypeInput> types = {{.draw_distance = 40.0F,
                                                     .cast_shadows = true,
                                                     .radius = 2.0F,
                                                     .first_draw = 0,
                                                     .draw_count = 2},
                                                    {.draw_distance = 90.0F,
                                                     .cast_shadows = false,
                                                     .radius = 5.0F,
                                                     .first_draw = 2,
                                                     .draw_count = 1}};
    const std::vector<VegetationDrawInput> draws = {part(0, 6), part(6, 12, false), part(18, 3)};
    const std::vector<VegetationInstance> instances = {plant(1, 1.0F, 1.0F), plant(0, 2.0F, 2.0F),
                                                       plant(1, 3.0F, 3.0F), plant(0, 4.0F, 4.0F),
                                                       plant(0, 5.0F, 5.0F)};
    const VegetationInput input{.types = types, .draws = draws, .instances = instances};
    REQUIRE(vegetation_input_error(input).empty());
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(input, bases);

    // Type 0 has 3 plants and 2 draws, type 1 has 2 plants and 1 draw: 3 + 3 + 2 slots.
    CHECK(bases == std::vector<std::uint32_t>{0, 3, 6});
    CHECK(layout.slots_per_view == 8);
    CHECK(layout.args_offset == 0);
    CHECK(layout.types_offset % 256 == 0);
    CHECK(layout.types_offset >= kVegetationViewCount * 3 * kVegetationVersionCount *
                                     rhi::kDrawIndexedIndirectCommandSize);
    CHECK(layout.draws_offset % 256 == 0);
    CHECK(layout.instances_offset % 256 == 0);
    CHECK(layout.output_offset % 256 == 0);
    CHECK(layout.output_offset >= layout.instances_offset + 5 * sizeof(VegetationInstance));
    CHECK(layout.total_size ==
          layout.output_offset + std::uint64_t{kVegetationOutputSlots} * 8 * sizeof(InstanceData));
    REQUIRE(layout.initial_bytes.size() == layout.output_offset);

    // The arguments start zeroed (the culling pass resets them every frame).
    for (std::uint32_t i = 0; i < layout.types_offset; ++i) {
        REQUIRE(layout.initial_bytes[i] == std::byte{0});
    }
    const auto type1 = read<VegetationTypeRecord>(
        layout.initial_bytes, layout.types_offset + sizeof(VegetationTypeRecord));
    CHECK(type1.draw_distance == 90.0F);
    CHECK(type1.cast_shadows == 0);
    CHECK(type1.radius == 5.0F);
    CHECK(type1.first_draw == 2);
    CHECK(type1.draw_count == 1);
    CHECK(type1.first_instance == 3);
    CHECK(type1.instance_count == 2);

    const auto draw1 = read<VegetationDrawRecord>(
        layout.initial_bytes, layout.draws_offset + sizeof(VegetationDrawRecord));
    CHECK(draw1.plant_type == 0);
    CHECK(draw1.version_count == 1);
    CHECK(draw1.versions[0].index_count == 12);
    CHECK(draw1.versions[0].first_index == 6);
    CHECK(draw1.versions[1].index_count == 0);
    CHECK(draw1.slot_base == 3);
    CHECK(draw1.part_transform[0] == 1.0F);
    CHECK(draw1.part_transform[15] == 1.0F);

    // Stable sort: type 0's plants in input order, then type 1's.
    const float expected_x[] = {2.0F, 4.0F, 5.0F, 1.0F, 3.0F};
    for (std::size_t i = 0; i < 5; ++i) {
        CAPTURE(i);
        const auto stored = read<VegetationInstance>(
            layout.initial_bytes, layout.instances_offset + (i * sizeof(VegetationInstance)));
        CHECK(stored.position[0] == expected_x[i]);
        CHECK(stored.plant_type == (i < 3 ? 0U : 1U));
    }

    // The arguments and output of view 2, draw 1. The main view, 0, has two slots per plant.
    CHECK(vegetation_args_offset(layout, 3, 2, 1) ==
          layout.args_offset +
              (2 * 3 + 1) * kVegetationVersionCount * rhi::kDrawIndexedIndirectCommandSize);
    CHECK(vegetation_output_offset(layout, 0, 3) ==
          layout.output_offset + 2 * 3 * sizeof(InstanceData));
    CHECK(vegetation_output_offset(layout, 1, 0) ==
          layout.output_offset + 2 * 8 * sizeof(InstanceData));
    CHECK(vegetation_output_offset(layout, 2, 3) ==
          layout.output_offset + (3 * 8 + 3) * sizeof(InstanceData));
}

TEST_CASE("a vegetation input that cannot be drawn names why", "[scene_renderer][vegetation]") {
    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 1}};
    std::vector<VegetationDrawInput> draws = {part(0, 3)};
    std::vector<VegetationInstance> instances = {plant(0, 0.0F, 0.0F)};
    const auto error_of = [&]() {
        return vegetation_input_error(
            VegetationInput{.types = types, .draws = draws, .instances = instances});
    };
    CHECK(error_of().empty());

    instances[0].plant_type = 1;
    CHECK(error_of().find("out of range") != std::string::npos);
    instances[0].plant_type = 0;
    instances[0].yaw = std::numeric_limits<float>::quiet_NaN();
    CHECK(error_of().find("non-finite") != std::string::npos);
    instances[0].yaw = 0.0F;

    draws[0].index_count = 0;
    CHECK(error_of().find("no indices") != std::string::npos);
    draws[0].index_count = 3;
    draws[0].attribute_buffer = {};
    CHECK(error_of().find("invalid buffer") != std::string::npos);
    draws[0].attribute_buffer = {.id = 102};
    draws[0].version_count = 1;
    CHECK(error_of().find("version without indices") != std::string::npos);
    draws[0].versions[0] = {.first_index = 3, .index_count = 3, .error = 0.01F};
    CHECK(error_of().empty());
    draws[0].versions[0].error = std::numeric_limits<float>::infinity();
    CHECK(error_of().find("non-finite error") != std::string::npos);
    draws[0].version_count = kVegetationVersionCount;
    CHECK(error_of().find("too many versions") != std::string::npos);
    draws[0].version_count = 0;
    draws[0].radius = std::numeric_limits<float>::quiet_NaN();
    CHECK(error_of().find("non-finite sphere") != std::string::npos);
    draws[0].radius = 0.0F;

    const std::vector<VegetationTypeInput> past = {{.first_draw = 1, .draw_count = 1}};
    CHECK(vegetation_input_error(VegetationInput{.types = past, .draws = draws, .instances = {}})
              .find("past the draw list") != std::string::npos);
    // No plants and no draws are drawable (nothing is drawn).
    CHECK(vegetation_input_error(VegetationInput{}).empty());
}

TEST_CASE("the vegetation record carries the views, the counts and the buffer layout",
          "[scene_renderer][vegetation]") {
    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 1}};
    const std::vector<VegetationDrawInput> draws = {part(0, 3)};
    const std::vector<VegetationInstance> instances = {plant(0, 0.0F, 0.0F), plant(0, 1.0F, 0.0F)};
    const VegetationInput input{.types = types,
                                .draws = draws,
                                .instances = instances,
                                .entity_index = 7,
                                .entity_generation = 3,
                                .instance_flags = kInstanceFlagUnlit};
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(input, bases);
    std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades{};
    for (std::size_t c = 0; c < cascades.size(); ++c) {
        cascades[c].view_projection[0] = static_cast<float>(c + 2);
    }
    const core::Mat4 vp{1.0F};
    const VegetationParams params =
        make_vegetation_params(input, layout, vp, cascades, {1.0F, 2.0F, 3.0F});
    CHECK(params.view_count == kVegetationViewCount);
    CHECK(params.view_projection[0].columns[0][0] == 1.0F);
    CHECK(params.view_projection[1].columns[0][0] == 2.0F);
    CHECK(params.view_projection[4].columns[0][0] == 5.0F);
    CHECK(params.camera_position[2] == 3.0F);
    CHECK(params.camera_position[3] == kVegetationFadeFraction);
    CHECK(params.instance_count == 2);
    CHECK(params.draw_count == 1);
    CHECK(params.type_count == 1);
    CHECK(params.entity_index == 7);
    CHECK(params.entity_generation == 3);
    CHECK(params.slots_per_view == 2);
    CHECK(params.flags == kVegetationFlagActive);
    CHECK(params.instances_offset == layout.instances_offset);
    CHECK(params.output_offset == layout.output_offset);
    CHECK(params.instance_flags == kInstanceFlagUnlit);
    // Without cascades only the main view is culled.
    CHECK(make_vegetation_params(input, layout, vp, {}, {}).view_count == 1);
    // Nothing to cull leaves the record inactive.
    CHECK(make_vegetation_params(VegetationInput{}, layout, vp, {}, {}).flags == 0);
}

namespace {

class VegetationRecorder final : public aurore::test::FakeCommandListBase {
public:
    std::vector<std::string> labels;
    void begin_label(std::string_view name) override {
        labels.emplace_back(name);
    }

    struct Indirect {
        rhi::BufferHandle buffer;
        std::uint64_t offset;
        std::uint32_t draw_count;
    };
    std::uint32_t dispatches = 0;
    std::vector<test::GroupBind> group_binds;
    std::vector<Indirect> indirect;
    std::vector<std::uint64_t> instance_offsets; // binding 2's offset at each indirect draw
    std::vector<rhi::BufferBarrier> buffer_barriers;
    std::uint64_t bound_instance_offset = 0;
    rhi::PipelineHandle bound_pipeline{};
    std::vector<rhi::PipelineHandle> indirect_pipelines; // the pipeline of each indirect draw

    void bind_pipeline(rhi::PipelineHandle pipeline) override {
        bound_pipeline = pipeline;
    }
    void bind_vertex_buffers(std::uint32_t first, std::span<const rhi::BufferHandle> buffers,
                             std::span<const std::uint64_t> offsets) override {
        if (first <= 2 && first + buffers.size() > 2) {
            bound_instance_offset = offsets[2 - first];
        }
    }
    void draw_indexed_indirect(rhi::BufferHandle buffer, std::uint64_t offset,
                               std::uint32_t draw_count, std::uint32_t stride) override {
        CHECK(stride == rhi::kDrawIndexedIndirectCommandSize);
        indirect.push_back({buffer, offset, draw_count});
        instance_offsets.push_back(bound_instance_offset);
        indirect_pipelines.push_back(bound_pipeline);
    }
    void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
        ++dispatches;
    }
    void bind_group(rhi::PipelineHandle pipeline, std::string_view group,
                    std::span<const rhi::BindGroupResource> resources) override {
        group_binds.emplace_back(pipeline, group, resources);
    }
    void barriers(std::span<const rhi::ImageBarrier>, std::span<const rhi::BufferBarrier> buffers,
                  std::span<const rhi::AliasingBarrier>) override {
        buffer_barriers.insert(buffer_barriers.end(), buffers.begin(), buffers.end());
    }
    // The states the graph took `buffer` through, in order.
    [[nodiscard]] std::vector<std::pair<rhi::ResourceState, rhi::ResourceState>>
    state_changes(rhi::BufferHandle buffer) const {
        std::vector<std::pair<rhi::ResourceState, rhi::ResourceState>> changes;
        for (const rhi::BufferBarrier& barrier : buffer_barriers) {
            if (barrier.buffer == buffer) {
                changes.emplace_back(barrier.before, barrier.after);
            }
        }
        return changes;
    }
};

lighting::LightData sun() {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    light.position_or_direction[1] = -1.0F;
    light.intensity = 3.0F;
    return light;
}

FrameInput frame(std::span<const lighting::LightData> lights, const VegetationInput* vegetation) {
    FrameInput input;
    input.render_width = 128;
    input.render_height = 128;
    input.camera = looking_down_minus_z();
    input.lights = lights;
    input.vegetation = vegetation;
    return input;
}

SceneRendererDesc scene_desc() {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = true;
    return desc;
}

} // namespace

// KI-0024: such a draw has an empty slot range, which for the last type ends the buffer.
TEST_CASE("plant types without plants are neither bound nor drawn",
          "[scene_renderer][vegetation]") {
    test::CountingDevice device;
    SceneRenderer renderer(device, scene_desc());
    test::ViewGraph view(device);
    std::vector<VegetationTypeInput> types(3, {.draw_distance = 60.0F,
                                               .cast_shadows = true,
                                               .radius = 1.0F,
                                               .first_draw = 0,
                                               .draw_count = 1});
    types[1].first_draw = 1;
    types[2].first_draw = 2;
    const std::vector<VegetationDrawInput> draws = {part(0, 6), part(6, 6), part(12, 6, false)};
    const std::vector<VegetationInstance> instances = {plant(1, 0.0F, -5.0F)};
    const VegetationInput vegetation{
        .types = types, .draws = draws, .instances = instances, .revision = 1};
    const lighting::LightData lights[] = {sun()};

    renderer.begin_frame(frame(lights, &vegetation));
    REQUIRE(renderer.frame_stats().shadows_active);
    VegetationRecorder cmd;
    view.record(renderer, cmd);

    // Only the middle type: once per cascade, then the main view.
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(vegetation, bases);
    REQUIRE(cmd.indirect.size() == shadows::kCascadeCount + 1);
    REQUIRE(cmd.instance_offsets.size() == cmd.indirect.size());
    for (std::uint32_t i = 0; i <= shadows::kCascadeCount; ++i) {
        CAPTURE(i);
        const std::uint32_t drawn_view = i < shadows::kCascadeCount ? i + 1 : 0;
        CHECK(cmd.indirect[i].offset == vegetation_args_offset(layout, 3, drawn_view, 1));
        CHECK(cmd.instance_offsets[i] < layout.total_size);
    }
}

TEST_CASE("the scene renderer culls the plants per view and cascade and draws them indirectly",
          "[scene_renderer][vegetation]") {
    test::CountingDevice device;
    SceneRenderer renderer(device, scene_desc());
    test::ViewGraph view(device);
    const std::vector<VegetationTypeInput> types = {{.draw_distance = 60.0F,
                                                     .cast_shadows = true,
                                                     .radius = 1.0F,
                                                     .first_draw = 0,
                                                     .draw_count = 2}};
    std::vector<VegetationDrawInput> draws = {part(0, 6), part(6, 6, false)};
    draws[1].version_count = 1;
    draws[1].versions[0] = {.first_index = 12, .index_count = 3, .error = 0.01F};
    const std::vector<VegetationInstance> instances = {plant(0, 0.0F, -5.0F),
                                                       plant(0, 1.0F, -8.0F)};
    VegetationInput vegetation{
        .types = types, .draws = draws, .instances = instances, .revision = 1};
    const lighting::LightData lights[] = {sun()};

    renderer.begin_frame(frame(lights, &vegetation));
    REQUIRE(renderer.frame_stats().shadows_active);
    CHECK(renderer.frame_stats().vegetation_instances == 2);
    CHECK(renderer.frame_stats().vegetation_uploaded);
    const VegetationParams params = test::SceneBlock(device, renderer).vegetation();
    CHECK(params.view_count == kVegetationViewCount);
    CHECK(params.instance_count == 2);
    CHECK(params.draw_count == 2);
    CHECK(params.flags == kVegetationFlagActive);

    VegetationRecorder cmd;
    view.record(renderer, cmd);
    REQUIRE_FALSE(cmd.labels.empty());
    // The culling, for every view, before the cascades.
    REQUIRE(cmd.labels.size() > 4);
    CHECK(std::vector(cmd.labels.begin(), cmd.labels.begin() + 5) ==
          std::vector<std::string>{"Vegetation arguments", "Vegetation counting",
                                   "Vegetation ranges", "Vegetation culling", "Shadow cascade 0"});

    // Each binds the whole vegetation buffer.
    const auto vegetation_bind =
        std::ranges::find_if(cmd.group_binds, [](const test::GroupBind& bind) {
            return bind.buffer("vegetation").valid();
        });
    REQUIRE(vegetation_bind != cmd.group_binds.end());
    const rhi::BufferHandle buffer = vegetation_bind->buffer("vegetation");
    CHECK(vegetation_bind->value<rhi::BufferRange>("vegetation").offset == 0);
    CHECK(vegetation_bind->value<rhi::BufferRange>("vegetation").size == 0);
    // Shadow casters: 2 draws x 4 cascades, then the main view's 2 draws.
    REQUIRE(cmd.indirect.size() == 10);
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(vegetation, bases);
    for (std::uint32_t cascade = 0; cascade < shadows::kCascadeCount; ++cascade) {
        for (std::uint32_t d = 0; d < 2; ++d) {
            const std::size_t i = (cascade * 2) + d;
            CAPTURE(cascade, d);
            CHECK(cmd.indirect[i].buffer == buffer);
            CHECK(cmd.indirect[i].draw_count == d + 1); // one per version
            CHECK(cmd.indirect[i].offset == vegetation_args_offset(layout, 2, cascade + 1, d));
            CHECK(cmd.instance_offsets[i] ==
                  vegetation_output_offset(layout, cascade + 1, bases[d]));
        }
    }
    CHECK(cmd.indirect[8].offset == vegetation_args_offset(layout, 2, 0, 0));
    CHECK(cmd.indirect[9].offset == vegetation_args_offset(layout, 2, 0, 1));
    CHECK(cmd.instance_offsets[9] == vegetation_output_offset(layout, 0, bases[1]));

    // The first write waits for the previous frame's draws, each dispatch for the one before it,
    // and both reads of this frame's draws for the last one. The indirect reads then join the
    // state the next frame waits for.
    using State = rhi::ResourceState;
    const std::pair rewrite{State::ComputeReadWrite, State::ComputeReadWrite};
    CHECK(cmd.state_changes(buffer) == std::vector<std::pair<State, State>>{
                                           {State::VertexBufferRead, State::ComputeReadWrite},
                                           rewrite,
                                           rewrite,
                                           rewrite,
                                           {State::ComputeReadWrite, State::IndirectArgumentRead},
                                           {State::ComputeReadWrite, State::VertexBufferRead},
                                           {State::IndirectArgumentRead, State::VertexBufferRead}});

    // The initial bytes: the stored plants at their offset.
    const std::vector<std::uint8_t>& stored = device.bytes(buffer);
    REQUIRE(stored.size() == layout.total_size);
    VegetationInstance first{};
    std::memcpy(&first, stored.data() + layout.instances_offset, sizeof(first));
    CHECK(first.position[2] == -5.0F);

    // The same revision keeps the buffer; a new one rebuilds it.
    renderer.begin_frame(frame(lights, &vegetation));
    CHECK_FALSE(renderer.frame_stats().vegetation_uploaded);
    CHECK(test::SceneBlock(device, renderer).vegetation().flags == kVegetationFlagActive);
    vegetation.revision = 2;
    renderer.begin_frame(frame(lights, &vegetation));
    CHECK(renderer.frame_stats().vegetation_uploaded);

    // Without shadows only the main view is culled and drawn.
    renderer.begin_frame(frame({}, &vegetation));
    VegetationRecorder unshadowed;
    view.record(renderer, unshadowed);
    CHECK(unshadowed.indirect.size() == 2);
}

TEST_CASE("no vegetation, or one that cannot be drawn, records no culling and no indirect draw",
          "[scene_renderer][vegetation]") {
    test::CountingDevice device;
    SceneRenderer renderer(device, scene_desc());
    test::ViewGraph view(device);
    const lighting::LightData lights[] = {sun()};
    renderer.begin_frame(frame(lights, nullptr));
    VegetationRecorder none;
    view.record(renderer, none);
    CHECK(none.indirect.empty());
    CHECK(renderer.frame_stats().vegetation_instances == 0);
    CHECK(test::SceneBlock(device, renderer).vegetation().flags == 0);

    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 1}};
    const std::vector<VegetationDrawInput> draws = {part(0, 3)};
    const std::vector<VegetationInstance> instances = {plant(5, 0.0F, -5.0F)}; // no type 5
    const VegetationInput broken{
        .types = types, .draws = draws, .instances = instances, .revision = 1};
    const std::size_t buffers_before = device.buffers_created();
    renderer.begin_frame(frame(lights, &broken));
    VegetationRecorder refused;
    view.record(renderer, refused);
    CHECK(refused.indirect.empty());
    CHECK(device.buffers_created() == buffers_before);
    CHECK(test::SceneBlock(device, renderer).vegetation().flags == 0);
}

TEST_CASE("the wind clock wraps seamlessly and a non-finite time is 0", "[scene_renderer][wind]") {
    CHECK(wind_time_seconds(0.0) == 0.0F);
    CHECK(wind_time_seconds(12.5) == 12.5F);
    CHECK(wind_time_seconds(kWindPeriodSeconds + 3.0) == Approx(3.0F));
    CHECK(wind_time_seconds(-1.0) == Approx(static_cast<float>(kWindPeriodSeconds - 1.0)));
    CHECK(wind_time_seconds(std::numeric_limits<double>::quiet_NaN()) == 0.0F);
    CHECK(wind_time_seconds(std::numeric_limits<double>::infinity()) == 0.0F);
    const float wrapped = wind_time_seconds(1.0e9);
    CHECK(wrapped >= 0.0F);
    CHECK(wrapped < static_cast<float>(kWindPeriodSeconds));
}

TEST_CASE("the foliage word packs the fade, the cross-fade and the flexibility",
          "[scene_renderer][wind]") {
    const std::uint32_t word = pack_foliage_word(0.25F, 0.75F);
    CHECK(foliage_fade(word) == Approx(0.25F).margin(1.0F / 255.0F));
    CHECK(foliage_flexibility(word) == Approx(0.75F).margin(1.0F / 65535.0F));
    CHECK(foliage_weight(word) == 1.0F);
    CHECK_FALSE(foliage_outgoing(word));
    const std::uint32_t outgoing = pack_foliage_word(1.0F, 0.5F, 0.4F, true);
    CHECK(foliage_fade(outgoing) == 1.0F);
    CHECK(foliage_weight(outgoing) == Approx(0.4F).margin(1.0F / 127.0F));
    CHECK(foliage_outgoing(outgoing));
    CHECK(foliage_flexibility(outgoing) == Approx(0.5F).margin(1.0F / 65535.0F));
    CHECK(pack_foliage_word(1.0F, 0.0F) == 0x00007FFFU);
    CHECK(pack_foliage_word(0.0F, 1.0F) == 0xFFFF7F00U);
    // Out-of-range and non-finite values are clamped (NaN counts as 0).
    CHECK(pack_foliage_word(2.0F, -1.0F) == 0x00007FFFU);
    CHECK(pack_foliage_word(std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F) == 0U);
}

namespace {

// A part with a sphere of 1 m around (0, 2, 0) and versions 1 cm, 4 cm and 16 cm off.
VegetationDrawInput versioned_part() {
    VegetationDrawInput draw = part(0, 192);
    draw.center = {0.0F, 2.0F, 0.0F};
    draw.radius = 1.0F;
    draw.versions = {{{.first_index = 192, .index_count = 48, .error = 0.01F},
                      {.first_index = 240, .index_count = 12, .error = 0.04F},
                      {.first_index = 252, .index_count = 3, .error = 0.16F}}};
    draw.version_count = 3;
    return draw;
}

VegetationDrawRecord record_of(const VegetationDrawInput& draw) {
    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 1}};
    const VegetationInput input{.types = types, .draws = {&draw, 1}, .instances = {}};
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(input, bases);
    return read<VegetationDrawRecord>(layout.initial_bytes, layout.draws_offset);
}

} // namespace

TEST_CASE("the draw table holds each version's range and its error in the plant's space",
          "[scene_renderer][vegetation][versions]") {
    VegetationDrawInput draw = versioned_part();
    draw.part_transform = glm::scale(core::Mat4{1.0F}, {1.0F, 2.0F, 0.5F});
    draw.versions[2].error = 0.041F;
    const VegetationDrawRecord record = record_of(draw);
    CHECK(record.version_count == 4);
    CHECK(record.sphere[1] == 2.0F);
    CHECK(record.sphere[3] == 1.0F);
    CHECK(record.versions[0].index_count == 192);
    CHECK(record.versions[0].error == 0.0F);
    CHECK(record.versions[1].first_index == 192);
    CHECK(record.versions[1].error == Approx(0.02F)); // the largest axis
    CHECK(record.versions[2].error == Approx(0.08F));
    // Too close to the version before: its cross-fade starts where the other's ends.
    CHECK(record.versions[3].error == Approx(0.08F * (1.0F + kVersionFadeFraction)));
}

TEST_CASE("a part takes the coarsest version under the limit and fades into it",
          "[scene_renderer][vegetation][versions]") {
    const VegetationDrawRecord record = record_of(versioned_part());
    const auto choice = [&](float limit, float fade = kVersionFadeFraction) {
        return choose_plant_version(record, limit, fade);
    };
    CHECK(choice(0.0F).version == 0);
    CHECK(choice(0.0F).outgoing == 0);
    CHECK(choice(0.0F).weight == 1.0F);
    CHECK(choice(0.0099F).version == 0);
    CHECK(choice(std::numeric_limits<float>::quiet_NaN()).version == 0);
    // At its limit a version is invisible, then it takes over the finer one.
    CHECK(choice(0.01F).version == 1);
    CHECK(choice(0.01F).outgoing == 0);
    CHECK(choice(0.01F).weight == Approx(0.0F).margin(1e-5));
    CHECK(choice(0.011F).weight == Approx(0.5F).margin(1e-3));
    CHECK(choice(0.0121F).weight == 1.0F);
    CHECK(choice(0.0121F).outgoing == 1);
    CHECK(choice(0.05F).version == 2);
    CHECK(choice(1.0F).version == 3);
    CHECK(choice(1.0F).outgoing == 3);
    // Without a fade it changes directly.
    CHECK(choice(0.011F, 0.0F).weight == 1.0F);
    CHECK(choice(0.011F, 0.0F).outgoing == 1);
    CHECK(choose_plant_version(record_of(part(0, 3)), 1.0F, 0.2F).version == 0);

    // What is drawn changes little by little, whatever the limit: no share of the pixels jumps.
    std::array<float, kVegetationVersionCount> before{1.0F};
    for (int step = 0; step < 4000; ++step) {
        const float limit = 0.005F * std::pow(1.001F, static_cast<float>(step)); // to 0.27
        CAPTURE(limit);
        const PlantVersionChoice now = choice(limit);
        std::array<float, kVegetationVersionCount> shares{};
        shares.at(now.version) += now.weight;
        shares.at(now.outgoing) += 1.0F - now.weight;
        for (std::size_t v = 0; v < shares.size(); ++v) {
            REQUIRE(std::abs(shares.at(v) - before.at(v)) < 0.01F);
        }
        before = shares;
    }
}

TEST_CASE("the limit of a version follows the size on screen and the shadow map's texels",
          "[scene_renderer][vegetation][versions]") {
    const VegetationDrawInput draw = versioned_part();
    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 1}};
    const VegetationInput input{.types = types, .draws = {&draw, 1}, .instances = {}};
    const VegetationDrawRecord record = record_of(draw);
    core::Camera camera = looking_down_minus_z();
    camera.position = {0.0F, 2.0F, 0.0F};
    camera.target = {3.0F, 1.0F, -4.0F}; // the direction does not matter
    std::array<shadows::ShadowCascadeData, 2> cascades{};
    cascades[0].texel_world_size = 0.01F;
    cascades[1].texel_world_size = 0.05F;
    VegetationQuality quality{.version_error_pixels = 2.0F, .shadow_version_error_texels = 3.0F};
    const auto params = [&](std::uint32_t height) {
        return make_vegetation_params(input, {}, camera.view_projection(), cascades,
                                      camera.position, 0.0, quality, height);
    };
    // The sphere's nearest point is 10 m away; its centre at (0, 2, -11).
    const VegetationInstance near = plant(0, 0.0F, -11.0F);
    const float pixel = 2.0F * std::tan(camera.fov_radians * 0.5F) / 1000.0F;
    const VegetationParams view = params(1000);
    CHECK(plant_version_limit(view, record, near, 0) == Approx(2.0F * pixel * 10.0F));
    // A plant twice as large shows its errors twice as large: centre at 4 m, radius 2 m.
    const VegetationInstance large = plant(0, 0.0F, -11.0F, 2.0F);
    const float distance = std::sqrt((11.0F * 11.0F) + (2.0F * 2.0F)) - 2.0F;
    CHECK(plant_version_limit(view, record, large, 0) == Approx(pixel * distance));
    // Inside the sphere: the original.
    CHECK(plant_version_limit(view, record, plant(0, 0.2F, 0.0F), 0) == 0.0F);
    CHECK(plant_version_limit(view, record, near, 1) == Approx(0.03F));
    CHECK(plant_version_limit(view, record, large, 2) == Approx(0.075F));
    CHECK(plant_version_limit(params(500), record, near, 0) == Approx(4.0F * pixel * 10.0F));
    CHECK(plant_version_limit(params(0), record, near, 0) == 0.0F);
}

TEST_CASE("fifty thousand plants of three parts stay under the memory cap",
          "[scene_renderer][vegetation][versions]") {
    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 3}};
    const std::vector<VegetationDrawInput> draws(3, versioned_part());
    const std::vector<VegetationInstance> instances(50000);
    const VegetationInput input{.types = types, .draws = draws, .instances = instances};
    CHECK(vegetation_input_error(input).empty());
    std::vector<std::uint32_t> bases;
    CHECK(build_vegetation_buffer(input, bases).total_size < kMaxVegetationOutputBytes / 5);
}

TEST_CASE("the plant type table carries each type's flexibility", "[scene_renderer][wind]") {
    const std::vector<VegetationTypeInput> types = {
        {.stiffness = 0.25F, .first_draw = 0, .draw_count = 1},
        {.stiffness = 1.5F, .first_draw = 0, .draw_count = 1},
        {.stiffness = -1.0F, .first_draw = 0, .draw_count = 1},
        {.stiffness = std::numeric_limits<float>::quiet_NaN(), .first_draw = 0, .draw_count = 1}};
    const std::vector<VegetationDrawInput> draws = {part(0, 3)};
    const VegetationInput input{.types = types, .draws = draws, .instances = {}};
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(input, bases);
    const auto flexibility = [&](std::uint32_t type) {
        return read<VegetationTypeRecord>(layout.initial_bytes,
                                          layout.types_offset +
                                              (type * sizeof(VegetationTypeRecord)))
            .flexibility;
    };
    CHECK(flexibility(0) == Approx(0.75F));
    CHECK(flexibility(1) == 0.0F); // clamped to rigid
    CHECK(flexibility(2) == 1.0F); // clamped to fully flexible
    CHECK(flexibility(3) == 0.0F); // a non-finite stiffness is rigid
}

TEST_CASE("the vegetation record carries the wind and its clock", "[scene_renderer][wind]") {
    const std::vector<VegetationTypeInput> types = {{.first_draw = 0, .draw_count = 1}};
    const std::vector<VegetationDrawInput> draws = {part(0, 3)};
    const std::vector<VegetationInstance> instances = {plant(0, 0.0F, 0.0F)};
    VegetationInput input{.types = types, .draws = draws, .instances = instances};
    input.wind_velocity = {3.0F, 0.5F, -4.0F};
    input.wind_gustiness = 0.4F;
    std::vector<std::uint32_t> bases;
    const VegetationBufferLayout layout = build_vegetation_buffer(input, bases);
    const core::Mat4 vp{1.0F};
    const VegetationParams params =
        make_vegetation_params(input, layout, vp, {}, {}, kWindPeriodSeconds + 2.5);
    CHECK(params.wind[0] == 3.0F);
    CHECK(params.wind[1] == 0.5F);
    CHECK(params.wind[2] == -4.0F);
    CHECK(params.wind[3] == Approx(0.4F));
    CHECK(params.wind_time == Approx(2.5F));
    // A gustiness out of [0, 1] is clamped; a non-finite wind is no wind.
    input.wind_gustiness = 3.0F;
    input.wind_velocity = {std::numeric_limits<float>::infinity(), 0.0F, 1.0F};
    const VegetationParams sanitized = make_vegetation_params(input, layout, vp, {}, {}, 0.0);
    CHECK(sanitized.wind[0] == 0.0F);
    CHECK(sanitized.wind[2] == 0.0F);
    CHECK(sanitized.wind[3] == 1.0F);
}

TEST_CASE("the wind phase is a stable per-plant value from 0 up to 1", "[scene_renderer][wind]") {
    const float a = wind_phase({10.0F, 0.0F, -3.0F});
    CHECK(a >= 0.0F);
    CHECK(a < 1.0F);
    CHECK(wind_phase({10.0F, 7.0F, -3.0F}) == a); // the height does not change it
    CHECK(wind_phase({10.5F, 0.0F, -3.0F}) != a);
    CHECK(wind_phase({1.0e12F, 0.0F, -1.0e12F}) < 1.0F); // far coordinates stay in range
    // Many plants spread their phases over the range.
    float low = 1.0F;
    float high = 0.0F;
    for (int i = 0; i < 64; ++i) {
        const float phase = wind_phase({static_cast<float>(i) * 0.37F, 0.0F, 2.0F});
        low = std::min(low, phase);
        high = std::max(high, phase);
    }
    CHECK(low < 0.2F);
    CHECK(high > 0.8F);
}

TEST_CASE("wind_bend leaves rigid, windless and ground-level vertices where they are",
          "[scene_renderer][wind]") {
    const core::Vec3 origin{2.0F, 1.0F, -3.0F};
    const core::Vec3 top = origin + core::Vec3{0.1F, 1.5F, 0.0F};
    const WindState wind{.velocity = {6.0F, 0.0F, 0.0F}, .gustiness = 0.5F, .time = 3.0F};
    CHECK(wind_bend(top, origin, 0.0F, wind) == top);
    CHECK(wind_bend(top, origin, 0.8F, WindState{.time = 3.0F}) == top);
    // A vertical wind has no horizontal part to bend along.
    CHECK(wind_bend(top, origin, 0.8F, WindState{.velocity = {0.0F, 9.0F, 0.0F}}) == top);
    const core::Vec3 base = origin + core::Vec3{0.3F, 0.0F, 0.2F};
    CHECK(wind_bend(base, origin, 0.8F, wind) == base);
    const core::Vec3 below = origin + core::Vec3{0.0F, -0.5F, 0.0F};
    CHECK(wind_bend(below, origin, 0.8F, wind) == below);
}

TEST_CASE("wind_bend leans a plant downwind, more at the top and less when stiffer, without "
          "stretching it",
          "[scene_renderer][wind]") {
    const core::Vec3 origin{0.0F, 0.0F, 0.0F};
    const core::Vec3 direction = glm::normalize(core::Vec3{3.0F, 0.0F, 4.0F});
    const WindState wind{.velocity = direction * 8.0F, .gustiness = 0.0F, .time = 0.0F};
    // Detail flutter bounds: 0.004 m per m/s at flexibility 1.
    const float flutter = 0.004F * 8.0F * 1.5F;
    for (const float t : {0.0F, 0.7F, 1.9F, 5.3F}) {
        CAPTURE(t);
        WindState at = wind;
        at.time = t;
        const core::Vec3 top{0.0F, 2.0F, 0.0F};
        const core::Vec3 middle{0.0F, 1.0F, 0.0F};
        const core::Vec3 bent_top = wind_bend(top, origin, 1.0F, at);
        const core::Vec3 bent_middle = wind_bend(middle, origin, 1.0F, at);
        const core::Vec3 stiff_top = wind_bend(top, origin, 0.3F, at);
        const float lean_top = glm::dot(bent_top - top, direction);
        const float lean_middle = glm::dot(bent_middle - middle, direction);
        const float lean_stiff = glm::dot(stiff_top - top, direction);
        CHECK(lean_top > 0.05F);
        CHECK(lean_top > lean_middle);
        CHECK(lean_stiff < lean_top);
        CHECK(lean_stiff > 0.0F);
        // The distance to the origin is kept, up to the flutter.
        CHECK(glm::length(bent_top - origin) == Approx(2.0F).margin(flutter));
        // It bends downward as it leans (the top lowers).
        CHECK(bent_top.y < top.y + flutter);
    }
    // A stronger wind leans further; past the maximum speed it leans no further.
    const core::Vec3 top{0.0F, 2.0F, 0.0F};
    const auto lean_at = [&](float speed) {
        const WindState w{.velocity = direction * speed, .gustiness = 0.0F, .time = 0.0F};
        return glm::dot(wind_bend(top, origin, 1.0F, w) - top, direction);
    };
    CHECK(lean_at(10.0F) > lean_at(3.0F));
    CHECK(lean_at(40.0F) == Approx(lean_at(20.0F)));
}

TEST_CASE("wind_bend is a pure function of the wind clock: a held clock holds the plants",
          "[scene_renderer][wind]") {
    const core::Vec3 origin{4.0F, 0.0F, 1.0F};
    const core::Vec3 vertex = origin + core::Vec3{0.2F, 1.2F, -0.1F};
    WindState wind{.velocity = {5.0F, 0.0F, 2.0F}, .gustiness = 0.6F, .time = 12.25F};
    const core::Vec3 held = wind_bend(vertex, origin, 0.7F, wind);
    CHECK(wind_bend(vertex, origin, 0.7F, wind) == held); // Pause: same clock, same pose
    wind.time = 12.25F + (1.0F / 60.0F);                  // Step: one tick later, it moves
    CHECK(wind_bend(vertex, origin, 0.7F, wind) != held);
    // The wrap at kWindPeriodSeconds is seamless.
    wind.time = 0.5F;
    const core::Vec3 early = wind_bend(vertex, origin, 0.7F, wind);
    wind.time = static_cast<float>(kWindPeriodSeconds) + 0.5F;
    const core::Vec3 wrapped = wind_bend(vertex, origin, 0.7F, wind);
    CHECK(wrapped.x == Approx(early.x).margin(2e-3));
    CHECK(wrapped.y == Approx(early.y).margin(2e-3));
    CHECK(wrapped.z == Approx(early.z).margin(2e-3));
    // Plants at different places sway out of step.
    const core::Vec3 other_origin = origin + core::Vec3{3.1F, 0.0F, 0.0F};
    wind.time = 7.0F;
    const core::Vec3 a = wind_bend(vertex, origin, 0.7F, wind) - vertex;
    const core::Vec3 b = wind_bend(other_origin + (vertex - origin), other_origin, 0.7F, wind) -
                         vertex - (other_origin - origin);
    CHECK(glm::length(a - b) > 1e-4F);
}

TEST_CASE("the gusts raise the lean when the wind is gusty", "[scene_renderer][wind]") {
    const core::Vec3 origin{0.0F, 0.0F, 0.0F};
    const core::Vec3 top{0.0F, 1.5F, 0.0F};
    float steady_max = 0.0F;
    float gusty_max = 0.0F;
    for (int step = 0; step < 160; ++step) {
        const float t = static_cast<float>(step) * 0.05F;
        const WindState steady{.velocity = {6.0F, 0.0F, 0.0F}, .gustiness = 0.0F, .time = t};
        const WindState gusty{.velocity = {6.0F, 0.0F, 0.0F}, .gustiness = 1.0F, .time = t};
        steady_max = std::max(steady_max, wind_bend(top, origin, 1.0F, steady).x);
        gusty_max = std::max(gusty_max, wind_bend(top, origin, 1.0F, gusty).x);
    }
    CHECK(gusty_max > steady_max * 1.3F);
}

TEST_CASE("the plants draw with the FOLIAGE vertex stages in every view",
          "[scene_renderer][wind]") {
    test::CountingDevice device;
    const SceneRendererDesc desc = scene_desc();
    SceneRenderer renderer(device, desc);
    shader_system::ShaderLibrary shaders(default_shader_directory(),
                                         device.capabilities().shader_format);
    const std::size_t lit = test::shader_code_hash(shaders.load("foliage_mesh.vert"));
    const std::size_t caster = test::shader_code_hash(shaders.load("foliage_shadow.vert"));
    const std::size_t masked_caster =
        test::shader_code_hash(shaders.load("foliage_shadow_alpha.vert"));

    const std::vector<VegetationTypeInput> types = {{.draw_distance = 60.0F,
                                                     .cast_shadows = true,
                                                     .radius = 1.0F,
                                                     .stiffness = 0.2F,
                                                     .first_draw = 0,
                                                     .draw_count = 2}};
    // Part 0 is alpha-masked (the alpha-tested caster), part 1 opaque (the depth-only caster).
    const std::vector<VegetationDrawInput> draws = {part(0, 6), part(6, 6, false)};
    const std::vector<VegetationInstance> instances = {plant(0, 0.0F, -5.0F)};
    VegetationInput vegetation{
        .types = types, .draws = draws, .instances = instances, .revision = 1};
    vegetation.wind_velocity = {4.0F, 0.0F, 0.0F};
    const lighting::LightData lights[] = {sun()};
    FrameInput input = frame(lights, &vegetation);
    input.time_seconds = 9.5;
    renderer.begin_frame(input);
    const VegetationParams params = test::SceneBlock(device, renderer).vegetation();
    CHECK(params.wind[0] == 4.0F);
    CHECK(params.wind_time == 9.5F);

    test::ViewGraph view(device);
    VegetationRecorder cmd;
    view.record(renderer, cmd);
    REQUIRE(cmd.indirect_pipelines.size() == 10);
    for (std::uint32_t cascade = 0; cascade < shadows::kCascadeCount; ++cascade) {
        CAPTURE(cascade);
        CHECK(device.vertex_shader_hash(cmd.indirect_pipelines[cascade * 2]) == masked_caster);
        CHECK(device.vertex_shader_hash(cmd.indirect_pipelines[(cascade * 2) + 1]) == caster);
    }
    CHECK(device.vertex_shader_hash(cmd.indirect_pipelines[8]) == lit);
    CHECK(device.vertex_shader_hash(cmd.indirect_pipelines[9]) == lit);
}

TEST_CASE("a renderer without the vegetation pass creates no FOLIAGE or grass pipelines",
          "[scene_renderer][wind]") {
    test::CountingDevice with_device;
    SceneRenderer with(with_device, scene_desc());
    test::CountingDevice without_device;
    SceneRendererDesc preview = scene_desc();
    preview.light_culling = false;
    SceneRenderer without(without_device, preview);
    // The lit pipelines (8 variants x 3 modes) and the two casters again, FOLIAGE, the grass
    // blades' pipeline per mode (0038:T003b) and their caster (0038:T005b).
    CHECK(with_device.graphics_pipelines_created() ==
          without_device.graphics_pipelines_created() + (kLitVariantCount * 3) + 2 + 3 + 1);
}

TEST_CASE("A tree's trunk body is placed, turned and scaled like the drawn plant",
          "[vegetation][physics][tree_collision]") {
    using Catch::Matchers::WithinAbs;
    constexpr float kTolerance = 1.0e-5F;
    world::PlantType tree;
    tree.name = "tree";
    tree.tree = true;
    tree.trunk = world::Collider{.center = {0.2F, 1.5F, -0.1F},
                                 .shape = physics::BoxShape{.half_extents = {0.3F, 1.5F, 0.4F}}};
    const world::PlantInstance instance{
        .plant_type = 0, .position = {4.0F, 2.0F, -3.0F}, .yaw = 0.7F, .scale = 1.5F};

    const physics::BodyDesc body = world::tree_trunk_body(tree, instance);
    CHECK(body.motion_type == physics::MotionType::Static);
    CHECK(body.position == core::Vec3{4.0F, 2.0F, -3.0F});
    const auto& box = std::get<physics::BoxShape>(body.shape);
    CHECK_THAT(box.half_extents.x, WithinAbs(0.45F, kTolerance));
    CHECK_THAT(box.half_extents.y, WithinAbs(2.25F, kTolerance));
    CHECK_THAT(box.half_extents.z, WithinAbs(0.6F, kTolerance));

    // The trunk's centre and axes in the world agree with the drawn plant's model matrix.
    const VegetationInstance drawn{
        .plant_type = 0, .position = {4.0F, 2.0F, -3.0F}, .yaw = 0.7F, .scale = 1.5F};
    const auto model = vegetation_instance_model(drawn, core::Mat4{1.0F});
    const core::Vec3 drawn_centre = core::Vec3(model * glm::vec4(tree.trunk.center, 1.0F));
    const core::Vec3 body_centre = body.position + (body.rotation * body.shape_offset);
    CHECK(glm::length(body_centre - drawn_centre) < kTolerance);
    const core::Vec3 drawn_x = core::Vec3(model * glm::vec4(1.0F, 0.0F, 0.0F, 0.0F)) / 1.5F;
    CHECK(glm::length((body.rotation * core::Vec3{1.0F, 0.0F, 0.0F}) - drawn_x) < kTolerance);

    // A sphere trunk scales its radius.
    tree.trunk = world::Collider{.center = {0.0F, 0.5F, 0.0F},
                                 .shape = physics::SphereShape{.radius = 0.4F}};
    const physics::BodyDesc sphere = world::tree_trunk_body(
        tree, world::PlantInstance{
                  .plant_type = 0, .position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F, .scale = 2.0F});
    CHECK_THAT(std::get<physics::SphereShape>(sphere.shape).radius, WithinAbs(0.8F, kTolerance));
    CHECK_THAT(sphere.shape_offset.y, WithinAbs(1.0F, kTolerance));
}
