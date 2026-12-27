#include "post_feature.hpp"

#include <aurore/gpu_layouts/frame.hpp>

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

void PostFeature::add_passes(rg::RenderGraph& graph, const FrameTextures& textures,
                             const FrameView& frame) const {
    rg::PassDesc pass{.name = frame.preview ? "Preview post" : "Post",
                      .color = {{.image = frame.view.color, .load = rhi::LoadOp::Discard}},
                      .images = {{.image = textures.scene_color}, {.image = textures.scene_depth}},
                      .execute = [this, &graph, &frame, textures](rhi::CommandList& cmd) {
                          const auto image_or_black = [&](rg::GraphImageHandle image) {
                              return image.valid() ? graph.image(image) : frame.black_image;
                          };
                          draw(cmd, frame,
                               {.color = graph.image(textures.scene_color),
                                .depth = graph.image(textures.scene_depth),
                                .cloud_color = image_or_black(textures.cloud_color),
                                .cloud_distance = image_or_black(textures.cloud_distance),
                                .particles = textures.particles.valid()
                                                 ? graph.image(textures.particles)
                                                 : rhi::ImageHandle{}});
                      }};
    for (const rg::GraphImageHandle image :
         {textures.aerial_perspective, textures.fog_volume, textures.cloud_color,
          textures.cloud_distance, textures.cloud_shadow, textures.particles}) {
        if (image.valid()) {
            pass.images.push_back({.image = image});
        }
    }
    graph.add_pass(std::move(pass));
}

void PostFeature::draw(rhi::CommandList& cmd, const FrameView& frame, const Images& images) const {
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
    push.fog_flags = post_flags(frame);
    if (images.particles.valid()) {
        push.fog_flags |= gpu_layouts::kPostParticles;
    }
    push.far_plane = frame.background_fog_distance; // the background's (ADR-0036)
    const rhi::PipelineHandle pipeline = pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "frame", frame.frame_block);
    cmd.bind_group(pipeline, "pass",
                   {{"scene_color", rhi::SampledTextureView{.image = images.color}},
                    {"scene_depth", rhi::SampledTextureView{.image = images.depth}},
                    {"cloud_color", rhi::SampledTextureView{.image = images.cloud_color}},
                    {"cloud_distance", rhi::SampledTextureView{.image = images.cloud_distance}},
                    {"particles", rhi::SampledTextureView{.image = images.particles.valid()
                                                                       ? images.particles
                                                                       : frame.black_image}}});
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.draw(3);
}

} // namespace aurore::scene_renderer
