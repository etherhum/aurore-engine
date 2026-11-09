#include <aurore/lighting/light_data.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace {

// Counts what a renderer records; every call is otherwise a no-op.
class RecordingCommandList final : public rhi::CommandList {
public:
    std::uint32_t dispatches = 0;
    std::uint32_t pipelines_bound = 0;
    std::uint32_t barriers = 0;

    void transition_swapchain_image(rhi::SwapchainImageBarrier) override {}
    void begin_rendering(const float*, rhi::ImageHandle, float) override {}
    void end_rendering() override {}
    void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t, float) override {}
    void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc&) override {}
    void bind_pipeline(rhi::PipelineHandle) override {
        ++pipelines_bound;
    }
    void bind_vertex_buffer(rhi::BufferHandle) override {}
    void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle>,
                             std::span<const std::uint64_t>) override {}
    void bind_index_buffer(rhi::BufferHandle) override {}
    void draw(std::uint32_t) override {}
    void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {}
    void push_constants(rhi::PipelineHandle, const void*, std::uint32_t) override {}
    void transition_image(rhi::ImageHandle, rhi::ResourceState, rhi::ResourceState) override {}
    void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {
        ++dispatches;
    }
    void memory_barrier(rhi::ResourceState, rhi::ResourceState) override {
        ++barriers;
    }
};

SceneRendererDesc renderer_desc(bool light_culling) {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = light_culling;
    return desc;
}

lighting::LightData sun() {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    light.position_or_direction[1] = -1.0F;
    light.intensity = 3.0F;
    return light;
}

FrameInput frame_with(std::span<const lighting::LightData> lights) {
    FrameInput input;
    input.render_width = 128;
    input.render_height = 128;
    input.camera.aspect = 1.0F;
    input.lights = lights;
    return input;
}

} // namespace

TEST_CASE("a scene frame uploads lights and cascades, a preview frame uploads neither",
          "[scene_renderer][preview]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    SceneRenderer preview(device, renderer_desc(false));
    const lighting::LightData lights[] = {sun()};

    scene.begin_frame(frame_with(lights));
    CHECK(device.light_uploads() == 1);
    CHECK(device.cascade_uploads() == 1);
    CHECK(scene.frame_stats().shadows_active);

    // The preview frame asks for shadows and carries a sun, yet leaves the device state alone.
    FrameInput preview_input = frame_with(lights);
    preview_input.upload_lights = false;
    preview.begin_frame(preview_input);
    CHECK(device.light_uploads() == 1);
    CHECK(device.cascade_uploads() == 1);
    CHECK_FALSE(preview.frame_stats().shadows_active);
}

TEST_CASE(
    "a renderer created without light culling never dispatches or touches the cluster buffers",
    "[scene_renderer][preview]") {
    test::CountingDevice device;
    SceneRenderer scene(device, renderer_desc(true));
    const std::size_t compute_with_culling = device.compute_pipelines_created();
    SceneRenderer preview(device, renderer_desc(false));
    CHECK(compute_with_culling == 1);
    CHECK(device.compute_pipelines_created() == compute_with_culling);

    FrameInput input = frame_with({});
    input.upload_lights = false;
    preview.begin_frame(input);
    RecordingCommandList preview_cmd;
    preview.record_light_culling(preview_cmd);
    preview.record_prepasses(preview_cmd);
    CHECK(preview_cmd.dispatches == 0);
    CHECK(preview_cmd.pipelines_bound == 0);
    CHECK(preview_cmd.barriers == 0);

    scene.begin_frame(frame_with({}));
    RecordingCommandList scene_cmd;
    scene.record_prepasses(scene_cmd);
    CHECK(scene_cmd.dispatches == 1);
}
