#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "frame_view.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// Moves the vertices of the frame's skinned meshes in one compute pass before all others (ADR-0057
// Decision 4), into buffers in the layout of the stored streams, so no other pass knows of it. A
// frame without a skinned mesh has no such pass and keeps no such buffer.
class SkinningFeature {
public:
    SkinningFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders);

    // The frame's draws, those of a skinned mesh with its moved buffers. Valid until the next call,
    // and as long as `input.draws`. Before anything else that reads the draws.
    [[nodiscard]] std::span<const Draw> prepare(FrameStats& stats, const FrameInput& input);
    // Uploads the joints too: at most once per frame, inside the render_frame callback.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures);

private:
    struct Moved {
        OwnedBuffer positions; // invalid when it could not be created: not tried again
        OwnedBuffer attributes;
        std::uint32_t vertex_count = 0;
        bool used = false; // by this frame
    };
    struct Dispatch {
        SkinnedMesh mesh; // without its joints
        std::uint32_t first_joint = 0;
        rhi::BufferHandle positions{};
        rhi::BufferHandle attributes{};
    };
    [[nodiscard]] Moved create_moved(std::uint32_t vertex_count);
    // This frame's slice of the joints, written.
    [[nodiscard]] rhi::BufferHandle upload_joints();

    rhi::Device& device_;
    OwnedPipeline pipeline_;
    std::unordered_map<std::uint64_t, Moved> moved_;
    std::vector<OwnedBuffer> joint_buffers_; // one for each frame in flight
    std::size_t joint_capacity_ = 0;
    std::uint64_t uploads_ = 0;

    // This frame's.
    std::vector<Draw> draws_;
    std::vector<Dispatch> dispatches_;
    std::vector<SkinningJoint> joints_;
};

// Declares that `pass` draws the frame's meshes.
void read_moved_vertices(render_graph::PassDesc& pass, const FrameTextures& textures);

} // namespace aurore::scene_renderer
