#pragma once

#include <aurore/lighting/clouds.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <optional>

#include "frame_view.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The volumetric fog (ADR-0034 sections 1, 4 and 5) at the quality's tiles and slices: the
// injection (the height fog's medium, the sun shadowed by one comparison sample of the shadow map,
// the point lights and spots of the clusters, the spots by theirs, the sky's ambient), blended with
// the previous fog frame's, then the front-to-back integration into the volume the post pass
// samples.
class FogFeature {
public:
    // The volumes of one size, in froxels: two injected (scattering, extinction) ones used in turn,
    // this frame's and, as its history, the previous fog frame's, and the integrated one.
    struct Volumes {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        std::uint32_t slices = 0;
        std::array<PersistentImage, 2> injected{};
        PersistentImage integrated{};
    };

    // Not `enabled`: no frame has fog.
    FogFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // Takes the frame's fog, if any, and returns its record (zeroed without fog). `clouds` near the
    // camera, or null, go into the same volume (ADR-0055), with an empty fog if there is none:
    // FrameView::near_clouds. Creates the
    // volumes at the first fog frame and again when the render size changes. A size whose creation
    // fails is logged once and not retried until the size changes (KI-0021); its frames keep the
    // record, with which the post pass applies the analytic fog.
    [[nodiscard]] lighting::FogParams prepare(FrameView& frame, const FrameInput& input,
                                              const lighting::CloudSettings* clouds);
    // Once the frame's light is known: whether an environment lights the frame's fog, and whether
    // it is of another hour or scene than the last frame's. A history that was lit otherwise would
    // keep its light for a second and a half (KI-0034), so it is dropped.
    void set_light(FrameView& frame, bool environment, bool new_light) noexcept;
    // The volumes of a render size at `quality`, for use_volumes; none while the feature has none,
    // which the next fog frame then creates. Throws std::runtime_error, or what the device throws,
    // when they cannot be created.
    [[nodiscard]] Volumes create_volumes(const FogQuality& quality, std::uint32_t render_width,
                                         std::uint32_t render_height) const;
    // Replaces the volumes, from the next frame on; the fog's history restarts.
    void use_volumes(Volumes volumes) noexcept;
    // After the shadow map and the light culling, which the injection reads. A pass whose bind is
    // refused is logged and records nothing.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures, FrameView& frame);

    // The integrated (in-scattering, transmittance) volume; FrameStats::fog_volume_bound says
    // whether this frame may name it.
    [[nodiscard]] rhi::ImageHandle volume() const noexcept {
        return volumes_.integrated.handle();
    }

private:
    // A volume the device refuses leaves the result without any.
    [[nodiscard]] Volumes create(std::uint32_t width, std::uint32_t height,
                                 std::uint32_t slices) const;
    [[nodiscard]] bool ensure_volumes(std::uint32_t width, std::uint32_t height,
                                      std::uint32_t slices);
    // What the injection reads besides the frame block; black images without clouds.
    struct InjectionInputs {
        bool point_lights = false;
        bool spot_shadows = false;
        bool clouds = false;
        rhi::ImageHandle cloud_map;
        rhi::ImageHandle cloud_shape;
        rhi::ImageHandle cloud_detail;
    };
    void record_injection(rhi::CommandList& cmd, const FrameView& frame,
                          const InjectionInputs& inputs);
    void record_integration(rhi::CommandList& cmd, FrameView& frame);

    rhi::Device& device_;
    // All invalid when not enabled. The injection: without and with the spots' shadows.
    std::array<OwnedPipeline, 2> inject_pipelines_;
    OwnedPipeline integrate_pipeline_;

    Volumes volumes_;
    bool creation_failed_ = false; // the volumes of this size were refused

    // The temporal history (0036:T002a): the injected volume the last fog frame wrote, what it
    // depended on and its camera's view rays.
    std::uint32_t history_index_ = 0;
    std::optional<lighting::FogHistoryKey> history_key_;
    lighting::FogViewRays history_rays_{};
    std::uint64_t frame_index_ = 0;
    // This frame's.
    lighting::FogHistoryKey key_{};
    glm::dvec3 noise_drift_{0.0};      // lattice units
    std::optional<double> drift_time_; // the clock of the last frame, with fog or without
    float history_distance_ = 0.0F;    // the end of the volume that is the history
    float distance_ = 0.0F;            // this frame's
    bool environment_ = false;         // this frame's fog is lit by an environment
    bool history_environment_ = false; // and that of the history
    bool injected_this_frame_ = false;
};

} // namespace aurore::scene_renderer
