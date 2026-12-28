// The culling of the plants on a real GPU against its C++ twin (0050:T003). Hidden (gpu_bench.hpp);
// run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/core/camera.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using rhi::BufferRange;
using rhi::ResourceState;

namespace {

constexpr std::uint32_t kPlants = 1500;

// The entity, which picking reads, and the foliage word of the instances, and where the GPU writes
// them.
struct Written {
    std::vector<std::uint32_t> offsets;
    std::vector<std::uint32_t> words;

    void add(std::uint64_t instance, std::uint32_t entity, std::uint32_t foliage_word) {
        const auto at = static_cast<std::uint32_t>(instance);
        offsets.push_back(at + offsetof(InstanceData, entity_index));
        words.push_back(entity);
        offsets.push_back(at + offsetof(InstanceData, reserved));
        words.push_back(foliage_word);
    }
};

// True when a rounding of the GPU cannot change `value` stored in `steps`.
bool stores_alike(float value, float steps) {
    const float stored = value * steps;
    return std::abs(stored - std::round(stored)) < 0.4F;
}

} // namespace

TEST_CASE("the GPU chooses the same version of each plant as the C++ twin",
          "[.][gpu][scene_renderer][vegetation]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();

        // One plant per type, so that each plant's arguments can be told apart, and then one type
        // that has many plants.
        std::mt19937 random{50};
        const auto between = [&random](float low, float high) {
            return low + ((high - low) * static_cast<float>(random() % 65536U) / 65536.0F);
        };
        std::vector<VegetationTypeInput> types;
        std::vector<VegetationDrawInput> draws;
        for (std::uint32_t t = 0; t <= kPlants; ++t) {
            VegetationDrawInput draw;
            draw.position_buffer = draw.attribute_buffer = draw.index_buffer = {.id = 1};
            draw.first_index = t;
            draw.index_count = 3000 + t;
            draw.part_transform = glm::scale(core::Mat4{1.0F}, core::Vec3{between(0.5F, 1.5F)});
            draw.center = {between(-0.5F, 0.5F), between(0.0F, 3.0F), between(-0.5F, 0.5F)};
            draw.radius = between(0.1F, 2.0F);
            draw.version_count = t % kVegetationVersionCount;
            float error = between(0.002F, 0.03F);
            for (std::uint32_t v = 0; v < draw.version_count; ++v) {
                draw.versions.at(v) = {
                    .first_index = 10000 + v, .index_count = 300 - v, .error = error};
                error *= between(1.05F, 5.0F);
            }
            types.push_back({.draw_distance = between(30.0F, 90.0F),
                             .cast_shadows = t % 5 != 0,
                             .radius = 5.0F,
                             .stiffness = 0.5F,
                             .first_draw = t,
                             .draw_count = 1});
            draws.push_back(draw);
        }

        core::Camera camera;
        camera.position = {3.0F, 2.0F, 1.0F};
        camera.target = {8.0F, 1.0F, -20.0F};
        camera.aspect = 1.6F;
        std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades{};
        for (std::size_t c = 0; c < cascades.size(); ++c) {
            const float half = 8.0F * std::pow(2.0F, static_cast<float>(c));
            const core::Mat4 light =
                glm::ortho(-half, half, -half, half, 0.0F, 200.0F) *
                glm::lookAt(core::Vec3{20.0F, 60.0F, 10.0F}, camera.position, {0.0F, 1.0F, 0.0F});
            std::memcpy(cascades.at(c).view_projection, glm::value_ptr(light),
                        sizeof(cascades.at(c).view_projection));
            cascades.at(c).texel_world_size = 2.0F * half / 2048.0F;
        }
        const VegetationQuality quality{.distance_scale = 0.9F, .version_error_pixels = 1.5F};

        VegetationInput input{.types = types, .draws = draws, .instances = {}, .entity_index = 77};
        std::vector<std::uint32_t> slot_bases;
        VegetationBufferLayout layout = build_vegetation_buffer(input, slot_bases, 2);
        const auto params_of = [&] {
            VegetationParams params =
                make_vegetation_params(input, layout, camera.view_projection(), cascades,
                                       camera.position, 0.0, quality, 1080);
            // Two lamps over the plants, one that shines down and one across them.
            for (const auto& [place, target] :
                 {std::pair{core::Vec3{5.0F, 14.0F, -20.0F}, core::Vec3{6.0F, 0.0F, -22.0F}},
                  std::pair{core::Vec3{-10.0F, 3.0F, 0.0F}, core::Vec3{15.0F, 0.0F, -40.0F}}}) {
                add_spot_view(params,
                              glm::perspective(1.2F, 1.0F, 0.05F, 40.0F) *
                                  glm::lookAt(place, target, {1.0F, 0.0F, 0.0F}),
                              1024, quality);
            }
            return params;
        };
        const auto record_at = [&](std::uint32_t d) {
            VegetationDrawRecord record{};
            std::memcpy(&record,
                        layout.initial_bytes.data() + layout.draws_offset + (d * sizeof(record)),
                        sizeof(record));
            return record;
        };

        std::vector<VegetationInstance> instances;
        const VegetationParams empty = params_of();
        while (instances.size() < std::size_t{kPlants} * 4) {
            const auto type = std::min(static_cast<std::uint32_t>(instances.size()), kPlants);
            const VegetationInstance plant{
                .plant_type = type,
                .position = {between(-12.0F, 25.0F), between(-3.0F, 3.0F), between(-60.0F, 5.0F)},
                .yaw = between(0.0F, 6.0F),
                .scale = between(0.5F, 2.0F)};
            const VegetationDrawRecord record = record_at(type);
            const PlantVersionChoice choice = choose_plant_version(
                record, plant_version_limit(empty, record, plant, 0), empty.version_fade);
            const core::Vec3 position = glm::make_vec3(plant.position);
            const float fade = vegetation_fade(glm::length(position - camera.position),
                                               types[type].draw_distance * quality.distance_scale);
            if (stores_alike(choice.weight, 127.0F) && stores_alike(fade, 255.0F)) {
                instances.push_back(plant);
            }
        }
        input.instances = instances;
        REQUIRE(vegetation_input_error(input).empty());
        layout = build_vegetation_buffer(input, slot_bases, 2);
        const VegetationParams params = params_of();

        // What the twin draws: the arguments of every version, then the words of the lone plants.
        const auto draw_count = static_cast<std::uint32_t>(draws.size());
        std::vector<std::uint32_t> arguments(std::size_t{params.view_count} * draw_count *
                                             kVegetationVersionCount * 5);
        const auto argument = [&](std::uint32_t view, std::uint32_t draw, std::uint32_t version) {
            return &arguments
                [((((view * std::size_t{draw_count}) + draw) * kVegetationVersionCount) + version) *
                 5];
        };
        Written written;
        std::uint32_t fading = 0;
        std::array<std::uint32_t, kVegetationVersionCount> chosen{};
        for (const VegetationInstance& plant : instances) {
            const std::uint32_t t = plant.plant_type;
            const VegetationTypeRecord type{.draw_distance = types[t].draw_distance,
                                            .cast_shadows = types[t].cast_shadows ? 1U : 0U,
                                            .radius = types[t].radius,
                                            .first_draw = t,
                                            .draw_count = 1,
                                            .first_instance = 0,
                                            .instance_count = 0,
                                            .flexibility = 0.5F};
            const VegetationDrawRecord record = record_at(t);
            const float fade =
                vegetation_fade(glm::length(glm::make_vec3(plant.position) - camera.position),
                                type.draw_distance * quality.distance_scale);
            for (std::uint32_t view = 0; view < params.view_count; ++view) {
                if (!vegetation_visible(params, type, plant, view)) {
                    continue;
                }
                const PlantVersionChoice choice =
                    choose_plant_version(record, plant_version_limit(params, record, plant, view),
                                         view == 0 ? params.version_fade : 0.0F);
                ++argument(view, t, choice.version)[1];
                ++chosen.at(choice.version);
                const bool fades = choice.outgoing != choice.version;
                const float bends = view < params.first_spot_view ? 0.5F : 0.0F;
                if (fades) {
                    ++argument(view, t, choice.outgoing)[1];
                    ++fading;
                }
                if (t < kPlants) {
                    // The finer version comes first in the range.
                    std::uint64_t at = vegetation_output_offset(layout, view, slot_bases[t]);
                    if (fades) {
                        written.add(at, input.entity_index,
                                    pack_foliage_word(fade, bends, choice.weight, true));
                        at += sizeof(InstanceData);
                    }
                    written.add(at, input.entity_index,
                                pack_foliage_word(fade, bends, choice.weight));
                }
            }
        }
        for (std::uint32_t view = 0; view < params.view_count; ++view) {
            for (std::uint32_t d = 0; d < draw_count; ++d) {
                const VegetationDrawRecord record = record_at(d);
                std::uint32_t first = 0;
                for (std::uint32_t v = 0; v < kVegetationVersionCount; ++v) {
                    std::uint32_t* const words = argument(view, d, v);
                    words[0] = record.versions[v].index_count;
                    words[2] = record.versions[v].first_index;
                    words[4] = first;
                    first += words[1];
                }
            }
        }
        // The case means something only if every version and the cross-fade occur.
        CHECK(std::ranges::all_of(chosen, [](std::uint32_t count) { return count > 50; }));
        CHECK(fading > 50);

        const rhi::PipelineHandle cull = device.create_compute_pipeline(
            {.compute_shader =
                 bench.compile_file(rhi::ShaderStage::Compute, "vegetation_cull.comp.slang")
                     .module_desc(),
             .push_constant_size = sizeof(gpu_layouts::VegetationCullPushConstants)});
        const rhi::PipelineHandle gather = bench.compute_pipeline(R"(
struct PassResources {
    StructuredBuffer<uint> offsets;
    RWByteAddressBuffer vegetation;
    RWStructuredBuffer<uint> words;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    pass.words[id.x] = pass.vegetation.Load(pass.offsets[id.x]);
}
)");
        layout.initial_bytes.resize(layout.total_size);
        const rhi::BufferHandle vegetation = bench.buffer(std::span(layout.initial_bytes));
        const rhi::BufferHandle record = bench.buffer(std::as_bytes(std::span(&params, 1)));
        const rhi::BufferHandle offsets = bench.buffer(std::as_bytes(std::span(written.offsets)));
        const rhi::BufferHandle words = bench.buffer(written.words.size() * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            const auto wait = [&] {
                const std::array barrier{
                    rhi::BufferBarrier{.buffer = vegetation,
                                       .before = ResourceState::ComputeReadWrite,
                                       .after = ResourceState::ComputeReadWrite}};
                cmd.barriers({}, barrier, {});
            };
            cmd.bind_pipeline(cull);
            cmd.bind_group(cull, "pass",
                           {{"params", BufferRange{.buffer = record}},
                            {"vegetation", BufferRange{.buffer = vegetation}}});
            for (std::uint32_t mode = 0; mode < 4; ++mode) {
                const gpu_layouts::VegetationCullPushConstants push{.mode = mode};
                cmd.push_constants(cull, &push, sizeof(push));
                const std::uint32_t threads = mode % 2 == 0
                                                  ? params.view_count * draw_count
                                                  : static_cast<std::uint32_t>(instances.size());
                cmd.dispatch((threads + kVegetationGroupSize - 1) / kVegetationGroupSize, 1, 1);
                wait();
            }
            cmd.bind_pipeline(gather);
            cmd.bind_group(gather, "pass",
                           {{"offsets", BufferRange{.buffer = offsets}},
                            {"vegetation", BufferRange{.buffer = vegetation}},
                            {"words", BufferRange{.buffer = words}}});
            cmd.dispatch(static_cast<std::uint32_t>(written.offsets.size()), 1, 1);
        }));
        CHECK(bench.difference(vegetation, arguments) == "none");
        CHECK(bench.difference(words, written.words) == "none");
        for (const rhi::BufferHandle buffer : {vegetation, record, offsets, words}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_pipeline(cull);
    }
    log.check_clean();
}
