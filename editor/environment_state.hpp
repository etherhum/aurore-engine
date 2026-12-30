#pragma once

#include <aurore/core/asset_id.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/clouds.hpp>
#include <aurore/lighting/environment.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/exposure_logic.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "scene_assets.hpp"

namespace aurore::editor {

// What the editor knows about the scene's environment as the renderer will use it.
struct EnvironmentStatus {
    enum class State : std::uint8_t {
        None,   // the scene has no environment: the constant ambient term
        Ready,  // built and bound: the environment lights the scene
        Failed, // the asset does not resolve or build: the constant ambient term, `message` says
                // why
    };
    State state = State::None;
    std::string message; // the cause when Failed
};

// Ties the scene's environment (world::EnvironmentSettings, data only) to the GPU: resolves the
// asset, runs the compute build on assignment and on load, keeps the resulting EnvironmentMap and
// the shared BRDF lookup, and releases them when the environment is cleared or the owner goes
// (ADR-0023 sections 6 and 8, 0024:T004). An asset that cannot be resolved or built is reported by
// one warning and renders with the fallback; the scene still holds it, so a re-save keeps it.
//
// ImGui-free, main thread only. Call sync() once per frame before SceneRenderer::begin_frame and
// pass frame() as FrameInput::environment. Intensity and yaw are read from the scene at every
// frame (editing them never rebuilds anything); only a change of the asset rebuilds.
class EnvironmentState {
public:
    // `shader_directory` empty = the scene renderer's default.
    EnvironmentState(rhi::Device& device, editor::SceneAssets& assets,
                     std::filesystem::path shader_directory = {});
    ~EnvironmentState();

    EnvironmentState(const EnvironmentState&) = delete;
    EnvironmentState& operator=(const EnvironmentState&) = delete;

    // Reconciles the built environment with `scene.environment()`.
    void sync(const scene_io::Scene& scene);

    // The renderer input for this frame: the built map with the scene's intensity and yaw, or no
    // environment (a null map) when there is none or it did not build.
    [[nodiscard]] scene_renderer::EnvironmentFrame frame(const scene_io::Scene& scene) const;

    // A different scene was loaded: the next sync reports a failure again, once.
    void scene_replaced() noexcept;

    // Destroys the map (deferred by the device). The next sync rebuilds when the scene wants one.
    void release() noexcept;

    [[nodiscard]] const EnvironmentStatus& status() const noexcept {
        return status_;
    }

private:
    void fail(const core::AssetId& asset, std::string cause);

    rhi::Device& device_;
    editor::SceneAssets& assets_;
    std::filesystem::path shader_directory_;
    std::unique_ptr<scene_renderer::EnvironmentBuilder> builder_; // created on first use
    std::optional<lighting::EnvironmentMap> map_;
    core::AssetId built_asset_ = core::AssetId::null();
    core::AssetId failed_asset_ = core::AssetId::null();
    EnvironmentStatus status_;
};

// The exposure that follows the image, or nullopt for a fixed one.
[[nodiscard]] std::optional<scene_renderer::AdaptiveExposure>
adaptive_exposure_for(const world::ExposureSettings& exposure) noexcept;

// The renderer's atmosphere settings for the scene's computed sky (ADR-0033 sections 1 and 6,
// 0035:T002): the scene's `sky` entry, or none when the scene has no sky. Pass a pointer to the
// value as FrameInput::atmosphere.
[[nodiscard]] std::optional<lighting::AtmosphereSettings>
atmosphere_settings_for(const scene_io::Scene& scene) noexcept;

// What the scene has of clouds, fog, wind and particles at a moment: its own, or those of its
// weather, which replace them (ADR-0055 Decision 7, ADR-0056 Decision 7). A coverage of 0 is no
// clouds and a density of 0 no fog.
struct SceneAir {
    std::optional<world::CloudSettings> clouds;
    std::optional<world::FogSettings> fog;
    world::WindSettings wind;
    world::ParticleSettings particles;
};
// `play_seconds` is the time since Play started, which the weather's sequence follows; none
// outside Play, where the weather is its current state.
[[nodiscard]] SceneAir scene_air(const scene_io::Scene& scene,
                                 std::optional<double> play_seconds = {});

// The renderer's fog settings for the scene's volumetric height fog (ADR-0034 sections 3 and 7,
// 0036:T002): the air's fog member for member, or none. Pass a
// pointer to the value as FrameInput::fog.
[[nodiscard]] std::optional<lighting::FogSettings> fog_settings_for(const SceneAir& air) noexcept;

// The renderer's settings for the air's clouds (ADR-0055), which its wind moves, or none. Pass a
// pointer to the value as FrameInput::clouds.
[[nodiscard]] std::optional<lighting::CloudSettings>
cloud_settings_for(const SceneAir& air) noexcept;

// What floats in the air, which its wind moves (ADR-0056). Pass a pointer to the value as
// FrameInput::particles.
[[nodiscard]] scene_renderer::ParticleInput particle_input_for(const SceneAir& air) noexcept;

} // namespace aurore::editor
