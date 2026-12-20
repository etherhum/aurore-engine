#pragma once

#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

#include "atmosphere_feature.hpp"
#include "frame_view.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The source cube a sky environment is filtered from: its face size, and the face size of the
// level the diffuse projection reads (mip 2 of the chain).
inline constexpr std::uint32_t kSkyEnvironmentSourceFaceSize = 128;
inline constexpr std::uint32_t kSkyEnvironmentDiffuseMip = 2;
inline constexpr std::uint32_t kSkyEnvironmentDiffuseFaceSize =
    kSkyEnvironmentSourceFaceSize >> kSkyEnvironmentDiffuseMip;

// A rebuild's steps, one per frame. The first one takes the sky view: the source cube with its
// chain, the diffuse coefficients and the mirror level. The others prefilter about as many samples
// each: level 1 two faces at a time, then every smaller level.
inline constexpr std::uint32_t kSkyEnvironmentSteps = 5;

// The computed sky as the environment that lights the scene (ADR-0033 section 4, ADR-0044
// Decision 7), filtered by compute passes of the frame's graph from the sky view an earlier frame
// wrote. The first one takes a single frame, which it already lights. When the sun or the settings
// change, the next one is built beside it over kSkyEnvironmentSteps frames and replaces it when
// complete, so the light follows a moving sun a few frames late and no frame pays for all of it.
class SkyEnvironmentFeature {
public:
    // Not `enabled`: no frame is lit by a sky.
    SkyEnvironmentFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // A frame without a sky, which keeps the environment for a later one.
    void skip() noexcept {
        steps_ = {};
        lights_frame_ = false;
    }
    // A frame with a sky: takes the finished rebuild, starts one when the sky that `sky_view` holds
    // (none before a frame wrote it) is new, and chooses this frame's steps. Returns what lights
    // the frame, inactive before the first build. A build that could not be made is logged and not
    // retried before the sun or the settings change.
    [[nodiscard]] EnvironmentRecord
    prepare(FrameStats& stats, const std::optional<lighting::AtmosphereParams>& sky_view);
    // Whether what is kept belongs to another sky than `sky`.
    [[nodiscard]] bool outdated(const lighting::AtmosphereParams& sky) const noexcept;
    // Drops the environment: no frame is lit by it again.
    void forget() noexcept;
    // Builds again from the next sky view, the environment staying until then.
    void rebuild() noexcept;

    // This frame's steps, before the passes that light with the environment, and before the
    // atmosphere's, which replace the sky view the first step reads.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const AtmosphereFeature& atmosphere);

    // The diffuse coefficients of the environment prepare returned.
    [[nodiscard]] rhi::BufferHandle diffuse() const noexcept {
        return environments_[lit_].diffuse.get();
    }

private:
    struct Environment {
        PersistentImage specular;
        OwnedBuffer diffuse;
        bool diffuse_written = false;
        bool complete = false;
        lighting::AtmosphereParams sky{};
    };
    struct Steps {
        std::uint32_t first = 0;
        std::uint32_t end = 0;
    };
    // The graph's handles of the environment being built.
    struct Target {
        render_graph::GraphImageHandle source{};
        render_graph::GraphImageHandle specular{};
        render_graph::GraphBufferHandle diffuse{};
    };

    // Ends a build that failed or that every step was recorded for, which then lights the frames.
    // Returns whether it replaced another environment.
    bool finish_build() noexcept;
    [[nodiscard]] bool create_resources(Environment& target);
    void add_source_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                           const Target& target, const AtmosphereFeature& atmosphere);
    void add_prefilter_pass(render_graph::RenderGraph& graph, const Target& target,
                            std::uint32_t level, std::uint32_t first_face = 0,
                            std::uint32_t face_count = rhi::kCubeFaceCount);
    // Runs `work` unless an earlier pass of this build failed; a refused bind fails the build.
    void record(const std::function<void()>& work);

    rhi::Device& device_;
    OwnedPipeline brdf_pipeline_; // all five invalid when not enabled
    OwnedPipeline sky_cube_pipeline_;
    OwnedPipeline downsample_pipeline_;
    OwnedPipeline prefilter_pipeline_;
    OwnedPipeline diffuse_pipeline_;

    PersistentImage brdf_lookup_;
    PersistentImage source_; // kept from the first step to the last
    std::array<Environment, 2> environments_;
    std::size_t lit_ = 0;      // the one frames are lit with
    std::size_t building_ = 0; // the one being built: lit_ for a first build
    bool build_active_ = false;
    bool build_failed_ = false;
    std::uint32_t steps_done_ = 0; // advanced as the passes are recorded
    Steps steps_{};                // this frame's
    bool lights_frame_ = false;
    // The sky of the last build started: a failed one is not retried for it.
    std::optional<lighting::AtmosphereParams> attempted_;
};

} // namespace aurore::scene_renderer
