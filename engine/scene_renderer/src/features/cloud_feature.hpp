#pragma once

#include <aurore/gpu_layouts/clouds.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/clouds.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>
#include <vector>

#include "frame_view.hpp"
#include "owned.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The clouds that a build of the sky's environment takes in.
struct SkyClouds {
    lighting::CloudParams params{};
    glm::vec2 map_coverage{0.0F}; // of the map they were read from
    glm::vec3 camera_position{0.0F};

    // Whether the wind or the camera's own way is all that is between them.
    [[nodiscard]] bool same_but_for_movement(const SkyClouds& other) const noexcept;
    [[nodiscard]] bool same_place(const SkyClouds& other) const noexcept;
};

// The volumetric clouds (ADR-0055): a map of where they are and two noises, computed on the GPU for
// the first frame that has them, and each frame a half-resolution march that is averaged with the
// frames before it and drawn by the post pass.
// They take their light from the sky, so a frame without one has none.
class CloudFeature {
public:
    // Not `enabled` (a preview renderer): no frame has clouds.
    CloudFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // The settings whose clouds the frame will have if the device can make their images, or null.
    [[nodiscard]] const lighting::CloudSettings* drawn(const FrameView& frame,
                                                       const FrameInput& input) const noexcept;
    // Moves the clouds with the wind, and sets FrameStats::clouds_active when the frame has some.
    // The record is zero when it has none. After the fog, whose volume ends at `volume_distance`.
    [[nodiscard]] lighting::CloudParams prepare(FrameView& frame, const FrameInput& input,
                                                float volume_distance);
    // Shows this frame's clouds alone, for a light that the frames before did not have.
    static void drop_history(FrameView& frame) noexcept {
        frame.stats.cloud_history_used = false;
    }
    // The record of the shadows that prepare()'s clouds cast, zero without any. Sets
    // FrameView::cloud_shadows once shadow_map() holds something.
    [[nodiscard]] lighting::CloudShadowParams prepare_shadow(FrameView& frame,
                                                             const FrameInput& input,
                                                             const lighting::AtmosphereParams& air);
    [[nodiscard]] rhi::ImageHandle shadow_map() const noexcept {
        return shadow_.handle();
    }
    // The clouds as this frame's light can take them in: what earlier frames made of them. None
    // without clouds.
    [[nodiscard]] std::optional<SkyClouds> sky_clouds(const FrameView& frame) const noexcept;
    // The images as resources of `graph`, once per graph, whoever uses them first.
    void import_images(render_graph::RenderGraph& graph, FrameTextures& textures) const;
    // What a pass that marches the clouds names in its own block.
    [[nodiscard]] std::vector<rhi::BindGroupResource> resources(const FrameView& frame) const;
    // The same for the thin clouds, which only the passes that see the whole sky draw.
    [[nodiscard]] rhi::BindGroupResource thin_resource(const FrameView& frame) const;
    // The images that hold the clouds and their shadows, before the fog reads them.
    void add_image_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                          const FrameView& frame);
    // After the scene pass, whose depth ends the rays.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures, FrameView& frame);

private:
    [[nodiscard]] bool ensure_images();
    [[nodiscard]] bool create_image(PersistentImage& image, std::uint32_t size,
                                    std::uint32_t depth);
    [[nodiscard]] bool ensure_thin_map();
    [[nodiscard]] bool images_written() const noexcept {
        return shape_.written && detail_.written && map_.written;
    }
    void record_noise(rhi::CommandList& cmd, PersistentImage& image, std::uint32_t kind,
                      std::uint32_t size);
    void record_map(rhi::CommandList& cmd);
    void record_thin_map(rhi::CommandList& cmd);
    void record_shadow(rhi::CommandList& cmd, const FrameView& frame, rhi::ImageHandle destination);
    void record_shadow_blur(rhi::CommandList& cmd, rhi::ImageHandle source);
    // This frame's march, on the graph's images.
    struct March {
        rhi::ImageHandle scene_depth;
        rhi::ImageHandle color;
        rhi::ImageHandle distance;
    };
    // The averaged clouds of one frame: their light and how far they are.
    struct History {
        PersistentImage color;
        PersistentImage distance;
        [[nodiscard]] bool written() const noexcept {
            return color.written && distance.written;
        }
    };
    [[nodiscard]] bool ensure_history(std::uint32_t width, std::uint32_t height);
    void record_march(rhi::CommandList& cmd, const FrameView& frame, const March& images);
    void record_history(rhi::CommandList& cmd, FrameView& frame, const March& images);

    rhi::Device& device_;
    OwnedPipeline noise_pipeline_; // these seven are invalid when not enabled
    OwnedPipeline map_pipeline_;
    OwnedPipeline thin_map_pipeline_;
    OwnedPipeline march_pipeline_;
    OwnedPipeline history_pipeline_;
    OwnedPipeline shadow_pipeline_;
    OwnedPipeline shadow_blur_pipeline_;

    PersistentImage shape_;
    PersistentImage detail_;
    PersistentImage map_;
    PersistentImage thin_map_;              // for the first frame with thin clouds
    bool thin_failed_ = false;              // reported once, not retried
    bool creation_failed_ = false;          // reported once, not retried
    lighting::CloudParams params_{};        // the last frame's that had clouds
    glm::vec2 coverage_{0.0F};              // this frame's
    std::optional<glm::vec2> map_coverage_; // what the map was made with

    PersistentImage shadow_;
    std::uint32_t shadow_size_ = 0; // of the image, or the size that failed
    bool shadow_wanted_ = false;    // in this frame
    bool shadow_marched_ = false;
    float planet_radius_ = 0.0F; // m
    float shadow_steps_ = 0.0F;  // the most of a ray through a layer

    glm::dvec3 drift_{0.0};
    std::optional<double> drift_time_; // the clock of the last frame, with clouds or without

    // The last frame's is history_[history_index_], and this one's the other.
    std::array<History, 2> history_;
    std::uint32_t history_index_ = 0;
    glm::uvec2 history_size_{0}; // of the images, or the size that failed
    bool history_failed_ = false;
    float last_near_end_ = 0.0F;                           // FrameView::near_clouds_end
    std::optional<lighting::CloudHistoryKey> history_key_; // the last frame's
    lighting::CloudHistoryKey key_{};                      // this one's
    lighting::FogViewRays history_rays_{};
    glm::dvec3 history_drift_{0.0}; // how far the wind has moved the clouds since
    std::uint64_t frame_index_ = 0;
    bool marched_ = false; // in this frame
};

} // namespace aurore::scene_renderer
