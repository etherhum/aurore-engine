#include "shadow_feature.hpp"

#include <aurore/gpu_layouts/shadows.hpp>

#include <cstring>
#include <format>
#include <span>
#include <stdexcept>
#include <utility>

#include "generated_instances.hpp"
#include "mesh_pipelines.hpp"
#include "skinning_feature.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

// The cosine of the turn beyond which the maps are placed anew: an hour that jumped, or the moon
// after the sun. By then every shadow has moved anyway.
constexpr float kHeldTurnCosine = 0.9994F; // 2 degrees

} // namespace

ShadowFeature::ShadowFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                             bool enabled)
    : device_(device), enabled_(enabled), map_(create_map({})) {
    pipeline_ = {device, device.create_graphics_pipeline(caster_pipeline_desc(shaders))};
    alpha_pipeline_ = {device,
                       device.create_graphics_pipeline(alpha_caster_pipeline_desc(shaders))};
}

PersistentImage ShadowFeature::create_map(const ShadowQuality& quality) const {
    const std::uint32_t size = enabled_ ? quality.map_size : 1U;
    PersistentImage map;
    map.image = {device_, device_.create_image({.width = size,
                                                .height = size,
                                                .format = rhi::Format::D32_SFLOAT,
                                                .usage = rhi::ImageUsage::DepthStencilAttachment |
                                                         rhi::ImageUsage::Sampled,
                                                .memory = rhi::MemoryUsage::GpuOnly,
                                                .array_layers = quality.cascades})};
    if (!map.handle().valid()) {
        throw std::runtime_error("the device cannot create the shadow map");
    }
    return map;
}

bool ShadowFeature::prepare(const FrameView& frame) {
    if (!enabled_ || !frame.shadows_enabled || !frame.lights.has_sun) {
        return false;
    }
    const lighting::LightData& sun = frame.lights.lights[0];
    const core::Vec3 direction{sun.position_or_direction[0], sun.position_or_direction[1],
                               sun.position_or_direction[2]};
    if (!frame.clock || core::dot(core::normalize(direction), held_direction_) < kHeldTurnCosine) {
        holds_ = {};
    }
    held_direction_ = core::normalize(direction);
    cascades_ =
        fit_shadow_cascades(frame.camera, direction, frame.shadow_distance, frame.quality.shadows,
                            frame.clock ? std::span(holds_) : std::span<shadows::CascadeHold>{});
    return true;
}

void ShadowFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                               const FrameView& frame, const DrawCasters& other_casters) {
    // The fog and the particles bind the map also without shadows, so it is cleared once for them.
    const bool bound = frame.fog_volumes || frame.stats.particles > 0;
    if (!frame.shadows_active && !bound) {
        return;
    }
    textures.shadow_map = map_.import_into(graph, "shadow map", frame.quality.shadows.cascades);
    if (!frame.shadows_active && map_.written) {
        return;
    }
    for (std::uint32_t cascade = 0; cascade < frame.quality.shadows.cascades; ++cascade) {
        rg::PassDesc pass{.name = std::format("Shadow cascade {}", cascade),
                          .depth = {{.image = textures.shadow_map, .layer = cascade}},
                          .execute = [this, &frame, cascade, other_casters](rhi::CommandList& cmd) {
                              if (frame.shadows_active) {
                                  draw_meshes(cmd, frame, cascade);
                                  other_casters(cmd, cascade);
                              }
                              map_.written = true;
                          }};
        if (frame.shadows_active) {
            read_generated_instances(pass, textures);
            read_moved_vertices(pass, textures);
        }
        graph.add_pass(std::move(pass));
    }
}

void ShadowFeature::draw_meshes(rhi::CommandList& cmd, const FrameView& frame,
                                std::uint32_t view) const {
    cmd.bind_pipeline(pipeline_.get());
    gpu_layouts::ShadowPushConstants push{};
    std::memcpy(push.view_projection, depth_view_matrix(frame, view), sizeof(push.view_projection));
    cmd.push_constants(pipeline_.get(), &push, sizeof(push));

    const rhi::BufferHandle instance_buffer[1] = {frame.instances};
    const std::uint64_t zero_offset[1] = {0};
    cmd.bind_vertex_buffers(2, instance_buffer, zero_offset);

    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_index{};
    bool any_masked = false;
    for (std::size_t i = 0; i < frame.plan.draws.size(); ++i) {
        const Draw& draw = frame.plan.draws[i];
        if ((frame.culling.views[i] & cascade_view(view)) == 0) {
            continue;
        }
        if (draw.alpha_masked) {
            any_masked = true;
            continue;
        }
        if (!(draw.position_buffer == bound_position)) {
            cmd.bind_vertex_buffer(draw.position_buffer); // binding 0
            bound_position = draw.position_buffer;
        }
        if (!(draw.index_buffer == bound_index)) {
            cmd.bind_index_buffer(draw.index_buffer);
            bound_index = draw.index_buffer;
        }
        cmd.draw_indexed(draw.index_count, draw.first_index, 1, static_cast<std::uint32_t>(i));
    }
    if (any_masked) {
        draw_masked_meshes(cmd, frame, view);
    }
}

void ShadowFeature::draw_masked_meshes(rhi::CommandList& cmd, const FrameView& frame,
                                       std::uint32_t view) const {
    const rhi::PipelineHandle pipeline = alpha_pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "scene", frame.scene_block);
    gpu_layouts::ShadowAlphaPushConstants push{};
    std::memcpy(push.view_projection, depth_view_matrix(frame, view), sizeof(push.view_projection));
    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    rhi::BufferHandle bound_position{};
    rhi::BufferHandle bound_attribute{};
    rhi::BufferHandle bound_index{};
    for (std::size_t i = 0; i < frame.plan.draws.size(); ++i) {
        const Draw& draw = frame.plan.draws[i];
        if ((frame.culling.views[i] & cascade_view(view)) == 0 || !draw.alpha_masked) {
            continue;
        }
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
        push.material_index = draw.material_index;
        push.bindless_texture_index = draw.bindless_texture_index;
        cmd.push_constants(pipeline, &push, sizeof(push));
        cmd.draw_indexed(draw.index_count, draw.first_index, 1, static_cast<std::uint32_t>(i));
    }
}

} // namespace aurore::scene_renderer
