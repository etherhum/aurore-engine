#include "terrain_feature.hpp"

#include <aurore/gpu_layouts/shadows.hpp>

#include <cstddef>
#include <cstring>

namespace aurore::scene_renderer {

TerrainFeature::TerrainFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                               bool entity_ids) {
    // Stream 0 is the 16 B position + morph height stream; the attribute and instance streams are
    // the meshes'. The lit pipelines shade with the layered terrain fragment stage (0037:T002a).
    rhi::GraphicsPipelineDesc lit = lit_pipeline_desc(shaders, entity_ids);
    lit.vertex_shader = shaders.load("terrain.vert", {{"SHADOW_DEPTH", "0"}});
    lit.vertex_input.bindings[0].stride = kTerrainVertexStride;
    lit.vertex_input.attributes[0] = attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, 0);
    // The terrain fragment stage builds its own frames: no tangent (location 10, the last one).
    lit.vertex_input.attributes.pop_back();
    lit.front_face = rhi::FrontFace::CounterClockwise; // a terrain is never mirrored
    for (std::size_t mode = 0; mode < kLitModes.size(); ++mode) {
        lit.fragment_shader =
            shaders.load("terrain.frag", terrain_frag_defines(kLitModes[mode], entity_ids));
        lit_pipelines_[mode] = {device, device.create_graphics_pipeline(lit)};
    }

    rhi::GraphicsPipelineDesc shadow = caster_pipeline_desc(shaders);
    shadow.vertex_shader = shaders.load("terrain.vert", {{"SHADOW_DEPTH", "1"}});
    shadow.vertex_input.bindings[0].stride = kTerrainVertexStride;
    shadow.vertex_input.attributes[0] = attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, 0);
    shadow.vertex_input.attributes.push_back(
        attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags)));
    shadow.push_constant_size = sizeof(gpu_layouts::TerrainShadowPushConstants);
    shadow_pipeline_ = {device, device.create_graphics_pipeline(shadow)};
}

TerrainParams TerrainFeature::prepare(FrameView& frame, const TerrainInput* terrain) {
    chunks_.clear();
    plan_ = {};
    TerrainParams record{};
    if (terrain != nullptr && is_drawable(*terrain)) {
        chunks_.assign(terrain->chunks.begin(), terrain->chunks.end());
        index_buffers_ = terrain->index_buffers;
        index_counts_ = terrain->index_counts;
        record = make_terrain_params(terrain->material); // its layers (0037:T002a)
        std::vector<InstanceData>& instances = frame.plan.instances;
        plan_ = plan_terrain(*terrain, frame.camera, frame.cascades,
                             static_cast<std::uint32_t>(instances.size()), frame.quality.terrain,
                             frame.above.has_value() ? &frame.above->view_projection : nullptr,
                             frame.spot_views);
        instances.insert(instances.end(), plan_.instances.begin(), plan_.instances.end());
    }
    frame.stats.terrain_chunks_drawn = static_cast<std::uint32_t>(plan_.view.size());
    frame.stats.terrain_chunks_culled = plan_.culled;
    frame.stats.terrain_shadow_chunks = 0;
    for (const std::vector<TerrainChunkDraw>& cascade : plan_.cascades) {
        frame.stats.terrain_shadow_chunks += static_cast<std::uint32_t>(cascade.size());
    }
    for (const std::vector<TerrainChunkDraw>& spot : plan_.spots) {
        frame.stats.terrain_shadow_chunks += static_cast<std::uint32_t>(spot.size());
    }
    return record;
}

void TerrainFeature::draw(rhi::CommandList& cmd, const FrameView& frame) const {
    if (plan_.view.empty()) {
        return;
    }
    const rhi::PipelineHandle pipeline = lit_pipelines_[lit_mode(frame)].get();
    bind_lit_pipeline(cmd, pipeline, frame);
    // The terrain fragment stage reads its material from the terrain record, not from the push
    // constants' material and texture indices.
    const gpu_layouts::LitPushConstants push = lit_push_constants(frame);
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint64_t zero_offsets[3] = {0, 0, 0};
    for (const TerrainChunkDraw& chunk : plan_.view) {
        const TerrainLodMesh& mesh = chunks_[chunk.chunk].lods[chunk.lod];
        const rhi::BufferHandle buffers[3] = {mesh.vertex_buffer, mesh.attribute_buffer,
                                              frame.instances};
        cmd.bind_vertex_buffers(0, buffers, zero_offsets);
        cmd.bind_index_buffer(index_buffers_[chunk.lod]);
        cmd.draw_indexed(index_counts_[chunk.lod], 0, 1, chunk.instance);
    }
}

void TerrainFeature::draw_shadow(rhi::CommandList& cmd, const FrameView& frame,
                                 std::uint32_t view) const {
    const std::vector<TerrainChunkDraw>& chunks = view >= kFirstSpotView
                                                      ? plan_.spots[view - kFirstSpotView]
                                                  : view == kAboveView ? plan_.above
                                                                       : plan_.cascades[view];
    if (chunks.empty()) {
        return;
    }
    const rhi::PipelineHandle pipeline = shadow_pipeline_.get();
    cmd.bind_pipeline(pipeline);
    gpu_layouts::TerrainShadowPushConstants push{};
    std::memcpy(push.view_projection, depth_view_matrix(frame, view), sizeof(push.view_projection));
    push.camera_position[0] = frame.camera.position.x;
    push.camera_position[1] = frame.camera.position.y;
    push.camera_position[2] = frame.camera.position.z;
    cmd.push_constants(pipeline, &push, sizeof(push));
    const rhi::BufferHandle instance_buffer[1] = {frame.instances};
    const std::uint64_t zero_offset[1] = {0};
    cmd.bind_vertex_buffers(2, instance_buffer, zero_offset);
    for (const TerrainChunkDraw& chunk : chunks) {
        cmd.bind_vertex_buffer(chunks_[chunk.chunk].lods[chunk.lod].vertex_buffer);
        cmd.bind_index_buffer(index_buffers_[chunk.lod]);
        cmd.draw_indexed(index_counts_[chunk.lod], 0, 1, chunk.instance);
    }
}

} // namespace aurore::scene_renderer
