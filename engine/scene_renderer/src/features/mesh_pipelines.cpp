#include "mesh_pipelines.hpp"

#include <aurore/gpu_layouts/shadows.hpp>

#include <cstring>
#include <glm/gtc/type_ptr.hpp>

namespace aurore::scene_renderer {

bool reads_spot_shadows(const FrameView& frame) noexcept {
    return frame.view.prepasses && frame.stats.spot_shadows > 0;
}

std::size_t lit_mode(const FrameView& frame) noexcept {
    if (frame.heatmap) {
        return 2;
    }
    return (reads_spot_shadows(frame) ? 3U : 0U) + (frame.shadows_active ? 0U : 1U);
}

shader_system::ShaderDefines terrain_frag_defines(LitMode mode, bool entity_id) {
    return {{"DEBUG_HEATMAP", mode.heatmap ? "1" : "0"},
            {"ENABLE_SHADOWS", mode.shadows ? "1" : "0"},
            {"SPOT_SHADOWS", mode.spot_shadows ? "1" : "0"},
            {"ENTITY_ID_OUTPUT", entity_id ? "1" : "0"}};
}

shader_system::ShaderDefines lit_frag_defines(LitMode mode, bool entity_id, bool alpha_test) {
    shader_system::ShaderDefines defines = terrain_frag_defines(mode, entity_id);
    defines.emplace_back("USE_ALPHA_TEST", alpha_test ? "1" : "0");
    return defines;
}

rhi::VertexAttribute attribute(std::uint32_t location, std::uint32_t binding, rhi::Format format,
                               std::uint32_t offset) {
    return {.location = location, .binding = binding, .format = format, .offset = offset};
}

rhi::GraphicsPipelineDesc lit_pipeline_desc(shader_system::ShaderLibrary& shaders, bool entity_id) {
    rhi::GraphicsPipelineDesc desc{};
    desc.vertex_shader = shaders.load("textured_mesh.vert");
    desc.vertex_input.bindings = {
        rhi::VertexInputBinding{.binding = 0, .stride = kPositionStride},
        rhi::VertexInputBinding{.binding = 1, .stride = kAttributeStride},
        rhi::VertexInputBinding{.binding = 2,
                                .stride = sizeof(InstanceData),
                                .input_rate = rhi::VertexInputRate::Instance},
    };
    desc.vertex_input.attributes = {
        attribute(0, 0, rhi::Format::R32G32B32_SFLOAT, 0),
        attribute(1, 1, rhi::Format::R32G32_SFLOAT, kAttributeUvOffset),
        attribute(2, 1, rhi::Format::R32G32B32_SFLOAT, 0),
        attribute(3, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 0),
        attribute(4, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 16),
        attribute(5, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 32),
        attribute(6, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 48),
        attribute(7, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, color)),
        attribute(8, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, entity_index)),
        attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags)),
        attribute(10, 1, rhi::Format::R32G32B32A32_SFLOAT, kAttributeTangentOffset),
    };
    desc.topology = rhi::PrimitiveTopology::TriangleList;
    desc.polygon_mode = rhi::PolygonMode::Fill;
    desc.cull_mode = rhi::CullMode::Back;
    desc.depth_test_enable = true;
    desc.depth_write_enable = true;
    desc.depth_compare = rhi::CompareOp::Greater; // reverse-Z (ADR-0036 section 1)
    desc.depth_attachment_format = SceneRenderer::kDepthFormat;
    desc.color_attachment_format = SceneRenderer::kHdrColorFormat;
    if (entity_id) {
        desc.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
    }
    desc.push_constant_size = sizeof(gpu_layouts::LitPushConstants);
    return desc;
}

void for_each_lit_pipeline(
    shader_system::ShaderLibrary& shaders, std::string_view vertex_shader, bool entity_id,
    const std::function<void(std::size_t, std::size_t, const rhi::GraphicsPipelineDesc&)>& create) {
    rhi::GraphicsPipelineDesc base = lit_pipeline_desc(shaders, entity_id);
    base.vertex_shader = shaders.load(vertex_shader);
    for (std::size_t mode = 0; mode < kLitModes.size(); ++mode) {
        // Masked materials draw with the alpha-tested stage (0038:T001), the others keep the
        // discard-free one and its early depth test.
        const std::array<rhi::ShaderModuleDesc, 2> fragments = {
            shaders.load("textured_mesh.frag", lit_frag_defines(kLitModes[mode], entity_id, false)),
            shaders.load("textured_mesh.frag", lit_frag_defines(kLitModes[mode], entity_id, true))};
        for (std::size_t variant = 0; variant < kLitVariantCount; ++variant) {
            rhi::GraphicsPipelineDesc desc = base;
            desc.fragment_shader = fragments[lit_variant_alpha_masked(variant) ? 1 : 0];
            desc.front_face = lit_variant_winding(variant) == WindingVariant::CounterClockwise
                                  ? rhi::FrontFace::CounterClockwise
                                  : rhi::FrontFace::Clockwise;
            // A double-sided material shows both faces (the fragment stage flips the back face's
            // normal); the front face still decides which side is the back.
            if (lit_variant_double_sided(variant)) {
                desc.cull_mode = rhi::CullMode::None;
            }
            create(variant, mode, desc);
        }
    }
}

rhi::GraphicsPipelineDesc caster_pipeline_desc(shader_system::ShaderLibrary& shaders) {
    rhi::GraphicsPipelineDesc desc{};
    desc.vertex_shader = shaders.load("shadow_depth.vert");
    desc.vertex_input.bindings = {
        rhi::VertexInputBinding{.binding = 0, .stride = kPositionStride},
        rhi::VertexInputBinding{.binding = 2,
                                .stride = sizeof(InstanceData),
                                .input_rate = rhi::VertexInputRate::Instance},
    };
    desc.vertex_input.attributes = {
        attribute(0, 0, rhi::Format::R32G32B32_SFLOAT, 0),
        attribute(3, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 0),
        attribute(4, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 16),
        attribute(5, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 32),
        attribute(6, 2, rhi::Format::R32G32B32A32_SFLOAT, offsetof(InstanceData, model) + 48),
    };
    desc.topology = rhi::PrimitiveTopology::TriangleList;
    desc.polygon_mode = rhi::PolygonMode::Fill;
    desc.cull_mode = rhi::CullMode::None;
    desc.front_face = rhi::FrontFace::CounterClockwise;
    desc.depth_test_enable = true;
    desc.depth_write_enable = true;
    desc.depth_attachment_format = rhi::Format::D32_SFLOAT;
    desc.depth_only = true;
    desc.push_constant_size = sizeof(gpu_layouts::ShadowPushConstants);
    return desc;
}

rhi::GraphicsPipelineDesc alpha_caster_pipeline_desc(shader_system::ShaderLibrary& shaders) {
    rhi::GraphicsPipelineDesc desc = caster_pipeline_desc(shaders);
    desc.vertex_shader = shaders.load("shadow_alpha.vert");
    desc.fragment_shader = shaders.load("shadow_alpha.frag");
    desc.vertex_input.bindings.insert(
        desc.vertex_input.bindings.begin() + 1,
        rhi::VertexInputBinding{.binding = 1, .stride = kAttributeStride});
    desc.vertex_input.attributes.push_back(
        attribute(1, 1, rhi::Format::R32G32_SFLOAT, kAttributeUvOffset));
    desc.push_constant_size = sizeof(gpu_layouts::ShadowAlphaPushConstants);
    return desc;
}

gpu_layouts::LitPushConstants lit_push_constants(const FrameView& frame) {
    const core::Camera& camera = frame.camera;
    gpu_layouts::LitPushConstants push{};
    const core::Mat4 view_projection = reverse_z_view_projection(camera);
    std::memcpy(push.view_projection, glm::value_ptr(view_projection),
                sizeof(push.view_projection));
    const core::Vec3 forward = core::normalize(camera.target - camera.position);
    push.camera_position[0] = camera.position.x;
    push.camera_position[1] = camera.position.y;
    push.camera_position[2] = camera.position.z;
    push.camera_forward[0] = forward.x;
    push.camera_forward[1] = forward.y;
    push.camera_forward[2] = forward.z;
    push.screen_width = static_cast<float>(frame.width);
    push.screen_height = static_cast<float>(frame.height);
    push.near_plane = camera.near_plane;
    push.far_plane = frame.cluster_range;
    return push;
}

void read_scene_light(render_graph::PassDesc& pass, const FrameTextures& textures) {
    for (const render_graph::GraphImageHandle image :
         {textures.shadow_map, textures.spot_shadow_map, textures.cloud_shadow,
          textures.environment_specular, textures.environment_brdf, textures.cover_map}) {
        if (image.valid()) {
            pass.images.push_back({.image = image});
        }
    }
    for (const render_graph::GraphBufferHandle buffer :
         {textures.cluster_ranges, textures.light_indices, textures.environment_diffuse,
          textures.exposure}) {
        if (buffer.valid()) {
            pass.buffers.push_back({.buffer = buffer});
        }
    }
}

void bind_lit_pipeline(rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                       const FrameView& frame) {
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "scene", frame.scene_block);
    cmd.bind_group(pipeline, "frame", frame.frame_block);
}

} // namespace aurore::scene_renderer
