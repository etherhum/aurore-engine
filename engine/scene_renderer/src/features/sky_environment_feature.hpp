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
#include "cloud_feature.hpp"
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
// Clouds (ADR-0055) are drawn into the source cube, and while they move the environment is built
// again and again, with CloudQuality::sky_light_rest frames between two builds. The light then
// goes evenly from one to the next, in an environment of its own, so that no step shows.
//
// A clock (0055:T003) moves the sun in every frame. The environment is then built again when the
// sun or the moon has turned by kSkyLightTurn, and the light fades from one to the next in any sky.
// An hour that jumps, set in the editor or by Stop, shows its light at once, and so does another
// scene.
class SkyEnvironmentFeature {
public:
    // Not `enabled`: no frame is lit by a sky.
    SkyEnvironmentFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // A frame without a sky, which keeps the environment, and a fade under way, for a later one.
    void skip() noexcept {
        steps_ = {};
        lights_frame_ = false;
        new_light_ = false;
        opened_ = false;
        last_view_.reset();
    }
    // A frame with a sky, after its clouds: takes the finished rebuild, starts one when the sky
    // that `sky_view` holds (none before a frame wrote it) or the clouds are new, and chooses this
    // frame's steps. Clouds that the wind or the weather changes wait for the rest between two
    // builds; `edited` ones do not. Returns what lights the frame, inactive before the first build.
    // A build that could not be made is logged and not retried before the sun, the settings or the
    // clouds change.
    [[nodiscard]] EnvironmentRecord
    prepare(FrameView& frame, const std::optional<lighting::AtmosphereParams>& sky_view,
            const std::optional<SkyClouds>& clouds, bool edited);
    // Whether the frame prepared last shows the light of another hour or scene at once: what the
    // frames before it kept of the light is of no use then.
    [[nodiscard]] bool new_light() const noexcept {
        return new_light_;
    }
    // Whether nothing was tried yet, for want of a sky view.
    [[nodiscard]] bool waits_for_sky_view() const noexcept {
        return !attempted_.has_value();
    }
    // Whether what is kept belongs to another sky than `sky`.
    [[nodiscard]] bool outdated(const lighting::AtmosphereParams& sky) const noexcept;
    // Drops the environment: no frame is lit by it again.
    void forget() noexcept;
    // Builds again from the next sky view, the environment staying until then.
    void rebuild() noexcept;

    // This frame's steps, before the passes that light with the environment, and before the
    // atmosphere's, which replace the sky view the first step reads.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame, const AtmosphereFeature& atmosphere,
                    const CloudFeature& clouds);

    // The diffuse coefficients of the environment prepare returned.
    [[nodiscard]] rhi::BufferHandle diffuse() const noexcept {
        return lit().diffuse.buffer.get();
    }
    // The same without the clouds.
    [[nodiscard]] rhi::BufferHandle clear_diffuse() const noexcept {
        const Environment& built = environments_[lit_];
        return built.clouds.has_value() ? built.clear_diffuse.buffer.get()
                                        : built.diffuse.buffer.get();
    }

private:
    struct Coefficients {
        OwnedBuffer buffer;
        bool written = false;
    };
    struct Environment {
        PersistentImage specular;
        Coefficients diffuse;
        Coefficients clear_diffuse; // written by a build with clouds
        bool complete = false;
        lighting::AtmosphereParams sky{};
        std::optional<SkyClouds> clouds;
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
        render_graph::GraphBufferHandle clear_diffuse{};
    };

    [[nodiscard]] static bool has_clock(const Environment& environment) noexcept {
        return (environment.sky.flags & lighting::kAtmosphereFlagNight) != 0;
    }
    // Whether the light goes evenly to this environment, in shown_.
    [[nodiscard]] static bool fades(const Environment& environment) noexcept {
        return environment.clouds.has_value() || has_clock(environment);
    }
    // What lights the frames.
    [[nodiscard]] const Environment& lit() const noexcept {
        return fades_ ? shown_ : environments_[lit_];
    }
    // Ends a build that failed or that every step was recorded for, which then lights the frames.
    // Returns whether it replaced another environment.
    bool finish_build() noexcept;
    [[nodiscard]] bool create_resources(Environment& target);
    [[nodiscard]] bool create_light(Environment& target);
    void add_fade_pass(render_graph::RenderGraph& graph, const FrameTextures& textures,
                       const Target& built);
    // Whether what lights the frames is not, or soon will not be, made of `sky` and `clouds`.
    [[nodiscard]] bool build_wanted(const lighting::AtmosphereParams& sky,
                                    const std::optional<SkyClouds>& clouds,
                                    std::uint32_t rest) const noexcept;
    // This frame's steps of the build into `target`.
    void add_build_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                          const FrameView& frame, const Target& target,
                          const AtmosphereFeature& atmosphere, const CloudFeature& clouds);
    void add_source_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                           const FrameView& frame, const Target& target,
                           const AtmosphereFeature& atmosphere, const CloudFeature& clouds);
    void add_cloud_pass(render_graph::RenderGraph& graph, FrameTextures& textures,
                        const FrameView& frame, const Target& target,
                        const AtmosphereFeature& atmosphere, const CloudFeature& clouds);
    // The coefficients of mip `mip` of the source cube, read as `face_size` texels per side.
    void add_diffuse_pass(render_graph::RenderGraph& graph, const char* name, const Target& target,
                          render_graph::GraphBufferHandle destination,
                          Coefficients Environment::* coefficients, std::uint32_t mip);
    void add_prefilter_pass(render_graph::RenderGraph& graph, const Target& target,
                            std::uint32_t level, std::uint32_t first_face = 0,
                            std::uint32_t face_count = rhi::kCubeFaceCount);
    // Runs `work` unless an earlier pass of this build failed; a refused bind fails the build.
    void record(const std::function<void()>& work);

    rhi::Device& device_;
    OwnedPipeline brdf_pipeline_; // all seven invalid when not enabled
    OwnedPipeline sky_cube_pipeline_;
    OwnedPipeline cloud_pipeline_;
    OwnedPipeline downsample_pipeline_;
    OwnedPipeline prefilter_pipeline_;
    OwnedPipeline diffuse_pipeline_;
    OwnedPipeline fade_pipeline_;

    PersistentImage brdf_lookup_;
    PersistentImage source_; // kept from the first step to the last
    std::array<Environment, 2> environments_;
    std::size_t lit_ = 0;      // the last one built
    std::size_t building_ = 0; // the one being built: lit_ for a first build
    bool build_active_ = false;
    bool build_failed_ = false;
    // With clouds or a clock the frames are lit by shown_, which reaches environments_[lit_] in so
    // many frames.
    Environment shown_;
    bool fades_ = false;
    std::uint32_t fade_left_ = 0;  // counted as the pass is recorded
    std::uint32_t steps_done_ = 0; // advanced as the passes are recorded
    Steps steps_{};                // this frame's
    bool lights_frame_ = false;
    // The sky and the clouds of the last build started: a failed one is not retried for them.
    std::optional<lighting::AtmosphereParams> attempted_;
    std::optional<SkyClouds> attempted_clouds_;
    bool edited_ = false;                                 // since the last build started
    std::uint32_t rested_ = 0;                            // frames since the last build ended
    std::uint32_t interval_ = kSkyEnvironmentSteps;       // from the last build's end to this one's
    std::optional<lighting::AtmosphereParams> last_view_; // the last frame's sky view
    bool opened_ = false; // the last frame was the first of a scene, of Play or after an edit
    bool new_light_ = false;
    bool logs_build_ = true;
};

} // namespace aurore::scene_renderer
