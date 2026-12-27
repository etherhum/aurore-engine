#include "scene_opaque_feature.hpp"

#include <aurore/gpu_layouts/frame.hpp>

#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <utility>

#include "generated_instances.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

SceneOpaqueFeature::SceneOpaqueFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                                       bool entity_ids, bool background)
    : entity_ids_(entity_ids) {
    for_each_lit_pipeline(
        shaders, "textured_mesh.vert", entity_ids,
        [&](std::size_t variant, std::size_t mode, const rhi::GraphicsPipelineDesc& desc) {
            lit_pipelines_[variant][mode] = {device, device.create_graphics_pipeline(desc)};
        });
    // A full-screen pipeline over the same attachments (ADR-0023 section 7, 0024:T005), with no
    // vertex input, no depth test and no depth write.
    if (background) {
        const shader_system::ShaderDefines defines = {{"ENTITY_ID_OUTPUT", entity_ids ? "1" : "0"}};
        rhi::GraphicsPipelineDesc desc{};
        desc.vertex_shader = shaders.load("environment_background.vert");
        desc.fragment_shader = shaders.load("environment_background.frag", defines);
        desc.topology = rhi::PrimitiveTopology::TriangleList;
        desc.polygon_mode = rhi::PolygonMode::Fill;
        desc.cull_mode = rhi::CullMode::None;
        desc.depth_test_enable = false;
        desc.depth_write_enable = false;
        desc.depth_attachment_format = SceneRenderer::kDepthFormat;
        desc.color_attachment_format = SceneRenderer::kHdrColorFormat;
        if (entity_ids) {
            desc.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        }
        desc.push_constant_size = sizeof(gpu_layouts::BackgroundPushConstants);
        background_pipeline_ = {device, device.create_graphics_pipeline(desc)};
    }
}

void SceneOpaqueFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                    const FrameView& frame, DrawSurfaces other_surfaces) const {
    const auto create_target = [&](const char* name, rhi::Format format) {
        return graph.create_image(name,
                                  {.width = frame.width, .height = frame.height, .format = format});
    };
    textures.scene_color = create_target("scene color", SceneRenderer::kHdrColorFormat);
    textures.scene_depth = create_target("scene depth", SceneRenderer::kDepthFormat);
    const auto& clear = frame.view.clear_color;
    rg::PassDesc pass{
        .name = frame.preview ? "Preview scene HDR" : "Scene HDR",
        // Alpha 0 marks the clear colour as display-referred (ADR-0034 section 2).
        .color = {{.image = textures.scene_color, .clear = {clear[0], clear[1], clear[2], 0.0F}}},
        // The far plane under reverse-Z (ADR-0036 section 1).
        .depth = {{.image = textures.scene_depth, .clear = kSceneDepthClear}},
        .execute = [this, &frame, others = std::move(other_surfaces)](rhi::CommandList& cmd) {
            draw_background(cmd, frame);
            others(cmd);
            draw_meshes(cmd, frame);
        }};
    if (entity_ids_) {
        pass.auxiliary = {{.image = frame.view.entity_id, .clear = frame.view.entity_id_clear}};
    }
    // The sky background reads the sky view and the transmittance toward the sun.
    for (const rg::GraphImageHandle image :
         {textures.shadow_map, textures.cloud_shadow, textures.sky_view, textures.transmittance,
          textures.environment_specular, textures.environment_brdf, textures.cover_map}) {
        if (image.valid()) {
            pass.images.push_back({.image = image});
        }
    }
    for (const rg::GraphBufferHandle buffer :
         {textures.cluster_ranges, textures.light_indices, textures.environment_diffuse}) {
        if (buffer.valid()) {
            pass.buffers.push_back({.buffer = buffer});
        }
    }
    read_generated_instances(pass, textures);
    graph.add_pass(std::move(pass));
}

void SceneOpaqueFeature::draw_background(rhi::CommandList& cmd, const FrameView& frame) const {
    // Every mesh drawn after it simply overwrites it, and its id is the null entity. The sky is
    // drawn only once this frame has written its sky view.
    if (!frame.background_active || (frame.sky_background && !frame.sky_view_written)) {
        return;
    }
    const BackgroundBasis basis = background_basis(frame.camera);
    gpu_layouts::BackgroundPushConstants push{};
    std::memcpy(push.forward, glm::value_ptr(basis.forward), sizeof(push.forward));
    std::memcpy(push.right_scaled, glm::value_ptr(basis.right_scaled), sizeof(push.right_scaled));
    std::memcpy(push.up_scaled, glm::value_ptr(basis.up_scaled), sizeof(push.up_scaled));
    const rhi::PipelineHandle pipeline = background_pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "frame", frame.frame_block);
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.draw(3);
}

void SceneOpaqueFeature::draw_meshes(rhi::CommandList& cmd, const FrameView& frame) const {
    if (frame.plan.draws.empty()) {
        return;
    }
    gpu_layouts::LitPushConstants push = lit_push_constants(frame);
    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_attribute{};
    rhi::BufferHandle bound_index{};
    for (std::size_t variant = 0; variant < kLitVariantCount; ++variant) {
        const std::size_t begin = frame.plan.variant_begin[variant];
        const std::size_t end = frame.plan.variant_begin[variant + 1];
        if (begin >= end) {
            continue;
        }
        const rhi::PipelineHandle pipeline = lit_pipelines_[variant][lit_mode(frame)].get();
        bind_lit_pipeline(cmd, pipeline, frame);
        for (std::size_t i = begin; i < end; ++i) {
            if ((frame.culling.views[i] & kCameraView) == 0) {
                continue;
            }
            const Draw& draw = frame.plan.draws[i];
            if (!(draw.position_buffer == bound_position) ||
                !(draw.attribute_buffer == bound_attribute)) {
                const rhi::BufferHandle buffers[3] = {draw.position_buffer, draw.attribute_buffer,
                                                      frame.instances};
                cmd.bind_vertex_buffers(0, buffers, zero_offsets);
                bound_position = draw.position_buffer;
                bound_attribute = draw.attribute_buffer;
            }
            if (!(draw.index_buffer == bound_index)) {
                cmd.bind_index_buffer(draw.index_buffer);
                bound_index = draw.index_buffer;
            }
            push.bindless_texture_index = draw.bindless_texture_index;
            push.material_index = draw.material_index;
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.draw_indexed(draw.index_count, draw.first_index, 1, static_cast<std::uint32_t>(i));
        }
    }
}

} // namespace aurore::scene_renderer
