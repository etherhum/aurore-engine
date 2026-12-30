#include "post_feature.hpp"

#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <utility>

namespace aurore::scene_renderer {

namespace rg = render_graph;

PostFeature::PostFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                         rhi::Format output_format) {
    rhi::GraphicsPipelineDesc desc{};
    desc.vertex_shader = shaders.load("environment_background.vert");
    desc.fragment_shader = shaders.load("post_process.frag");
    desc.topology = rhi::PrimitiveTopology::TriangleList;
    desc.polygon_mode = rhi::PolygonMode::Fill;
    desc.cull_mode = rhi::CullMode::None;
    desc.depth_test_enable = false;
    desc.depth_write_enable = false;
    desc.color_attachment_format = output_format;
    desc.push_constant_size = sizeof(gpu_layouts::PostPushConstants);
    pipeline_ = {device, device.create_graphics_pipeline(desc)};
}

FrameImages frame_images(const rg::RenderGraph& graph, const FrameTextures& textures,
                         const FrameView& frame) {
    const auto image_or_black = [&](rg::GraphImageHandle image) {
        return image.valid() ? graph.image(image) : frame.black_image;
    };
    return {.color = graph.image(textures.scene_color),
            .depth = graph.image(textures.scene_depth),
            .cloud_color = image_or_black(textures.cloud_color),
            .cloud_distance = image_or_black(textures.cloud_distance),
            .particles = image_or_black(textures.particles),
            .has_particles = textures.particles.valid()};
}

std::vector<rhi::BindGroupResource> frame_image_values(const FrameImages& images) {
    return {{"scene_color", rhi::SampledTextureView{.image = images.color}},
            {"scene_depth", rhi::SampledTextureView{.image = images.depth}},
            {"cloud_color", rhi::SampledTextureView{.image = images.cloud_color}},
            {"cloud_distance", rhi::SampledTextureView{.image = images.cloud_distance}},
            {"particles", rhi::SampledTextureView{.image = images.particles}}};
}

void read_frame_images(rg::PassDesc& pass, const FrameTextures& textures, rg::Usage usage) {
    for (const rg::GraphImageHandle image :
         {textures.scene_color, textures.scene_depth, textures.aerial_perspective,
          textures.fog_volume, textures.cloud_color, textures.cloud_distance, textures.cloud_shadow,
          textures.particles}) {
        if (image.valid()) {
            pass.images.push_back({.image = image, .usage = usage});
        }
    }
    if (textures.exposure.valid()) {
        pass.buffers.push_back({.buffer = textures.exposure, .usage = usage});
    }
}

gpu_layouts::PostPushConstants post_push_constants(const FrameView& frame,
                                                   const FrameImages& images) noexcept {
    gpu_layouts::PostPushConstants push{};
    // The depth target holds reverse-Z depth (ADR-0036 section 1).
    const core::Mat4 inverse_view_projection =
        glm::inverse(reverse_z_view_projection(frame.camera));
    std::memcpy(push.inverse_view_projection, glm::value_ptr(inverse_view_projection),
                sizeof(push.inverse_view_projection));
    push.camera_position[0] = frame.camera.position.x;
    push.camera_position[1] = frame.camera.position.y;
    push.camera_position[2] = frame.camera.position.z;
    push.screen_size[0] = static_cast<float>(frame.width);
    push.screen_size[1] = static_cast<float>(frame.height);
    push.fog_flags = post_flags(frame) | (images.has_particles ? gpu_layouts::kPostParticles : 0U);
    push.far_plane = frame.background_fog_distance; // the background's (ADR-0036)
    return push;
}

void PostFeature::add_passes(rg::RenderGraph& graph, const FrameTextures& textures,
                             const FrameView& frame) const {
    rg::PassDesc pass{.name = frame.preview ? "Preview post" : "Post",
                      .color = {{.image = frame.view.color, .load = rhi::LoadOp::Discard}},
                      .execute = [this, &graph, &frame, textures](rhi::CommandList& cmd) {
                          draw(cmd, frame, frame_images(graph, textures, frame));
                      }};
    read_frame_images(pass, textures, rg::Usage::FragmentRead);
    if (textures.next_exposure.valid()) {
        pass.buffers.push_back({.buffer = textures.next_exposure});
    }
    graph.add_pass(std::move(pass));
}

void PostFeature::draw(rhi::CommandList& cmd, const FrameView& frame,
                       const FrameImages& images) const {
    const rhi::PipelineHandle pipeline = pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "frame", frame.frame_block);
    std::vector<rhi::BindGroupResource> values = frame_image_values(images);
    values.push_back({"next_exposure", frame.next_exposure.buffer.valid()
                                           ? frame.next_exposure
                                           : frame.authored_exposure});
    cmd.bind_group(pipeline, "pass", values);
    const gpu_layouts::PostPushConstants push = post_push_constants(frame, images);
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.draw(3);
}

} // namespace aurore::scene_renderer
