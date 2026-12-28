#include "skinning_feature.hpp"

#include <aurore/core/logging.hpp>

#include <algorithm>
#include <exception>
#include <iterator>
#include <optional>
#include <utility>

namespace aurore::scene_renderer {

namespace rg = render_graph;

SkinningFeature::SkinningFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders)
    : device_(device) {
    rhi::ComputePipelineDesc desc{};
    desc.compute_shader = shaders.load("skinning.comp");
    desc.push_constant_size = sizeof(gpu_layouts::SkinningPushConstants);
    pipeline_ = {device, device.create_compute_pipeline(desc)};
}

SkinningFeature::Moved SkinningFeature::create_moved(std::uint32_t vertex_count) {
    Moved moved;
    moved.vertex_count = vertex_count;
    const auto create = [&](std::size_t stride) {
        return OwnedBuffer(device_, device_.create_buffer({.size = vertex_count * stride,
                                                           .usage = rhi::BufferUsage::VertexBuffer |
                                                                    rhi::BufferUsage::StorageBuffer,
                                                           .memory = rhi::MemoryUsage::GpuOnly}));
    };
    try {
        OwnedBuffer positions = create(sizeof(float) * 3);
        moved.attributes = create(sizeof(SkinningAttributes));
        moved.positions = std::move(positions);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "A mesh stays in its stored pose: {}", error.what());
    }
    return moved;
}

std::span<const Draw> SkinningFeature::prepare(FrameStats& stats, const FrameInput& input) {
    dispatches_.clear();
    joints_.clear();
    for (auto& [key, moved] : moved_) {
        moved.used = false;
    }
    // The dispatch of each skinned mesh that the frame moves.
    std::vector<std::optional<std::size_t>> dispatch_of(input.skinned.size());
    for (std::size_t i = 0; i < input.skinned.size(); ++i) {
        const SkinnedMesh& mesh = input.skinned[i];
        if (!is_movable(mesh)) {
            continue;
        }
        Moved& moved = moved_[mesh.key];
        if (moved.vertex_count != mesh.vertex_count) {
            moved = create_moved(mesh.vertex_count);
        }
        moved.used = true;
        if (!moved.positions.get().valid()) {
            continue;
        }
        dispatch_of[i] = dispatches_.size();
        dispatches_.push_back({.mesh = mesh,
                               .first_joint = static_cast<std::uint32_t>(joints_.size()),
                               .positions = moved.positions.get(),
                               .attributes = moved.attributes.get()});
        dispatches_.back().mesh.joints = {};
        std::ranges::transform(mesh.joints, std::back_inserter(joints_), make_skinning_joint);
    }
    std::erase_if(moved_, [](const auto& entry) { return !entry.second.used; });
    stats.skinned_meshes = static_cast<std::uint32_t>(dispatches_.size());
    if (dispatches_.empty()) {
        return input.draws;
    }
    draws_.assign(input.draws.begin(), input.draws.end());
    for (Draw& draw : draws_) {
        if (draw.skinned < dispatch_of.size() && dispatch_of[draw.skinned].has_value()) {
            const Dispatch& dispatch = dispatches_[*dispatch_of[draw.skinned]];
            draw.position_buffer = dispatch.positions;
            draw.attribute_buffer = dispatch.attributes;
        }
    }
    return draws_;
}

rhi::BufferHandle SkinningFeature::upload_joints() {
    if (joints_.size() > joint_capacity_) {
        const std::size_t capacity = std::max(joints_.size(), joint_capacity_ * 2);
        std::vector<OwnedBuffer> created;
        created.reserve(device_.frames_in_flight());
        for (std::uint32_t slot = 0; slot < device_.frames_in_flight(); ++slot) {
            created.emplace_back(device_,
                                 device_.create_buffer({.size = capacity * sizeof(SkinningJoint),
                                                        .usage = rhi::BufferUsage::StorageBuffer,
                                                        .memory = rhi::MemoryUsage::CpuToGpu}));
        }
        joint_buffers_ = std::move(created);
        joint_capacity_ = capacity;
    }
    const rhi::BufferHandle buffer = joint_buffers_[uploads_++ % joint_buffers_.size()].get();
    device_.upload_buffer_data(buffer, 0, joints_.data(), std::span(joints_).size_bytes());
    return buffer;
}

void SkinningFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures) {
    if (dispatches_.empty()) {
        return;
    }
    rg::PassDesc pass{.name = "Skinning", .kind = rg::PassKind::Compute};
    for (const Dispatch& dispatch : dispatches_) {
        for (const rhi::BufferHandle buffer : {dispatch.positions, dispatch.attributes}) {
            // Like the plants: the next frame's write waits for this frame's draws.
            textures.moved_vertices.push_back(graph.import_buffer(
                "moved vertices", {.buffer = buffer,
                                   .initial_state = rhi::ResourceState::VertexBufferRead,
                                   .final_state = rhi::ResourceState::VertexBufferRead}));
            pass.buffers.push_back(
                {.buffer = textures.moved_vertices.back(), .usage = rg::Usage::ComputeWrite});
        }
    }
    pass.execute = [this, joints = upload_joints()](rhi::CommandList& cmd) {
        const rhi::PipelineHandle pipeline = pipeline_.get();
        cmd.bind_pipeline(pipeline);
        for (const Dispatch& dispatch : dispatches_) {
            const auto whole = [](rhi::BufferHandle buffer) {
                return rhi::BufferRange{.buffer = buffer};
            };
            cmd.bind_group(pipeline, "pass",
                           {{"positions", whole(dispatch.mesh.position_buffer)},
                            {"attributes", whole(dispatch.mesh.attribute_buffer)},
                            {"weights", whole(dispatch.mesh.weight_buffer)},
                            {"joints", whole(joints)},
                            {"moved_positions", whole(dispatch.positions)},
                            {"moved_attributes", whole(dispatch.attributes)}});
            const gpu_layouts::SkinningPushConstants push{
                .vertex_count = dispatch.mesh.vertex_count, .first_joint = dispatch.first_joint};
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.dispatch(group_count(dispatch.mesh.vertex_count, gpu_layouts::kSkinningGroupSize),
                         1, 1);
        }
    };
    graph.add_pass(std::move(pass));
}

void read_moved_vertices(rg::PassDesc& pass, const FrameTextures& textures) {
    for (const rg::GraphBufferHandle buffer : textures.moved_vertices) {
        pass.buffers.push_back({.buffer = buffer, .usage = rg::Usage::VertexBuffer});
    }
}

} // namespace aurore::scene_renderer
