#pragma once

#include <aurore/gpu_layouts/clouds.hpp>
#include <aurore/lighting/clouds.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>

#include "frame_view.hpp"
#include "owned.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The volumetric clouds (ADR-0055): a map of where they are and two noises, computed on the GPU for
// the first frame that has them, and each frame a half-resolution march that the post pass draws.
// They take their light from the sky, so a frame without one has none.
class CloudFeature {
public:
    // Not `enabled` (a preview renderer): no frame has clouds.
    CloudFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // Moves the clouds with the wind, and sets FrameStats::clouds_active when the frame has some.
    // The record is zero when it has none.
    [[nodiscard]] lighting::CloudParams prepare(FrameView& frame, const FrameInput& input);
    // After the scene pass, whose depth ends the rays.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures, FrameView& frame);

private:
    [[nodiscard]] bool ensure_images();
    [[nodiscard]] bool images_written() const noexcept {
        return shape_.written && detail_.written && map_.written;
    }
    void record_noise(rhi::CommandList& cmd, PersistentImage& image, std::uint32_t kind,
                      std::uint32_t size);
    void record_map(rhi::CommandList& cmd);
    void record_march(rhi::CommandList& cmd, FrameView& frame, rhi::ImageHandle scene_depth,
                      rhi::ImageHandle color, rhi::ImageHandle distance) const;

    rhi::Device& device_;
    OwnedPipeline noise_pipeline_; // these three are invalid when not enabled
    OwnedPipeline map_pipeline_;
    OwnedPipeline march_pipeline_;

    PersistentImage shape_;
    PersistentImage detail_;
    PersistentImage map_;
    bool creation_failed_ = false;          // reported once, not retried
    glm::vec2 coverage_{0.0F};              // this frame's
    std::optional<glm::vec2> map_coverage_; // what the map was made with

    glm::dvec3 drift_{0.0};
    std::optional<double> drift_time_; // the clock of the last frame, with clouds or without
};

} // namespace aurore::scene_renderer
