#pragma once

// Reusable scene renderer (ADR-0020, ADR-0044): lit meshes, clustered light culling, cascaded sun
// shadows, sky, fog, terrain, vegetation and grass. It builds a view's whole frame as passes of the
// caller's render graph. The caller owns the output colour and entity-id images. The renderer owns
// the instance buffers, the pipelines and everything its shaders read (ADR-0043 Decision 5): the
// frame's lights, clusters, shadow map, environment, atmosphere and fog through one parameter block
// (shaders/frame_block.slang), its materials, terrain and vegetation records through another
// (shaders/scene_block.slang).
//
// Per frame: begin_frame() (CPU only, before Device::render_frame), then inside the render_frame
// callback add_passes() on a graph that the same callback compiles and executes.

#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/gpu_layouts/material.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/clouds.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/lighting/night_sky.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/cover_logic.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/exposure_logic.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/skinning_logic.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

// The directory the module's shaders were compiled into at build time.
[[nodiscard]] std::filesystem::path default_shader_directory();

struct SceneRendererDesc {
    // Directory of a shader manifest (shader_system::ShaderLibrary); empty =
    // default_shader_directory().
    std::filesystem::path shader_directory;
    // Format of the caller's output, which the post pass writes; Undefined = the swapchain format.
    // The scene itself renders into the renderer's kHdrColorFormat and kDepthFormat targets.
    rhi::Format color_format = rhi::Format::Undefined;
    // Adds the R32G32_UINT entity-id auxiliary attachment (ADR-0017) to the lit pipelines.
    bool entity_id_output = false;
    // Initial instance-buffer capacity in draws; grows by recreation (deferred destruction).
    std::uint32_t instance_capacity = 1024;
    // Creates the clustered light-culling pipeline. False (a preview renderer, ADR-0022 section
    // 2) creates none: no frame culls lights, and the clusters stay empty, so no point light
    // reaches a draw.
    bool light_culling = true;
    // Creates the sun's shadow map (kCascadeCount layers of kShadowMapResolution squared). False (a
    // preview renderer) creates none, and no frame is shadowed.
    bool shadows = true;
    // Creates the environment background pipeline (ADR-0023 section 7, 0024:T005). False (a
    // preview renderer, ADR-0022 section 2) creates none: the preview never draws the environment.
    bool environment_background = false;
    // Creates the atmosphere pipelines: the lookups, the sky view and the aerial perspective
    // (ADR-0033 sections 1 and 3, 0035:T001a, T002 and T002a), the fog injection and integration
    // pipelines (ADR-0034 section 1, 0036:T002) and the clouds' (ADR-0055). False (a preview
    // renderer, ADR-0022 section 2) creates none: the preview has no sky, no fog, no clouds and no
    // particles (ADR-0056).
    bool atmosphere = true;
};

struct FrameInput {
    core::Camera camera; // camera.aspect must match render_width / render_height
    std::uint32_t render_width = 0;
    std::uint32_t render_height = 0;
    std::span<const lighting::LightData> lights;
    // The spots of `lights` that ask for a shadow, whatever `shadows_enabled` says (ADR-0058
    // Decision 6). At most kSpotShadowCount of those in view have one, the nearest.
    std::span<const SpotShadowRequest> spot_shadows{};
    std::span<const Draw> draws;
    // The meshes in a pose of their own that `draws` name (ADR-0057). Not retained past
    // begin_frame.
    std::span<const SkinnedMesh> skinned{};
    // The records every material_index of this frame selects from (materials::MaterialTable::
    // records()), copied by begin_frame: each must be below its size, at most
    // gpu_layouts::kMaxMaterials.
    std::span<const gpu_layouts::MaterialParams> materials;
    // The scene's terrain (ADR-0035, 0037:T002), drawn by the terrain pipelines with its LOD chosen
    // per chunk from this camera; null = none. Not retained past begin_frame. A terrain that is not
    // drawable (is_drawable(TerrainInput)) draws nothing.
    const TerrainInput* terrain = nullptr;
    // The scene's stored plants (ADR-0037 section 3, 0038:T003), culled on the GPU per view and
    // cascade and drawn indirectly; null = none. Not retained past begin_frame: the renderer keeps
    // its own buffer and rebuilds it only when VegetationInput::revision changes. An input that is
    // not drawable (vegetation_input_error) draws nothing, with one warning per revision.
    const VegetationInput* vegetation = nullptr;
    bool shadows_enabled = true;
    // The sun's shadow distance in meters (ADR-0036 section 3, 0037:T003d): the cascades cover
    // [near, min(far, shadow_distance)] and fade out over its last kShadowFadeFraction. A
    // non-finite or non-positive value is kDefaultShadowDistance.
    float shadow_distance = kDefaultShadowDistance;
    // The distance the post pass fogs the background (no surface) to (ADR-0036 section 4): 0 (the
    // default) is the camera's far plane, as before ADR-0036; the editor's orbit view, whose far
    // plane is now kilometers, passes the 100 m it had (background_fog_distance).
    float background_fog_distance = 0.0F;
    // False (a preview renderer, ADR-0022 section 2): the frame is never shadowed. Draws then rely
    // on kInstanceFlagPreviewRig lighting.
    bool upload_lights = true;
    // The frame's environment (ADR-0023 section 4), used when `upload_environment`: it replaces the
    // constant ambient term of the lit shader. The default (no environment) shades exactly as
    // before the skylight. Its images must stay alive until the frame is recorded.
    EnvironmentFrame environment{};
    // False (a preview renderer, ADR-0022 section 2 and ADR-0023 section 5): the frame has no
    // environment, sky, fog or vegetation.
    bool upload_environment = true;
    // The scene's manual exposure (ADR-0033 section 5): the lit and background shaders multiply
    // radiance by core::exposure_from_ev100(ev100) before the tone map (ExposureState). A
    // non-finite value is the default and a finite one is clamped to [core::kMinEv100,
    // core::kMaxEv100].
    float ev100 = core::kDefaultEv100;
    // The exposure follows the brightness of the image instead (ADR-0059 Decision 5): with the
    // speeds of the settings on the clock `time_seconds`, and at once in the first frames of a
    // scene, after `reset_fog_history` and after a jump of the hour or the camera. `ev100` is then
    // only what the first frame without a sun or moon is written in. A frame with
    // `upload_environment` false, a debug heatmap or a view without prepasses measures nothing.
    std::optional<AdaptiveExposure> adaptive_exposure{};
    // The scene's sky (ADR-0033 sections 1 and 6): null = no sky, which gives the shaders black
    // lookups and a zeroed record and records no atmosphere pass. Not retained past begin_frame. A
    // frame with `upload_environment` false has none. Invalid settings
    // (lighting::atmosphere_settings_error) count as no sky.
    const lighting::AtmosphereSettings* atmosphere = nullptr;
    // The moon and the stars of a sky with a clock (ADR-0059): null = neither, not retained past
    // begin_frame. They need a sky and a sun, whose light slot, shadows included, the moon takes at
    // night (couple_sun_to_atmosphere).
    const lighting::NightSky* night = nullptr;
    // The scene's volumetric height fog (ADR-0034 sections 1 to 4, 0036:T002): null = no fog,
    // which gives the shaders a black volume and a zeroed record and records no fog pass. Not
    // retained past begin_frame. A frame with `upload_environment` false has none, nor has a
    // renderer created without SceneRendererDesc::atmosphere. Invalid settings
    // (lighting::fog_settings_error) count as no fog.
    const lighting::FogSettings* fog = nullptr;
    // The scene's volumetric clouds (ADR-0055): null = none, not retained past begin_frame. They
    // need a sky (`atmosphere`). Invalid settings (lighting::cloud_settings_error) count as none.
    const lighting::CloudSettings* clouds = nullptr;
    // What floats in the air around the camera (ADR-0056): null = nothing, not retained past
    // begin_frame. The particles move by what `time_seconds` advances, at most kMaxParticleStep in
    // a frame, and are kept from frame to frame: only a new count of slots (set_quality) starts
    // them again. A frame with `upload_environment` false, a debug heatmap or a view without
    // prepasses has none.
    const ParticleInput* particles = nullptr;
    // Drop the temporal history of the fog (ADR-0034 section 5, 0036:T002a) and of the clouds
    // (ADR-0055) this frame: the caller sets it when the scene changed under the camera (a scene
    // load, Play start and Stop) and when the fog, the clouds or the weather were edited, never
    // for a weather that changes by itself. The renderer resets on its own for an exposure or size
    // change and a camera cut
    // (lighting::fog_history_usable, lighting::cloud_history_usable). The ground is then as wet as
    // the rain leaves it, without the time that this takes (cover_logic.hpp).
    bool reset_fog_history = false;
    // The clock of the wind (seconds, any origin). The noise of the fog and the clouds move by
    // their wind times what it advances between two frames. Non-finite counts as 0.
    double time_seconds = 0.0;
    // With a sky (0035:T002): draw it, with the sun disc, as the background of the view in place of
    // the environment's (ADR-0033 section 1). Only when the renderer was created with
    // SceneRendererDesc::environment_background; the sky still lights the frame when false.
    bool sky_background = true;
    bool debug_heatmap = false; // per-cluster light-count heatmap instead of lit colour
    // The map from above (ADR-0056 Decision 3) instead of the scene, as
    // shaders/cover_view.frag.slang draws it. Not in a view without prepasses.
    bool debug_cover = false;
};

struct FrameStats {
    // The meshes the camera's view draws, and those its frustum culling leaves out.
    std::uint32_t draws_submitted = 0;
    std::uint32_t draws_culled = 0;
    // The same for the shadow casters, summed over the cascades and the spots' maps; 0 without
    // shadows.
    std::uint32_t shadow_draws_submitted = 0;
    std::uint32_t shadow_draws_culled = 0;
    // The meshes that this frame moves by their joints (ADR-0057).
    std::uint32_t skinned_meshes = 0;
    // The stored plants this frame culls on the GPU (0 without vegetation), and whether
    // begin_frame rebuilt and uploaded the vegetation buffer (0038:T003).
    std::uint32_t vegetation_instances = 0;
    bool vegetation_uploaded = false;
    // The grass cells this frame generates (0 without grass) and whether begin_frame rebuilt and
    // uploaded the grass buffer (0038:T003b).
    std::uint32_t grass_cells = 0;
    bool grass_uploaded = false;
    // Cascades the grass cast its shadows into this frame (0038:T005b).
    std::uint32_t grass_shadow_cascades = 0;
    // Draws left out: no attribute stream / invalid buffers / zero indices (ADR-0020 section 3).
    std::uint32_t draws_skipped = 0;
    bool has_sun = false;
    bool moon_is_key = false; // the moon has the sun's light slot
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_punctual = 0; // point lights and spots past the 63 beside the sun
    // Some cluster is reached by more lights than it lists, so some are missing there.
    bool clusters_overflow = false;
    bool shadows_active = false;
    std::uint32_t spot_shadows = 0;       // the spots that have a shadow map
    std::uint32_t spot_shadows_drawn = 0; // those whose map this frame draws again
    // True when this frame bound a usable environment (false when none was supplied or the frame
    // does not upload the environment).
    bool environment_active = false;
    // True when the scene pass will first draw a background: the environment's, or with a sky the
    // sky's (drawn only when this frame recorded its sky view: one that did not, such as a view
    // without prepasses, draws no sky rather than a stale one).
    bool background_active = false;
    // True when this frame bound the atmosphere lookups and a non-zero record.
    bool atmosphere_active = false;
    // True when this frame's settings changed the medium, so the frame records the transmittance
    // and multiple-scattering passes.
    bool atmosphere_rebuild = false;
    // With a sky: the atmosphere's transmittance toward the sun, or the moon at night, from the
    // camera, by which that light was attenuated this frame (couple_sun_to_atmosphere); zero
    // without a sky or a sun.
    core::Vec3 sun_transmittance{0.0F};
    // True when this frame's lit draws apply the aerial-perspective volume (ADR-0033 section 3):
    // a frame with a sky whose volume an earlier frame has written, so the very first frame with a
    // sky draws no haze. A frame that records the volume rewrites it before the scene pass; one
    // that does not applies the volume as last written.
    bool aerial_perspective_active = false;
    // True when this frame is lit by the sky's environment (ADR-0033 section 4, 0035:T002b): a
    // frame with a sky once its graph, or an earlier one, builds it from the sky view of a frame
    // before. A frame with a sky but
    // no built sky environment yet (the first one) has the constant ambient term; the image
    // environment of FrameInput::environment never lights a frame with a sky.
    bool sky_environment_active = false;
    // True in the first frame lit by a new sky environment. After the first one, a build takes
    // several frames (ADR-0044 Decision 7), so it comes a few frames after the sun or the settings
    // changed.
    bool sky_environment_rebuilt = false;
    // True when this frame has a fog (FrameInput::fog usable): the post pass applies
    // the fog, from the integrated volume once it is bound and this frame wrote it,
    // analytically along the whole ray before that.
    bool fog_active = false;
    // True when the integrated fog volume of this frame's size was bound at begin_frame (a frame
    // has written it before); the post pass samples it if this frame writes it again.
    bool fog_volume_bound = false;
    // This frame recorded the fog injection and integration passes, for the fog or for clouds near
    // the camera (ADR-0055).
    bool fog_volume_recorded = false;
    // True when this frame's injection blends the previous fog frame's history (0036:T002a,
    // lighting::fog_history_usable), false on a reset.
    bool fog_history_used = false;
    // This frame's slice jitter (lighting::fog_frame_jitter) when the fog is active.
    float fog_jitter = 0.0F;
    // This frame has clouds: usable FrameInput::clouds under a sky.
    bool clouds_active = false;
    // This frame measures its image for the exposure of the next one.
    bool exposure_adapts = false;
    // This frame marched them, so the post pass draws them.
    bool clouds_recorded = false;
    // This frame completed them with the last one's (ADR-0055).
    bool cloud_history_used = false;
    // The particles this frame moves and, where the camera sees them, draws (ADR-0056).
    std::uint32_t particles = 0;
    // The leaves it has slots for around the camera, in the air and on the ground.
    std::uint32_t leaves = 0;
    bool leaves_spread = false; // they all start anew
    // This frame has the map from above (ADR-0056 Decision 3), and draws it again.
    bool cover_active = false;
    bool cover_drawn = false;
    std::uint32_t instance_capacity = 0;
    // The terrain's chunks (0037:T002): drawn by the camera's view (each at one level), left out of
    // it by frustum culling, and drawn into the shadow cascades and the spots' maps (summed).
    std::uint32_t terrain_chunks_drawn = 0;
    std::uint32_t terrain_chunks_culled = 0;
    std::uint32_t terrain_shadow_chunks = 0;
};

// The map from above (cover_logic.hpp), a D32_SFLOAT image in ShaderReadOnly.
struct CoverMap {
    rhi::ImageHandle image;
    CoverParams params{};
};

// The near-black behind a scene without a sky, in the editor and the samples.
inline constexpr std::array<float, 3> kDefaultClearColor{0.02F, 0.02F, 0.03F};

// One view's part of a render graph.
struct ViewDesc {
    // The output, of SceneRendererDesc::color_format and the output size. The post pass writes
    // every pixel.
    render_graph::GraphImageHandle color{};
    // The output size; 0 is the frame's render size. Only an upscaling pass, which does not exist
    // yet, could make them differ (ADR-0044 Decision 6).
    std::uint32_t output_width = 0;
    std::uint32_t output_height = 0;
    // The R32G32_UINT entity-id target of the render size (required when
    // SceneRendererDesc::entity_id_output, ignored otherwise), cleared to entity_id_clear.
    render_graph::GraphImageHandle entity_id{};
    std::array<std::uint32_t, 4> entity_id_clear{};
    // The linear colour behind the scene. It is display-referred, so the post pass writes it to the
    // output unchanged, exactly as a clear of the output would.
    std::array<float, 3> clear_color = kDefaultClearColor;
    // False leaves out everything before the scene pass: vegetation and grass, the sky's lookups,
    // shadows, light culling and fog. The editor's unlit view wants none of it.
    bool prepasses = true;
};

// The feature modules and what they share (src/features/, ADR-0044 Decision 3).
struct FrameView;
class ShadowFeature;
class SpotShadowFeature;
class SkinningFeature;
class LightCullingFeature;
class AtmosphereFeature;
class SkyEnvironmentFeature;
class ExposureFeature;
class FogFeature;
class CloudFeature;
class TerrainFeature;
class VegetationFeature;
class GrassFeature;
class ParticleFeature;
class CoverFeature;
class SceneOpaqueFeature;
class PostFeature;

class SceneRenderer {
public:
    // The targets of the scene pass, transient resources of the graph (ADR-0034 section 2): linear
    // pre-exposed radiance with the pixel kind in alpha, and a depth the post pass samples.
    static constexpr rhi::Format kHdrColorFormat = rhi::Format::R16G16B16A16_SFLOAT;
    static constexpr rhi::Format kDepthFormat = rhi::Format::D32_SFLOAT;

    // Creates the pipelines and instance buffers; on failure everything already created is
    // destroyed and the exception propagates.
    SceneRenderer(rhi::Device& device, const SceneRendererDesc& desc);
    // Destroys the renderer's GPU resources (deferred by the device while frames are in flight).
    ~SceneRenderer();

    SceneRenderer(const SceneRenderer&) = delete;
    SceneRenderer& operator=(const SceneRenderer&) = delete;
    SceneRenderer(SceneRenderer&&) = delete;
    SceneRenderer& operator=(SceneRenderer&&) = delete;

    // CPU stage of a frame; call before Device::render_frame. Copies what it needs from `input`
    // (nothing is retained by reference), builds the light array and fits the cascades; the first
    // pass recorded writes them where this frame's shaders read them.
    void begin_frame(const FrameInput& input);

    // Changes the quality from the next begin_frame on; call it between frames, not inside
    // render_frame. A new renderer has the default profile, High. Everything the profile sizes is
    // created before anything is replaced: a device that refuses a resource, or a memory budget too
    // small for a larger profile, leaves the previous one in place and returns why. nullopt on
    // success.
    [[nodiscard]] std::optional<std::string> set_quality(const QualityProfile& quality);
    [[nodiscard]] const QualityProfile& quality() const noexcept;

    // Adds the frame's passes to `graph`, in this order: the sky environment's build steps,
    // vegetation culling, grass generation, the atmosphere's lookups, sky view and aerial
    // perspective, the shadow cascades, the spots' shadow maps, light culling, the fog, the scene
    // into transient HDR and depth targets, the clouds, the particles, the measuring of an exposure
    // that adapts, and the post pass that
    // resolves the clouds, the fog, the aerial perspective, the particles and ACES into
    // `view.color`. Only what the frame needs is added; a zero render size adds no scene and no
    // post pass. The graph places every barrier.
    //
    // Call inside the render_frame callback, after begin_frame and at most once per frame; compile
    // and execute the graph in the same callback. Throws std::invalid_argument, adding nothing,
    // when the renderer writes entity ids and `view.entity_id` is invalid, or when the output size
    // is not the render size.
    void add_passes(render_graph::RenderGraph& graph, const ViewDesc& view);

    // This frame's value of the `frame` parameter block (shaders/frame_block.slang), for a caller's
    // own pass that reads the frame's lighting: cmd.bind_group(pipeline, "frame", frame_block()).
    // Call inside the render_frame callback, after begin_frame; the span holds until the next
    // begin_frame. A lookup the frame has a sky for but has not written yet must not be sampled.
    [[nodiscard]] std::span<const rhi::BindGroupResource> frame_block();
    // The same for its `scene` parameter block (shaders/scene_block.slang).
    [[nodiscard]] std::span<const rhi::BindGroupResource> scene_block();

    // This frame's map from above, for a pass that reads it with shaders/cover.slang after the
    // frame's own; no image, and only the wetness in the record, when the frame has none.
    [[nodiscard]] CoverMap cover_map() const noexcept;

    [[nodiscard]] const FrameStats& frame_stats() const noexcept;
    // The keys of the spots that asked for a shadow in this frame and light something in view, but
    // have none (FrameInput::spot_shadows), the nearest first. Until the next begin_frame.
    [[nodiscard]] std::span<const std::uint64_t> spots_without_shadow() const noexcept;

private:
    void create_resources(const SceneRendererDesc& desc);
    void destroy_resources() noexcept;
    void create_instance_buffers(std::uint32_t capacity);
    // The resources of the frame block that live as long as the renderer.
    void create_frame_resources();
    // Writes this frame's instances and records into the current slot's buffers. Runs inside the
    // render_frame callback (the slot's previous user has finished by then), once per frame:
    // add_passes and the two block accessors call it first.
    void ensure_frame_uploaded();
    // Its records: writes slice `slot` and points the frame block at it.
    void upload_frame_records(std::size_t slot);

    bool entity_id_output_ = false;

    rhi::Device& device_;
    // This frame as the modules read it: begin_frame writes it, and add_passes adds the rest.
    std::unique_ptr<FrameView> frame_;
    std::unique_ptr<SkinningFeature> skinning_feature_;
    std::unique_ptr<ShadowFeature> shadow_feature_;
    std::unique_ptr<SpotShadowFeature> spot_shadow_feature_;
    std::unique_ptr<LightCullingFeature> light_culling_feature_;
    std::unique_ptr<AtmosphereFeature> atmosphere_feature_;
    std::unique_ptr<SkyEnvironmentFeature> sky_environment_feature_;
    std::unique_ptr<FogFeature> fog_feature_;
    std::unique_ptr<CloudFeature> cloud_feature_;
    std::unique_ptr<TerrainFeature> terrain_feature_;
    std::unique_ptr<VegetationFeature> vegetation_feature_;
    std::unique_ptr<GrassFeature> grass_feature_;
    std::unique_ptr<SceneOpaqueFeature> scene_feature_;
    std::unique_ptr<ParticleFeature> particle_feature_;
    std::unique_ptr<CoverFeature> cover_feature_;
    std::unique_ptr<ExposureFeature> exposure_feature_;
    std::unique_ptr<PostFeature> post_feature_;

    bool sky_last_frame_ = false; // the previous scene frame had a sky

    std::vector<rhi::BufferHandle> instance_buffers_;
    std::uint32_t instance_capacity_ = 0;
    std::uint64_t uploaded_frames_ = 0;

    // The `frame` and `scene` parameter blocks (shaders/frame_block.slang, scene_block.slang,
    // ADR-0043 Decision 5). The records the CPU writes share one storage buffer with a slice per
    // frame in flight, like the instances: a slice is rewritten only once the frame that read it
    // has finished. A frame without an environment, a sky or a fog volume names the black images.
    struct FrameRecordOffsets { // of each record in a slice; the lights and materials vary in use
        std::size_t cascades = 0;
        std::size_t spot_shadows = 0;
        std::size_t environment = 0;
        std::size_t atmosphere = 0;
        std::size_t fog = 0;
        std::size_t clouds = 0;
        std::size_t cloud_shadow = 0;
        std::size_t terrain = 0;
        std::size_t vegetation = 0;
        std::size_t particles = 0;
        std::size_t cover = 0;
        std::size_t exposure = 0;
        std::size_t exposure_params = 0;
        std::size_t lights = 0;
        std::size_t materials = 0;
        std::size_t leaves = 0;
        std::size_t leaf_crowns = 0;
        std::size_t stride = 0; // bytes of one slice
    };
    rhi::BufferHandle frame_records_{};
    FrameRecordOffsets record_offsets_;
    std::vector<std::byte> frame_record_bytes_; // the slice being written
    rhi::ImageHandle black_cube_{};
    rhi::ImageHandle black_image_{};
    rhi::ImageHandle black_volume_{};
    std::vector<rhi::BindGroupResource> frame_block_;
    std::vector<rhi::BindGroupResource> scene_block_;
    // What begin_frame chose for the two blocks, with frame_.
    EnvironmentRecord environment_record_;
    bool sky_diffuse_ = false; // the diffuse coefficients are sky_diffuse_buffer_'s
    lighting::AtmosphereParams atmosphere_record_{};
    lighting::FogParams fog_record_{};
    lighting::CloudParams cloud_record_{};
    lighting::CloudShadowParams cloud_shadow_record_{};
    TerrainParams terrain_record_{};
    ParticleParams particle_record_{};
    std::vector<gpu_layouts::MaterialParams> materials_;

    bool frame_uploaded_ = true;
};

} // namespace aurore::scene_renderer
