#include "light_culling_feature.hpp"

#include <aurore/gpu_layouts/lighting.hpp>
#include <aurore/lighting/cluster_config.hpp>

#include <cmath>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

namespace rg = render_graph;

lighting::ClusterView cluster_view(const FrameView& frame) noexcept {
    return {.view = frame.camera.view(),
            .near_plane = frame.camera.near_plane,
            .far_plane = frame.cluster_range, // the clusters' depth range (ADR-0036 section 4)
            .tan_half_fov_y = std::tan(frame.camera.fov_radians * 0.5F),
            .aspect = frame.camera.aspect};
}

LightCullingFeature::LightCullingFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                                         bool enabled) {
    const auto create_storage = [&](std::size_t size) {
        return OwnedBuffer(device, device.create_buffer({.size = size,
                                                         .usage = rhi::BufferUsage::StorageBuffer |
                                                                  rhi::BufferUsage::TransferDst,
                                                         .memory = rhi::MemoryUsage::GpuOnly}));
    };
    // Empty clusters name no slice of the index list.
    const std::vector<gpu_layouts::ClusterLightRange> empty_clusters(lighting::kClusterCount);
    const std::size_t cluster_bytes = std::span(empty_clusters).size_bytes();
    cluster_ranges_ = create_storage(cluster_bytes);
    device.upload_buffer_data(cluster_ranges_.get(), 0, empty_clusters.data(), cluster_bytes);
    light_indices_ =
        create_storage((enabled ? lighting::kLightIndexListCapacity : 1U) * sizeof(std::uint32_t));
    if (enabled) {
        rhi::ComputePipelineDesc desc{};
        desc.compute_shader = shaders.load("light_culling.comp");
        desc.push_constant_size = sizeof(gpu_layouts::CullingPushConstants);
        pipeline_ = {device, device.create_compute_pipeline(desc)};
    }
}

void LightCullingFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                     const FrameView& frame) const {
    if (!enabled()) {
        return;
    }
    // Every graph leaves them where fragment shaders read them, as their first upload does.
    const auto import = [&](const char* name, const OwnedBuffer& buffer) {
        return graph.import_buffer(
            name, {.buffer = buffer.get(), .initial_state = rhi::ResourceState::ShaderReadOnly});
    };
    textures.cluster_ranges = import("cluster ranges", cluster_ranges_);
    textures.light_indices = import("light indices", light_indices_);
    graph.add_pass(
        {.name = "Light culling",
         .kind = rg::PassKind::Compute,
         .buffers = {{.buffer = textures.cluster_ranges, .usage = rg::Usage::ComputeWrite},
                     {.buffer = textures.light_indices, .usage = rg::Usage::ComputeWrite}},
         .execute = [this, &frame](rhi::CommandList& cmd) { dispatch(cmd, frame); }});
}

void LightCullingFeature::dispatch(rhi::CommandList& cmd, const FrameView& frame) const {
    const rhi::PipelineHandle pipeline = pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "pass",
                   {{"lights", frame.light_records},
                    {"cluster_ranges", rhi::BufferRange{.buffer = cluster_ranges_.get()}},
                    {"light_indices", rhi::BufferRange{.buffer = light_indices_.get()}}});
    gpu_layouts::CullingPushConstants push{};
    const lighting::ClusterView view = cluster_view(frame);
    std::memcpy(push.view, glm::value_ptr(view.view), sizeof(push.view));
    push.near_plane = view.near_plane;
    push.far_plane = view.far_plane;
    push.tan_half_fov_y = view.tan_half_fov_y;
    push.aspect = view.aspect;
    push.light_count = static_cast<std::uint32_t>(frame.lights.lights.size());
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(lighting::kClusterGridX, lighting::kClusterGridY, lighting::kClusterGridZ);
}

} // namespace aurore::scene_renderer
