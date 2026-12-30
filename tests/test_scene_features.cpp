// 0045:T003 (ADR-0044 Decision 3): the scene renderer's feature modules, each alone in a graph on
// the counting device. The whole frame is covered by test_scene_renderer*.cpp.
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/gpu_layouts/lighting.hpp>
#include <aurore/lighting/clouds.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../engine/scene_renderer/src/features/atmosphere_feature.hpp"
#include "../engine/scene_renderer/src/features/fog_feature.hpp"
#include "../engine/scene_renderer/src/features/grass_feature.hpp"
#include "../engine/scene_renderer/src/features/light_culling_feature.hpp"
#include "../engine/scene_renderer/src/features/post_feature.hpp"
#include "../engine/scene_renderer/src/features/scene_opaque_feature.hpp"
#include "../engine/scene_renderer/src/features/shadow_feature.hpp"
#include "../engine/scene_renderer/src/features/vegetation_feature.hpp"
#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace rg = aurore::render_graph;

namespace {

using State = rhi::ResourceState;
using Event = test::CountingDevice::FrameEvent;
using Frame = test::CountingDevice::FrameCommandList;

// A lit frame of 64 x 32 pixels with a sun and what it takes to record a module's passes.
struct Fixture {
    test::CountingDevice device;
    shader_system::ShaderLibrary shaders{default_shader_directory(),
                                         device.capabilities().shader_format};
    rg::TransientPool pool{device};
    FrameView frame;
    FrameTextures textures; // what the last add() handed on

    Fixture() {
        device.enable_frames(true);
        frame.width = 64;
        frame.height = 32;
        frame.lights = prepare_lights({});
        frame.lights.has_sun = true;
        frame.lights.lights[0].position_or_direction[1] = -1.0F;
        frame.shadows_enabled = true;
        frame.black_image = device.create_sampled_image({.width = 1, .height = 1}, {});
    }

    const Frame& record(const std::function<void(rg::RenderGraph&)>& add) {
        textures = {};
        pool.begin_frame();
        rg::RenderGraph graph(pool);
        add(graph);
        graph.compile();
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { graph.execute(cmd); }));
        return device.last_frame();
    }
    // Draws of distinct meshes, the plan's instances left out.
    void add_mesh(bool casts_shadow, const DrawBounds& bounds = {}) {
        Draw draw{};
        draw.position_buffer = device.create_buffer({.size = 12});
        draw.attribute_buffer = device.create_buffer({.size = 36});
        draw.index_buffer = device.create_buffer({.size = 12});
        draw.index_count = 3;
        draw.casts_shadow = casts_shadow;
        draw.bounds = bounds;
        frame.plan.draws.push_back(draw);
    }
    // As begin_frame does, once the cascades are fitted.
    void cull() {
        frame.culling = cull_draws(frame.plan.draws, frame.camera, frame.cascades);
    }
};

SceneRendererDesc renderer_desc() {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    return desc;
}

std::size_t count(const Frame& frame, Event event) {
    return static_cast<std::size_t>(std::ranges::count(frame.events, event));
}

std::vector<std::string> pass_names(const Frame& frame) {
    std::vector<std::string> names;
    names.reserve(frame.timings.size());
    for (const rhi::GpuPassTiming& timing : frame.timings) {
        names.push_back(timing.name);
    }
    return names;
}

using StateChanges = Frame::StateChanges;

template <typename Push> Push last_push(const Frame& frame) {
    REQUIRE_FALSE(frame.push_constant_log.empty());
    const std::vector<std::uint8_t>& bytes = frame.push_constant_log.back().second;
    REQUIRE(bytes.size() == sizeof(Push));
    Push push{};
    std::memcpy(&push, bytes.data(), sizeof(Push));
    return push;
}

} // namespace

TEST_CASE("the shadow module fits its cascades only for a shadowed frame",
          "[scene_renderer][features]") {
    Fixture f;
    ShadowFeature shadows(f.device, f.shaders, true);
    const auto* map = f.device.image_desc(shadows.shadow_map());
    REQUIRE(map != nullptr);
    CHECK(map->width == shadows::kShadowMapResolution);
    CHECK(map->array_layers == shadows::kCascadeCount);

    SECTION("a sun and shadows asked for") {
        f.frame.shadow_distance = 120.0F;
        CHECK(shadows.prepare(f.frame));
        const auto expected =
            fit_shadow_cascades(f.frame.camera, core::Vec3{0.0F, -1.0F, 0.0F}, 120.0F);
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const shadows::ShadowCascadeData& fitted = shadows.cascades()[i];
            CHECK(std::ranges::equal(fitted.view_projection, expected[i].view_projection));
            CHECK(fitted.far_split_depth == expected[i].far_split_depth);
        }
    }
    SECTION("no sun") {
        f.frame.lights.has_sun = false;
        CHECK_FALSE(shadows.prepare(f.frame));
    }
    SECTION("shadows not asked for") {
        f.frame.shadows_enabled = false;
        CHECK_FALSE(shadows.prepare(f.frame));
    }
    SECTION("a renderer without shadows keeps a stand-in map") {
        ShadowFeature disabled(f.device, f.shaders, false);
        CHECK_FALSE(disabled.prepare(f.frame));
        CHECK(f.device.image_desc(disabled.shadow_map())->width == 1);
    }
}

TEST_CASE("the shadow module draws the casters into each cascade", "[scene_renderer][features]") {
    Fixture f;
    ShadowFeature shadows(f.device, f.shaders, true);
    f.add_mesh(true);
    f.add_mesh(false);
    // Far to the side of every cascade.
    f.add_mesh(true, {.min = {9.0e5F, 0.0F, 0.0F}, .max = {9.1e5F, 1.0F, 1.0F}, .valid = true});
    f.frame.shadows_active = shadows.prepare(f.frame);
    f.frame.cascades = shadows.cascades();
    f.cull();

    std::vector<std::uint32_t> other_casters;
    const auto record = [&]() -> const Frame& {
        return f.record([&](rg::RenderGraph& graph) {
            shadows.add_passes(graph, f.textures, f.frame,
                               [&](rhi::CommandList&, std::uint32_t cascade) {
                                   other_casters.push_back(cascade);
                               });
        });
    };
    const Frame& first = record();
    CHECK(f.textures.shadow_map.valid());
    CHECK(pass_names(first) == std::vector<std::string>{"Shadow cascade 0", "Shadow cascade 1",
                                                        "Shadow cascade 2", "Shadow cascade 3"});
    REQUIRE(first.offscreen_renderings.size() == shadows::kCascadeCount);
    for (std::uint32_t cascade = 0; cascade < shadows::kCascadeCount; ++cascade) {
        CHECK(first.offscreen_renderings[cascade].depth_image == shadows.shadow_map());
        CHECK(first.offscreen_renderings[cascade].depth_layer == cascade);
        CHECK(first.offscreen_renderings[cascade].depth_ops.store == rhi::StoreOp::Store);
    }
    CHECK(count(first, Event::DrawIndexed) == shadows::kCascadeCount); // one caster of the three
    CHECK(other_casters == std::vector<std::uint32_t>{0, 1, 2, 3});
    const StateChanges first_states = first.state_changes(shadows.shadow_map());
    REQUIRE_FALSE(first_states.empty());
    CHECK(first_states.front() == std::pair{State::Undefined, State::DepthAttachmentWrite});
    CHECK(first_states.back() == std::pair{State::DepthAttachmentWrite, State::ShaderReadOnly});

    // The next graph picks the map up where this one left it.
    const Frame& second = record();
    CHECK(second.state_changes(shadows.shadow_map()).front() ==
          std::pair{State::ShaderReadOnly, State::DepthAttachmentWrite});
}

TEST_CASE("a frame without shadows clears a map the fog is the first to bind",
          "[scene_renderer][features]") {
    Fixture f;
    ShadowFeature shadows(f.device, f.shaders, true);
    f.add_mesh(true);
    bool other_casters = false;
    const auto record = [&]() -> const Frame& {
        return f.record([&](rg::RenderGraph& graph) {
            shadows.add_passes(graph, f.textures, f.frame,
                               [&](rhi::CommandList&, std::uint32_t) { other_casters = true; });
        });
    };
    CHECK(record().timings.empty());
    CHECK_FALSE(f.textures.shadow_map.valid());

    f.frame.fog_volumes = true;
    const Frame& cleared = record();
    CHECK(f.textures.shadow_map.valid());
    CHECK(cleared.offscreen_renderings.size() == shadows::kCascadeCount);
    CHECK(count(cleared, Event::DrawIndexed) == 0);
    CHECK_FALSE(other_casters);

    CHECK(record().timings.empty()); // it has contents now
    CHECK(f.textures.shadow_map.valid());
}

TEST_CASE("the light culling module writes the clusters between their reads",
          "[scene_renderer][features]") {
    Fixture f;
    f.frame.cluster_range = 150.0F;
    f.frame.light_records = {.buffer = f.device.create_buffer(
                                 {.size = lighting::kMaxLights * sizeof(lighting::LightData),
                                  .usage = rhi::BufferUsage::StorageBuffer})};

    SECTION("enabled: one dispatch, ordered by the graph alone") {
        const LightCullingFeature culling(f.device, f.shaders, true);
        const Frame& frame = f.record(
            [&](rg::RenderGraph& graph) { culling.add_passes(graph, f.textures, f.frame); });
        CHECK(frame.dispatches == 1);
        CHECK(f.textures.cluster_ranges.valid());
        CHECK(f.textures.light_indices.valid());
        const StateChanges expected{{State::ShaderReadOnly, State::ComputeWrite},
                                    {State::ComputeWrite, State::ShaderReadOnly}};
        CHECK(frame.state_changes(culling.cluster_ranges()) == expected);
        CHECK(frame.state_changes(culling.light_indices()) == expected);
        CHECK(frame.memory_barriers.empty());
        const auto push = last_push<gpu_layouts::CullingPushConstants>(frame);
        CHECK(push.far_plane == 150.0F);
        CHECK(push.light_count == f.frame.lights.lights.size());
    }
    SECTION("disabled: no pass, and the clusters stay empty") {
        const LightCullingFeature culling(f.device, f.shaders, false);
        const Frame& frame = f.record(
            [&](rg::RenderGraph& graph) { culling.add_passes(graph, f.textures, f.frame); });
        CHECK(frame.dispatches == 0);
        CHECK_FALSE(f.textures.cluster_ranges.valid());
        CHECK(f.device.compute_pipelines_created() == 0);
        CHECK(std::ranges::all_of(f.device.bytes(culling.cluster_ranges()),
                                  [](std::uint8_t byte) { return byte == 0; }));
    }
}

TEST_CASE("the scene module draws into its own targets and the view's entity ids",
          "[scene_renderer][features]") {
    Fixture f;
    const SceneOpaqueFeature scene(f.device, f.shaders, true, true);
    const LightCullingFeature culling(f.device, f.shaders, true);
    f.frame.light_records = {.buffer = f.device.create_buffer(
                                 {.size = lighting::kMaxLights * sizeof(lighting::LightData),
                                  .usage = rhi::BufferUsage::StorageBuffer})};
    // The shared blocks of a renderer, which binds them the same way.
    SceneRenderer renderer(f.device, renderer_desc());
    renderer.begin_frame({});
    f.frame.frame_block = renderer.frame_block();
    f.frame.scene_block = renderer.scene_block();

    const rhi::ImageHandle ids = f.device.create_image({.width = 64,
                                                        .height = 32,
                                                        .format = rhi::Format::R32G32_UINT,
                                                        .usage = rhi::ImageUsage::ColorAttachment});
    f.frame.view.clear_color = {0.1F, 0.2F, 0.3F};
    f.add_mesh(false);
    // Behind the camera.
    const core::Vec3 behind = f.frame.camera.position + core::Vec3{0.0F, 0.0F, 50.0F};
    f.add_mesh(false, {.min = behind - 1.0F, .max = behind + 1.0F, .valid = true});
    std::ranges::fill(f.frame.plan.variant_begin, std::size_t{2});
    f.frame.plan.variant_begin[0] = 0;
    f.cull();

    std::size_t draws_before_others = 0;
    const auto record = [&]() -> const Frame& {
        return f.record([&](rg::RenderGraph& graph) {
            f.frame.view.entity_id = graph.import_image("ids", {.image = ids});
            culling.add_passes(graph, f.textures, f.frame);
            scene.add_passes(graph, f.textures, f.frame, [&](rhi::CommandList& cmd) {
                const auto& recorded = dynamic_cast<const Frame&>(cmd);
                draws_before_others = recorded.draws + count(recorded, Event::DrawIndexed);
            });
        });
    };

    SECTION("targets, reads and meshes") {
        const Frame& frame = record();
        CHECK(f.textures.scene_color.valid());
        CHECK(f.textures.scene_depth.valid());
        REQUIRE(frame.offscreen_renderings.size() == 1);
        const rhi::OffscreenRenderingDesc& targets = frame.offscreen_renderings[0];
        CHECK(targets.auxiliary_color_image == ids);
        CHECK(targets.clear_color == std::array<float, 4>{0.1F, 0.2F, 0.3F, 0.0F});
        CHECK(targets.clear_depth == kSceneDepthClear);
        const rhi::ImageDesc* color = f.device.image_desc(targets.color_image);
        REQUIRE(color != nullptr);
        CHECK(color->width == 64);
        CHECK(color->height == 32);
        CHECK(color->format == SceneRenderer::kHdrColorFormat);
        CHECK(count(frame, Event::DrawIndexed) == 1);
        CHECK(frame.draws == 0); // no background asked for
        CHECK(draws_before_others == 0);
        // It reads the clusters after the culling, whose barriers come from the graph.
        CHECK(frame.state_changes(culling.cluster_ranges()).back() ==
              std::pair{State::ComputeWrite, State::ShaderReadOnly});
        CHECK(pass_names(frame) == std::vector<std::string>{"Light culling", "Scene HDR"});
    }
    SECTION("the background comes first") {
        f.frame.background_active = true;
        CHECK(record().draws == 1);
        CHECK(draws_before_others == 1);
    }
    SECTION("a sky background waits for this frame's sky view") {
        f.frame.background_active = true;
        f.frame.sky_background = true;
        CHECK(record().draws == 0);
        f.frame.sky_view_written = true;
        CHECK(record().draws == 1);
    }
    SECTION("a preview has its own pass name") {
        f.frame.preview = true;
        CHECK(pass_names(record()).back() == "Preview scene HDR");
    }
}

TEST_CASE("the post module resolves the scene's targets into the view's output",
          "[scene_renderer][features]") {
    Fixture f;
    const PostFeature post(f.device, f.shaders, rhi::Format::R8G8B8A8_SRGB);
    SceneRenderer renderer(f.device, renderer_desc());
    renderer.begin_frame({});
    f.frame.frame_block = renderer.frame_block();
    f.frame.authored_exposure =
        test::GroupBind({}, "frame", renderer.frame_block()).range("exposure");
    f.frame.background_fog_distance = 900.0F;
    const rhi::ImageHandle output =
        f.device.create_image({.width = 64,
                               .height = 32,
                               .format = rhi::Format::R8G8B8A8_SRGB,
                               .usage = rhi::ImageUsage::ColorAttachment});
    const auto record = [&]() -> const Frame& {
        return f.record([&](rg::RenderGraph& graph) {
            f.frame.view.color = graph.import_image("output", {.image = output});
            f.textures.scene_color = graph.create_image(
                "color", {.width = 64, .height = 32, .format = SceneRenderer::kHdrColorFormat});
            f.textures.scene_depth = graph.create_image(
                "depth", {.width = 64, .height = 32, .format = SceneRenderer::kDepthFormat});
            graph.add_pass({.name = "Scene",
                            .color = {{.image = f.textures.scene_color}},
                            .depth = {{.image = f.textures.scene_depth}}});
            post.add_passes(graph, f.textures, f.frame);
        });
    };

    const Frame& frame = record();
    CHECK(pass_names(frame) == std::vector<std::string>{"Scene", "Post"});
    REQUIRE(frame.offscreen_renderings.size() == 2);
    const rhi::OffscreenRenderingDesc& scene_targets = frame.offscreen_renderings[0];
    CHECK(frame.offscreen_renderings[1].color_image == output);
    CHECK(frame.offscreen_renderings[1].color_ops.load == rhi::LoadOp::Discard);
    CHECK(frame.draws == 1);
    const std::vector<test::GroupBind> binds = frame.pass_binds();
    REQUIRE(binds.size() == 1);
    CHECK(binds[0].sampled("scene_color") == scene_targets.color_image);
    CHECK(binds[0].sampled("scene_depth") == scene_targets.depth_image);
    CHECK(binds[0].sampled("cloud_color") == f.frame.black_image);
    CHECK(binds[0].sampled("cloud_distance") == f.frame.black_image);
    CHECK(binds[0].range("next_exposure").buffer == f.frame.authored_exposure.buffer);
    for (const rhi::ImageHandle image : {scene_targets.color_image, scene_targets.depth_image}) {
        CHECK(frame.state_changes(image).back().second == State::ShaderReadOnly);
    }
    auto push = last_push<gpu_layouts::PostPushConstants>(frame);
    CHECK(push.far_plane == 900.0F);
    CHECK(push.fog_flags == 0U);

    f.frame.stats.fog_volume_bound = true;
    CHECK(last_push<gpu_layouts::PostPushConstants>(record()).fog_flags == 0U); // not rewritten
    f.frame.stats.fog_volume_recorded = true;
    push = last_push<gpu_layouts::PostPushConstants>(record());
    CHECK(push.fog_flags == gpu_layouts::kPostFogVolume);
}

TEST_CASE("a lookup refused in the first sky frame is written by the next",
          "[scene_renderer][features]") {
    Fixture f;
    AtmosphereFeature atmosphere(f.device, f.shaders, true);
    const lighting::AtmosphereSettings settings{};
    f.frame.atmosphere_record = {
        .buffer = f.device.create_buffer({.size = sizeof(lighting::AtmosphereParams),
                                          .usage = rhi::BufferUsage::StorageBuffer})};
    const auto record = [&]() -> const Frame& {
        REQUIRE(atmosphere.usable(&settings, f.frame.quality.sky));
        (void)atmosphere.prepare(f.frame, lighting::make_atmosphere_params(settings));
        f.frame.sky_view_written = false;
        return f.record(
            [&](rg::RenderGraph& graph) { atmosphere.add_passes(graph, f.textures, f.frame); });
    };

    // The transmittance binds and the multiple scattering does not, so nothing may read the
    // lookups.
    f.device.fail_group_bind_at(2);
    const Frame& refused = record();
    CHECK(refused.dispatches == 1);
    CHECK(refused.memory_barriers.empty());
    CHECK(refused.transitions.empty());
    CHECK_FALSE(f.frame.sky_view_written);
    CHECK_FALSE(atmosphere.sky_view_params().has_value());

    const Frame& retry = record();
    CHECK(f.frame.stats.atmosphere_rebuild);
    CHECK_FALSE(f.frame.stats.aerial_perspective_active); // still nothing to apply
    CHECK(retry.dispatches == 4);
    CHECK(retry.state_changes(atmosphere.transmittance()).front() ==
          std::pair{State::ShaderReadOnly, State::ComputeWrite});
    // What was never written holds nothing, whatever the refused frame did to its layout.
    for (const rhi::ImageHandle image :
         {atmosphere.multi_scattering(), atmosphere.sky_view(), atmosphere.aerial_perspective()}) {
        CHECK(retry.state_changes(image).front() ==
              std::pair{State::Undefined, State::ComputeWrite});
    }
    CHECK(f.frame.sky_view_written);
    CHECK(atmosphere.sky_view_params().has_value());

    const Frame& steady = record();
    CHECK(steady.dispatches == 2);
    CHECK(f.frame.stats.aerial_perspective_active);
    const StateChanges rewritten{{State::ShaderReadOnly, State::ComputeWrite},
                                 {State::ComputeWrite, State::ShaderReadOnly}};
    CHECK(steady.state_changes(atmosphere.sky_view()) == rewritten);
    CHECK(steady.state_changes(atmosphere.aerial_perspective()) == rewritten);
    // One move into the compute read state serves both passes.
    const StateChanges read{{State::ShaderReadOnly, State::ComputeShaderReadOnly},
                            {State::ComputeShaderReadOnly, State::ShaderReadOnly}};
    CHECK(steady.state_changes(atmosphere.transmittance()) == read);
    CHECK(steady.state_changes(atmosphere.multi_scattering()) == read);
}

TEST_CASE("a refused fog injection keeps the history and writes no volume",
          "[scene_renderer][features]") {
    Fixture f;
    ShadowFeature shadows(f.device, f.shaders, true);
    FogFeature fog(f.device, f.shaders, true);
    SceneRendererDesc desc = renderer_desc();
    desc.light_culling = false;
    SceneRenderer renderer(f.device, desc);
    renderer.begin_frame({});
    f.frame.frame_block = renderer.frame_block();
    f.frame.black_volume = f.device.create_sampled_image(
        {.width = 1, .height = 1, .depth = 2}, std::vector<std::byte>(rhi::sampled_image_data_bytes(
                                                   {.width = 1, .height = 1, .depth = 2})));
    f.frame.fog_record = {.buffer =
                              f.device.create_buffer({.size = sizeof(lighting::FogParams),
                                                      .usage = rhi::BufferUsage::StorageBuffer})};
    f.frame.cloud_record = {.buffer =
                                f.device.create_buffer({.size = sizeof(lighting::CloudParams),
                                                        .usage = rhi::BufferUsage::StorageBuffer})};
    const lighting::FogSettings settings{.density = 0.05F};
    FrameInput input;
    input.fog = &settings;
    const auto record = [&]() -> const Frame& {
        f.frame.stats = {};
        (void)fog.prepare(f.frame, input, nullptr);
        return f.record([&](rg::RenderGraph& graph) {
            shadows.add_passes(graph, f.textures, f.frame, [](rhi::CommandList&, std::uint32_t) {});
            fog.add_passes(graph, f.textures, f.frame);
        });
    };

    const std::vector<test::GroupBind> first = record().pass_binds();
    REQUIRE(first.size() == 2);
    CHECK(first[0].sampled("history") == f.frame.black_volume);
    const rhi::ImageHandle history = first[0].storage("destination");
    CHECK(f.frame.stats.fog_volume_recorded);

    f.device.fail_group_bind_at(2); // the injection's own block
    const Frame& refused = record();
    CHECK(refused.dispatches == 0);
    CHECK(f.frame.stats.fog_history_used);
    CHECK_FALSE(f.frame.stats.fog_volume_recorded);

    // The next frame blends the last volume that was written.
    const std::vector<test::GroupBind> retry = record().pass_binds();
    REQUIRE(retry.size() == 2);
    CHECK(f.frame.stats.fog_history_used);
    CHECK(retry[0].sampled("history") == history);
    CHECK(f.device.last_frame().state_changes(history).empty()); // it rests where compute reads it
    CHECK(f.device.last_frame().state_changes(retry[0].storage("destination")).front() ==
          std::pair{State::Undefined, State::ComputeWrite});
    CHECK(f.device.last_frame().transitions.empty());
}

TEST_CASE("the modules release what they own once", "[scene_renderer][features]") {
    Fixture f;
    const std::size_t buffers = f.device.live_buffers();
    const std::size_t images = f.device.live_images();
    {
        const ShadowFeature shadows(f.device, f.shaders, true);
        const LightCullingFeature culling(f.device, f.shaders, true);
        const SceneOpaqueFeature scene(f.device, f.shaders, true, true);
        const PostFeature post(f.device, f.shaders, rhi::Format::R8G8B8A8_SRGB);
        CHECK(f.device.live_buffers() == buffers + 2);
        CHECK(f.device.live_images() == images + 1);

        OwnedBuffer first(f.device, f.device.create_buffer({.size = 4}));
        const rhi::BufferHandle handle = first.get();
        OwnedBuffer second(std::move(first));
        CHECK(second.get() == handle);
        second = OwnedBuffer(f.device, f.device.create_buffer({.size = 4})); // destroys the first
        CHECK(f.device.live_buffers() == buffers + 3);
    }
    CHECK(f.device.live_buffers() == buffers);
    CHECK(f.device.live_images() == images);
    CHECK(f.device.invalid_destroys() == 0);
}

TEST_CASE("a refused culling or generation pass draws no plants or no grass",
          "[scene_renderer][features]") {
    Fixture f;
    VegetationFeature plants(f.device, f.shaders, true, false);
    GrassFeature grass(f.device, f.shaders, true, false);
    SceneOpaqueFeature scene(f.device, f.shaders, false, false);
    SceneRenderer renderer(f.device, renderer_desc());
    renderer.begin_frame({});
    f.frame.frame_block = renderer.frame_block();
    f.frame.scene_block = renderer.scene_block();
    f.frame.vegetation_record = {
        .buffer = f.device.create_buffer(
            {.size = sizeof(VegetationParams), .usage = rhi::BufferUsage::StorageBuffer})};

    const rhi::BufferHandle mesh = f.device.create_buffer({.size = 64});
    const std::array types{VegetationTypeInput{.draw_distance = 60.0F, .draw_count = 1}};
    const std::array draws{VegetationDrawInput{
        .position_buffer = mesh, .attribute_buffer = mesh, .index_buffer = mesh, .index_count = 3}};
    const std::array instances{VegetationInstance{.scale = 1.0F}};
    const std::vector<std::uint16_t> heights(33 * 33);
    GrassInput blades{};
    blades.heights = heights;
    blades.sample_count = 33;
    blades.spacing = 1.0F;
    blades.height_scale = 1.0F;
    blades.layer_density[0] = 4.0F;
    blades.bindless_texture_index = 0;
    const VegetationInput vegetation{
        .types = types, .draws = draws, .instances = instances, .revision = 1, .grass = &blades};
    FrameInput input;
    input.vegetation = &vegetation;
    const auto record = [&]() -> const Frame& {
        plants.prepare(f.frame, input);
        grass.prepare(f.frame, input);
        return f.record([&](rg::RenderGraph& graph) {
            plants.add_passes(graph, f.textures, f.frame);
            grass.add_passes(graph, f.textures, f.frame);
            scene.add_passes(graph, f.textures, f.frame, [&](rhi::CommandList& cmd) {
                plants.draw(cmd, f.frame);
                grass.draw(cmd, f.frame);
            });
            // Nothing else keeps the scene pass.
            graph.export_image(f.textures.scene_color, State::ShaderReadOnly);
        });
    };
    const std::vector<std::string> passes{
        "Vegetation arguments", "Vegetation counting", "Vegetation ranges", "Vegetation culling",
        "Grass arguments",      "Grass generation",    "Grass clamp",       "Scene HDR"};

    const Frame& steady = record();
    CHECK(pass_names(steady) == passes);
    CHECK(steady.dispatches == 7);
    REQUIRE(steady.indirect_draws.size() == 2);
    const rhi::BufferHandle plant_buffer = steady.indirect_draws[0].buffer;
    const rhi::BufferHandle grass_buffer = steady.indirect_draws[1].buffer;

    f.device.fail_group_bind_at(2); // the plants' counting, whose later passes do nothing
    const Frame& no_plants = record();
    CHECK(no_plants.dispatches == 4);
    REQUIRE(no_plants.indirect_draws.size() == 1);
    CHECK(no_plants.indirect_draws[0].buffer == grass_buffer);

    f.device.fail_group_bind_at(5); // the grass's argument reset, whose later passes do nothing
    const Frame& no_grass = record();
    CHECK(pass_names(no_grass) == passes);
    CHECK(no_grass.dispatches == 4);
    REQUIRE(no_grass.indirect_draws.size() == 1);
    CHECK(no_grass.indirect_draws[0].buffer == plant_buffer);

    CHECK(record().indirect_draws.size() == 2);
}
