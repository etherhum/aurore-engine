#pragma once

#include <aurore/lighting/atmosphere.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <optional>
#include <utility>

#include "frame_view.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The sky (ADR-0033 sections 1 and 3). The transmittance and multiple-scattering lookups depend on
// the settings' medium alone and are kept between frames. The sky view and the aerial-perspective
// volume are computed every frame from its camera and sun.
class AtmosphereFeature {
public:
    // Not `enabled`: no frame has a sky.
    AtmosphereFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // Whether `settings` give a sky: they are valid and the images exist. Creates the images the
    // first time they are needed, the sky view at `quality`'s size.
    [[nodiscard]] bool usable(const lighting::AtmosphereSettings* settings,
                              const SkyQuality& quality);
    // A sky view of `quality`'s size, for use_sky_view; none before the first sky. Throws
    // std::runtime_error, or what the device throws, when it cannot be created.
    [[nodiscard]] PersistentImage create_sky_view(const SkyQuality& quality) const;
    // Replaces the sky view, from the next frame on, by one that holds no sky yet.
    void use_sky_view(PersistentImage sky_view) noexcept {
        sky_view_ = std::move(sky_view);
        forget_sky_view();
    }
    // Takes the frame's sky, or none, and returns its record (zeroed without one).
    [[nodiscard]] lighting::AtmosphereParams
    prepare(FrameView& frame, const std::optional<lighting::AtmosphereParams>& sky);
    // The lookups when the medium changed, then the sky view and the aerial perspective. A pass
    // whose bind is refused is logged and records nothing. Without the lookups of this frame's
    // medium, the frame writes neither of the other two and the next frame with a sky retries.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures, FrameView& frame);

    // The images as resources of `graph`, once per graph, whoever uses them first.
    void import_sky_view(render_graph::RenderGraph& graph, FrameTextures& textures) const;
    void import_transmittance(render_graph::RenderGraph& graph, FrameTextures& textures) const;

    // The images, invalid before the first sky. Only a frame with a sky may read them.
    [[nodiscard]] rhi::ImageHandle transmittance() const noexcept {
        return transmittance_.handle();
    }
    [[nodiscard]] rhi::ImageHandle multi_scattering() const noexcept {
        return multi_scattering_.handle();
    }
    [[nodiscard]] rhi::ImageHandle sky_view() const noexcept {
        return sky_view_.handle();
    }
    [[nodiscard]] rhi::ImageHandle aerial_perspective() const noexcept {
        return aerial_perspective_.handle();
    }
    // The sky the sky view holds; none before a frame has written it.
    [[nodiscard]] const std::optional<lighting::AtmosphereParams>&
    sky_view_params() const noexcept {
        return sky_view_params_;
    }
    // Treats the sky view as holding no sky until a frame writes it again.
    void forget_sky_view() noexcept {
        sky_view_params_.reset();
    }

private:
    [[nodiscard]] PersistentImage create_image(std::uint32_t width, std::uint32_t height,
                                               std::uint32_t depth = 1,
                                               std::uint32_t layers = 1) const;
    void record_transmittance(rhi::CommandList& cmd, const FrameView& frame);
    void record_multi_scattering(rhi::CommandList& cmd, const FrameView& frame);
    void record_sky_view(rhi::CommandList& cmd, FrameView& frame);
    void record_aerial_perspective(rhi::CommandList& cmd, const FrameView& frame);

    rhi::Device& device_;
    OwnedPipeline transmittance_pipeline_; // all four invalid when not enabled
    OwnedPipeline multi_scattering_pipeline_;
    OwnedPipeline sky_view_pipeline_;
    OwnedPipeline aerial_perspective_pipeline_;

    PersistentImage transmittance_;
    PersistentImage multi_scattering_;
    PersistentImage sky_view_;           // one layer per source of light: the sun and the moon
    PersistentImage aerial_perspective_; // the camera froxel volume
    // The medium the lookups are for, and which of the two hold it.
    lighting::AtmosphereParams medium_{};
    bool transmittance_built_ = false;
    bool lookups_built_ = false;
    lighting::AtmosphereParams sky_{}; // this frame's
    std::optional<lighting::AtmosphereParams> sky_view_params_;
};

} // namespace aurore::scene_renderer
