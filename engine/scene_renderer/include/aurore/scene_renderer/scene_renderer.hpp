#pragma once

// Reusable scene renderer (ADR-0020, 0021:T001a): lit mesh pipelines, clustered light culling and
// 4-cascade directional shadows extracted from samples/lighting_demo. Pass-granular recording:
// the caller owns its output colour and entity-id images and their transitions and decides how
// the passes are scheduled; the renderer owns the instance buffers, the pipelines, its HDR colour
// and depth targets (ADR-0034 section 2, 0036:T001) with their transitions, and everything its
// shaders read (ADR-0043 Decision 5): the frame's lights, clusters, shadow map, environment,
// atmosphere and fog through one parameter block (shaders/frame_block.slang), its materials,
// terrain and vegetation records through another (shaders/scene_block.slang). On the direct path it
// also owns the shadow map's synchronization.
//
// Per frame: begin_frame() (CPU only, before Device::render_frame), then inside the render_frame
// callback either the individual record_* calls (the render-graph path samples use; the graph
// owns the shadow-map transitions) or record_prepasses() (the direct path the editor uses; the
// renderer owns them), then record_scene() (the scene into the renderer's HDR target, outside any
// rendering scope), then draw_post() inside a rendering scope the caller began on its output.

#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/gpu_layouts/material.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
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
    // Format of the caller's output, which draw_post writes; Undefined = the swapchain format. The
    // scene itself renders into the renderer's kHdrColorFormat and kDepthFormat targets.
    rhi::Format color_format = rhi::Format::Undefined;
    // Adds the R32G32_UINT entity-id auxiliary attachment (ADR-0017) to the lit pipelines.
    bool entity_id_output = false;
    // Initial instance-buffer capacity in draws; grows by recreation (deferred destruction).
    std::uint32_t instance_capacity = 1024;
    // Creates the clustered light-culling pipeline. False (a preview renderer, ADR-0022 section
    // 2) creates none: record_light_culling and record_prepasses then never dispatch, and the
    // clusters stay empty, so no point light reaches a draw.
    bool light_culling = true;
    // Creates the sun's shadow map (kCascadeCount layers of kShadowMapResolution squared). False (a
    // preview renderer) creates none, and no frame is shadowed.
    bool shadows = true;
    // Creates the environment background pipeline (ADR-0023 section 7, 0024:T005). False (a
    // preview renderer, ADR-0022 section 2) creates none: the preview never draws the environment.
    bool environment_background = false;
    // Creates the atmosphere pipelines: the lookups, the sky view and the aerial perspective
    // (ADR-0033 sections 1 and 3, 0035:T001a, T002 and T002a), and the fog injection and
    // integration pipelines (ADR-0034 section 1, 0036:T002). False (a preview renderer, ADR-0022
    // section 2) creates none: the preview has no sky and no fog.
    bool atmosphere = true;
};

struct FrameInput {
    core::Camera camera; // camera.aspect must match render_width / render_height
    std::uint32_t render_width = 0;
    std::uint32_t render_height = 0;
    std::span<const lighting::LightData> lights;
    std::span<const Draw> draws;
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
    // radiance by core::exposure_from_ev100(ev100) before the tone map. It is part of the
    // environment record (EnvironmentParams::ev100_offset); a non-finite value is the default and a
    // finite one is clamped to [core::kMinEv100, core::kMaxEv100].
    float ev100 = core::kDefaultEv100;
    // The scene's sky (ADR-0033 sections 1 and 6): null = no sky, which gives the shaders black
    // lookups and a zeroed record and records no atmosphere pass. Not retained past begin_frame. A
    // frame with `upload_environment` false has none. Invalid settings
    // (lighting::atmosphere_settings_error) count as no sky.
    const lighting::AtmosphereSettings* atmosphere = nullptr;
    // The scene's volumetric height fog (ADR-0034 sections 1 to 4, 0036:T002): null = no fog,
    // which gives the shaders a black volume and a zeroed record and records no fog pass. Not
    // retained past begin_frame. A frame with `upload_environment` false has none, nor has a
    // renderer created without SceneRendererDesc::atmosphere. Invalid settings
    // (lighting::fog_settings_error) count as no fog.
    const lighting::FogSettings* fog = nullptr;
    // Drop the fog's temporal history this frame (ADR-0034 section 5, 0036:T002a): the caller sets
    // it when the scene changed under the camera (a scene load, Play start and Stop). The renderer
    // resets on its own for a settings, exposure or size change and a camera cut
    // (lighting::fog_history_usable).
    bool reset_fog_history = false;
    // The clock of the fog's animated noise (seconds, any origin; 0036:T002a): its drift is
    // wind * time_seconds (lighting::fog_noise_offset). Non-finite counts as 0.
    double time_seconds = 0.0;
    // With a sky (0035:T002): draw it, with the sun disc, as the background of the view in place of
    // the environment's (ADR-0033 section 1). Only when the renderer was created with
    // SceneRendererDesc::environment_background; the sky still lights the frame when false.
    bool sky_background = true;
    bool debug_heatmap = false; // per-cluster light-count heatmap instead of lit colour
};

struct FrameStats {
    std::uint32_t draws_submitted = 0;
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
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_point = 0;
    bool shadows_active = false;
    // True when this frame bound a usable environment (false when none was supplied or the frame
    // does not upload the environment).
    bool environment_active = false;
    // True when record_scene() will first draw a background: the environment's, or with a sky the
    // sky's (drawn only when this frame recorded the sky view, record_sky_view: a frame that did
    // not, such as a render-graph caller that never calls it, draws no sky rather than a stale
    // one).
    bool background_active = false;
    // True when this frame bound the atmosphere lookups and a non-zero record.
    bool atmosphere_active = false;
    // True when this frame's settings changed the medium, so the frame records the transmittance
    // and multiple-scattering passes (record_atmosphere_lookups).
    bool atmosphere_rebuild = false;
    // With a sky: the atmosphere's transmittance toward the sun from the camera, by which the sun
    // light was attenuated this frame (couple_sun_to_atmosphere); zero without a sky or a sun.
    core::Vec3 sun_transmittance{0.0F};
    // True when this frame's lit draws apply the aerial-perspective volume (ADR-0033 section 3):
    // a frame with a sky whose volume an earlier frame has written (record_aerial_perspective), so
    // the very first frame with a sky draws no haze. A frame that records the volume rewrites it
    // before record_scene(); one that does not applies the volume as last written.
    bool aerial_perspective_active = false;
    // True when this frame is lit by the sky's environment (ADR-0033 section 4, 0035:T002b): a
    // frame with a sky once an earlier frame's sky view was built into it. A frame with a sky but
    // no built sky environment yet (the first one) has the constant ambient term; the image
    // environment of FrameInput::environment never lights a frame with a sky.
    bool sky_environment_active = false;
    // True when begin_frame rebuilt the sky environment (blocking jobs) from the sky view the
    // previous frame wrote, because the sun or the settings changed: at most once per frame.
    bool sky_environment_rebuilt = false;
    // True when this frame has a fog record (FrameInput::fog usable): the post pass applies
    // the fog, from the integrated volume once it is bound and this frame's record_fog wrote it,
    // analytically along the whole ray before that.
    bool fog_active = false;
    // True when the integrated fog volume of this frame's size was bound at begin_frame (a frame
    // has written it before); this frame's draw_post samples it if record_fog writes it again.
    bool fog_volume_bound = false;
    // Set by record_fog: this frame recorded the fog injection and integration passes.
    bool fog_volume_recorded = false;
    // True when this frame's injection blends the previous fog frame's history (0036:T002a,
    // lighting::fog_history_usable), false on a reset.
    bool fog_history_used = false;
    // This frame's slice jitter (lighting::fog_frame_jitter) when the fog is active.
    float fog_jitter = 0.0F;
    std::uint32_t instance_capacity = 0;
    // The terrain's chunks (0037:T002): drawn by the camera's view (each at one level), left out of
    // it by frustum culling, and drawn into the shadow cascades (summed over the cascades).
    std::uint32_t terrain_chunks_drawn = 0;
    std::uint32_t terrain_chunks_culled = 0;
    std::uint32_t terrain_shadow_chunks = 0;
};

// The caller's part of record_scene's rendering scope.
struct ScenePassTargets {
    // The R32G32_UINT entity-id target (required when SceneRendererDesc::entity_id_output, ignored
    // otherwise), already in ColorAttachmentWrite and left there; cleared to ntity_id_clear.
    rhi::ImageHandle entity_id{};
    std::array<std::uint32_t, 4> entity_id_clear{};
    // The linear clear colour of the HDR target. It is display-referred (alpha 0), so the post
    // pass writes it to the output unchanged, exactly as a clear of the output would.
    std::array<float, 3> clear_color{};
};

class SceneRenderer {
public:
    // The renderer-owned targets of the scene pass (ADR-0034 section 2): linear pre-exposed
    // radiance with the pixel kind in alpha, and a depth the post pass samples.
    static constexpr rhi::Format kHdrColorFormat = rhi::Format::R16G16B16A16_SFLOAT;
    static constexpr rhi::Format kDepthFormat = rhi::Format::D32_SFLOAT;
    // Output sizes whose targets are kept (the editor's two view tabs, a preview's pane and
    // thumbnail sizes); a new size replaces the least recently used one (deferred destruction).
    static constexpr std::size_t kTargetCacheCapacity = 2;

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
    // pass recorded writes them where this frame's shaders read them. It also selects (or
    // creates) the HDR and depth targets of the render size; a zero size selects none, and
    // record_scene and draw_post then record nothing. With a sky it may
    // first rebuild the sky environment by blocking compute jobs (EnvironmentBuilder::build_sky)
    // from the sky view the previous frame wrote, so it must not be called inside render_frame.
    void begin_frame(const FrameInput& input);

    // Records cascade `cascade_index`'s depth-only pass (begins and ends its own rendering).
    // No-op when this frame has no active shadows. Does not transition the shadow map.
    void record_shadow_cascade(rhi::CommandList& cmd, std::uint32_t cascade_index);

    // Records the vegetation culling (0038:T003): the barriers after the previous frame's reads,
    // the argument reset, one culling dispatch per view (the main view, then each active
    // cascade), then the barriers before this frame's indirect and instance reads. No-op without
    // vegetation. record_prepasses calls it before the cascades; a frame that does not record it
    // draws no vegetation.
    void record_vegetation(rhi::CommandList& cmd);

    // Records the grass generation (0038:T003b): the barriers after the previous frame's reads,
    // the argument reset, one dispatch over the frame's grid, the count clamp, then the barriers
    // before this frame's indirect and instance reads. No-op without grass; record_prepasses calls
    // it, and a frame that does not record it draws no grass.
    void record_grass(rhi::CommandList& cmd);

    // Records the clustered light-culling dispatch with its barriers (the previous frame's cluster
    // reads before the writes, the compute-write to fragment-read dependency after).
    void record_light_culling(rhi::CommandList& cmd);

    // Records the settings-dependent atmosphere lookups (ADR-0033 section 1, 0035:T001a): the
    // transmittance pass, then the multiple-scattering pass that samples it, each an in-frame
    // compute dispatch with its image transitions, both left in ShaderReadOnly. Records nothing
    // unless this frame has a sky whose medium differs from the one the lookups hold (or they were
    // never built). Must run inside Device::render_frame's callback before any pass that samples
    // the lookups. The lookups end in ShaderReadOnly (the fragment-stage read state): a later
    // compute pass that samples them moves them to ComputeShaderReadOnly first (RHI contract).
    void record_atmosphere_lookups(rhi::CommandList& cmd);

    // Records the per-frame sky-view lookup (ADR-0033 section 1, 0035:T002): one in-frame compute
    // dispatch from the frame's camera and sun that samples the settings-dependent lookups
    // (moved to ComputeShaderReadOnly around it and back to ShaderReadOnly) and leaves the sky view
    // in ShaderReadOnly for the background. Records nothing without a sky or while the lookups do
    // not hold this frame's medium; a refused bind is logged and that frame draws no sky. Run it
    // after
    // record_atmosphere_lookups and before record_scene().
    void record_sky_view(rhi::CommandList& cmd);

    // Records the per-frame aerial-perspective volume (ADR-0033 section 3, 0035:T002a): one
    // in-frame compute dispatch from the frame's camera (its ray basis) and sun that samples the
    // settings-dependent lookups (moved to ComputeShaderReadOnly around it and back to
    // ShaderReadOnly) and leaves the volume in ShaderReadOnly for the lit draws. Records nothing
    // without a sky or while the lookups do not hold this frame's medium; a refused bind is logged
    // and the volume stays as it was. Run it after record_atmosphere_lookups and before
    // record_scene().
    void record_aerial_perspective(rhi::CommandList& cmd);

    // Records the volumetric fog (ADR-0034 sections 1 and 4, 0036:T002): the injection pass (the
    // height fog's medium, the sun shadowed by one comparison sample of the cascaded shadow map,
    // the sky's ambient) into the injected volume, then the front-to-back integration into the
    // integrated volume the post pass samples, both in-frame compute dispatches at
    // lighting::kFogVolumeTileSize-pixel tiles by lighting::kFogVolumeSliceCount slices. Moves the
    // shadow map from its tracked direct-path state to ComputeShaderReadOnly around the injection
    // and leaves it in ShaderReadOnly, so it belongs to the direct path (record_prepasses calls it
    // after the cascades). Records nothing without fog; a refused bind is logged and the frame
    // applies the analytic fog only.
    void record_fog(rhi::CommandList& cmd);

    // Direct path: atmosphere lookups + sky view + aerial perspective + shadow-map transitions +
    // all cascades + light culling + the fog (after the cascades it samples). Do not mix with the
    // render-graph path on one renderer (the shadow-map state would be tracked twice).
    void record_prepasses(rhi::CommandList& cmd);

    // The scene pass: moves the frame's HDR and depth targets to their attachment states, begins
    // rendering into them (and `targets.entity_id` when desc.entity_id_output), clearing the HDR
    // target to (clear_color, 0) and the depth to kSceneDepthClear (reverse-Z, ADR-0036), issues
    // the background and every draw, ends the rendering and leaves both targets in ShaderReadOnly
    // for draw_post. Call outside any rendering scope, after the prepasses. Throws
    // std::invalid_argument when desc.entity_id_output and `targets.entity_id` is invalid (nothing
    // is recorded then).
    void record_scene(rhi::CommandList& cmd, const ScenePassTargets& targets);

    // The post pass (ADR-0034 section 2): a full-screen triangle reading the HDR and depth targets
    // record_scene left, resolving the fog, the aerial perspective and ACES for scene radiance and
    // passing display-referred pixels through. Call inside a rendering scope the caller began on
    // its desc.color_format output, of the frame's render size, with no depth or auxiliary
    // attachment. Records nothing unless this frame's record_scene ran.
    void draw_post(rhi::CommandList& cmd);

    // The frame's HDR colour and depth targets (invalid when the frame selected none).
    [[nodiscard]] rhi::ImageHandle hdr_target() const noexcept;
    [[nodiscard]] rhi::ImageHandle depth_target() const noexcept;

    // The sun's shadow map: a D32_SFLOAT array of kCascadeCount layers. A render-graph caller
    // imports it and owns its transitions; the direct path (record_prepasses) does that itself.
    [[nodiscard]] rhi::ImageHandle shadow_map_image() const noexcept {
        return shadow_map_;
    }

    // This frame's value of the `frame` parameter block (shaders/frame_block.slang), for a caller's
    // own pass that reads the frame's lighting: cmd.bind_group(pipeline, "frame", frame_block()).
    // Call inside the render_frame callback, after begin_frame; the span holds until the next
    // begin_frame. A lookup the frame has a sky for but has not written yet must not be sampled.
    [[nodiscard]] std::span<const rhi::BindGroupResource> frame_block();
    // The same for its `scene` parameter block (shaders/scene_block.slang).
    [[nodiscard]] std::span<const rhi::BindGroupResource> scene_block();

    [[nodiscard]] const FrameStats& frame_stats() const noexcept {
        return stats_;
    }

private:
    void create_resources(const SceneRendererDesc& desc);
    void destroy_resources() noexcept;
    void create_instance_buffers(std::uint32_t capacity);
    // The resources of the frame block that live as long as the renderer.
    void create_frame_resources(const SceneRendererDesc& desc);
    // Writes this frame's instances and records into the current slot's buffers. Runs inside the
    // render_frame callback (the slot's previous user has finished by then), lazily, once. Every
    // pass that draws an instance or binds a record calls it first.
    void ensure_frame_uploaded();
    // Its records: writes slice `slot` and points the frame block at it.
    void upload_frame_records(std::size_t slot);
    // Binds a pipeline that shades the scene's surfaces, with its scene and frame blocks.
    void bind_lit_pipeline(rhi::CommandList& cmd, rhi::PipelineHandle pipeline);
    // The lit pipeline of lit variant `variant` (scene_logic.hpp's lit_variant) for this frame's
    // mode.
    [[nodiscard]] rhi::PipelineHandle lit_pipeline(std::size_t variant) const noexcept;
    // The same for the culled plants' FOLIAGE pipelines (0038:T003a).
    [[nodiscard]] rhi::PipelineHandle foliage_lit_pipeline(std::size_t variant) const noexcept;
    // Issues the shadow casters of masked materials with the alpha-tested caster (0038:T001).
    void draw_masked_shadow(rhi::CommandList& cmd, std::uint32_t cascade_index);
    // Issues the background and every draw (inside record_scene's rendering scope).
    void draw_scene(rhi::CommandList& cmd);
    // Issues the terrain's visible chunks with the terrain lit pipeline (inside the scene scope).
    void draw_terrain(rhi::CommandList& cmd);
    // Issues the terrain chunks cascade `cascade_index` sees (inside its shadow rendering).
    void draw_terrain_shadow(rhi::CommandList& cmd, std::uint32_t cascade_index);
    // Copies the frame's vegetation, rebuilding its buffer when the revision changed, and fills
    // its record with the wind at `time_seconds` and the grass block (begin_frame).
    void prepare_vegetation(const VegetationInput* input, double time_seconds);
    // Issues the culled plants of the main view (inside the scene scope) or of view `view` > 0, a
    // cascade's casters (inside its shadow rendering), indirectly.
    void draw_vegetation(rhi::CommandList& cmd, std::uint32_t view);
    // Rebuilds the grass buffer when the terrain's revision changed; true when the frame has grass
    // to generate (0038:T003b).
    bool prepare_grass(const GrassInput* input);
    // Builds and uploads the stored plants' buffer of a drawable input with plants (a failure logs
    // and leaves no buffer).
    void create_vegetation_buffer(const VegetationInput& input);
    // Issues the generated blades of the main view indirectly (inside the scene scope).
    void draw_grass(rhi::CommandList& cmd);
    void draw_grass_shadow(rhi::CommandList& cmd, std::uint32_t cascade_index);

    // One output size's targets; their states are tracked across frames.
    struct SceneTargets {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        rhi::ImageHandle hdr{};
        rhi::ImageHandle depth{};
        rhi::ResourceState hdr_state = rhi::ResourceState::Undefined;
        rhi::ResourceState depth_state = rhi::ResourceState::Undefined;
        std::uint64_t last_used = 0;
    };
    // Selects the targets of `width` x `height` for the frame, creating them (and retiring the
    // least recently used size) when needed; a zero size selects none.
    void select_targets(std::uint32_t width, std::uint32_t height);
    std::vector<SceneTargets> targets_;
    std::optional<std::size_t> frame_targets_;
    std::uint64_t target_frames_ = 0;
    bool entity_id_output_ = false;
    bool scene_recorded_ = false; // this frame's record_scene ran (draw_post may read the targets)
    bool preview_frame_ = false;  // asset preview passes share the viewport's command list
    rhi::PipelineHandle post_pipeline_{};

    rhi::Device& device_;
    // [lit variant][mode]: winding x double-sided x alpha-masked (0038:T001).
    std::array<std::array<rhi::PipelineHandle, 3>, kLitVariantCount> lit_pipelines_{};
    rhi::PipelineHandle shadow_pipeline_{};
    // The alpha-tested shadow caster for masked materials (0038:T001, ADR-0037 section 2).
    rhi::PipelineHandle shadow_alpha_pipeline_{};
    // The culled plants' pipelines (0038:T003a, ADR-0037 section 5): the lit, opaque caster and
    // alpha-tested caster pipelines above with the FOLIAGE vertex stages that bend them in the
    // wind. Created only with the vegetation culling pass (the scene's renderer).
    std::array<std::array<rhi::PipelineHandle, 3>, kLitVariantCount> foliage_lit_pipelines_{};
    rhi::PipelineHandle foliage_shadow_pipeline_{};
    rhi::PipelineHandle foliage_shadow_alpha_pipeline_{};
    // The grass blades' caster (0038:T005b), with the grass pipelines.
    rhi::PipelineHandle grass_shadow_pipeline_{};
    // The terrain pipelines (0037:T002): lit per mode (counter-clockwise only: a terrain is never
    // mirrored) and cascade depth.
    std::array<rhi::PipelineHandle, 3> terrain_lit_pipelines_{};
    rhi::PipelineHandle terrain_shadow_pipeline_{};
    rhi::PipelineHandle culling_pipeline_{};
    rhi::PipelineHandle vegetation_pipeline_{};
    // The grass (0038:T003b): its generation pass, its lit pipelines per mode (the grass vertex
    // stage with the opaque lit fragment stage, no culling) and the blade strip's buffers. Created
    // only with the vegetation culling pass.
    rhi::PipelineHandle grass_generate_pipeline_{};
    std::array<rhi::PipelineHandle, 3> grass_pipelines_{};
    rhi::BufferHandle grass_strip_vertices_{};
    rhi::BufferHandle grass_strip_indices_{};
    rhi::PipelineHandle background_pipeline_{};
    rhi::PipelineHandle transmittance_pipeline_{};
    rhi::PipelineHandle multi_scattering_pipeline_{};
    rhi::PipelineHandle sky_view_pipeline_{};
    rhi::PipelineHandle aerial_perspective_pipeline_{};

    // The settings-dependent atmosphere lookups, created at the first frame with a sky and kept
    // (the medium they hold is `lookup_params_`); `atmosphere_rebuild_` stays set until a frame
    // records the passes, so a skipped frame does not lose a change.
    [[nodiscard]] bool ensure_atmosphere_images();
    // The frame's record when `settings` give a usable sky (the images exist), else nothing.
    [[nodiscard]] bool usable_atmosphere(const lighting::AtmosphereSettings* settings);
    void prepare_atmosphere_frame(const lighting::AtmosphereParams* sky);
    rhi::ImageHandle transmittance_image_{};
    rhi::ImageHandle multi_scattering_image_{};
    rhi::ImageHandle sky_view_image_{};
    rhi::ResourceState sky_view_state_ = rhi::ResourceState::Undefined;
    bool sky_view_recorded_ = false; // this frame wrote the sky view (record_scene() may sample it)
    // The camera froxel volume (ADR-0033 section 3); ShaderReadOnly once a frame has written it.
    rhi::ImageHandle aerial_perspective_image_{};
    rhi::ResourceState aerial_perspective_state_ = rhi::ResourceState::Undefined;
    bool sky_background_ = false; // this frame draws the sky as its background
    lighting::AtmosphereParams lookup_params_{};
    bool lookups_built_ = false;
    bool atmosphere_rebuild_ = false;
    rhi::ResourceState lookup_state_ = rhi::ResourceState::Undefined;
    lighting::AtmosphereParams frame_sky_params_{}; // this frame's record (with a sky)

    // The volumetric fog (ADR-0034 sections 1 and 5, 0036:T002, T002a): two injected
    // (scattering, extinction) volumes used in turn, this frame's and the previous frame's as its
    // history, and the integrated (in-scattering, transmittance) volume, all of the last fog
    // frame's size, created at the first fog frame and recreated when the size changes (deferred
    // destruction). A size whose creation failed is logged once and not retried until the size
    // changes (0036:T002c, KI-0021); the post pass then applies the analytic fog.
    [[nodiscard]] bool ensure_fog_volumes(std::uint32_t width, std::uint32_t height);
    void prepare_fog_frame(const FrameInput& input);
    rhi::PipelineHandle fog_inject_pipeline_{};
    rhi::PipelineHandle fog_integrate_pipeline_{};
    std::array<rhi::ImageHandle, 2> fog_injected_images_{};
    std::array<rhi::ResourceState, 2> fog_injected_states_{rhi::ResourceState::Undefined,
                                                           rhi::ResourceState::Undefined};
    std::uint32_t fog_history_index_ = 0; // the injected volume the last fog frame wrote
    rhi::ImageHandle fog_integrated_image_{};
    rhi::ResourceState fog_integrated_state_ = rhi::ResourceState::Undefined;
    // The temporal history (0036:T002a): what the last recorded fog frame depended on and its
    // camera's view rays; this frame's key, offset and whether it blends are set by begin_frame.
    std::optional<lighting::FogHistoryKey> fog_history_key_;
    lighting::FogViewRays fog_history_rays_{};
    lighting::FogHistoryKey fog_frame_key_{};
    glm::vec3 fog_noise_offset_{0.0F};
    std::uint64_t fog_frame_index_ = 0;
    std::uint32_t fog_volume_width_ = 0;
    std::uint32_t fog_volume_height_ = 0;
    bool fog_volume_failed_ = false; // the volumes of fog_volume_width_/height_ were refused

    // The sky's environment (ADR-0033 section 4, 0035:T002b): built by blocking jobs in
    // begin_frame from the sky view the previous frame wrote, when that frame's sun or settings
    // differ from the ones the environment holds (same_sky_lighting), at most once per frame. The
    // diffuse coefficients stay on the GPU: the frame block names sky_diffuse_buffer_.
    void sync_sky_environment();
    std::filesystem::path shader_directory_;
    std::unique_ptr<EnvironmentBuilder> sky_builder_; // created at the first build
    std::optional<lighting::EnvironmentMap> sky_map_;
    rhi::BufferHandle sky_diffuse_buffer_{};
    bool sky_last_frame_ = false; // the previous scene frame had a sky
    // The record of the frame that last wrote the sky view, and the one the sky environment (or
    // its last failed build, which is then not retried until the sun or settings change) used.
    std::optional<lighting::AtmosphereParams> sky_view_params_;
    std::optional<lighting::AtmosphereParams> sky_environment_params_;

    std::vector<rhi::BufferHandle> instance_buffers_;
    std::uint32_t instance_capacity_ = 0;
    std::uint64_t uploaded_frames_ = 0;
    rhi::BufferHandle current_instance_buffer_{};

    // The `frame` and `scene` parameter blocks (shaders/frame_block.slang, scene_block.slang,
    // ADR-0043 Decision 5). The records the CPU writes share one storage buffer with a slice per
    // frame in flight, like the instances: a slice is rewritten only once the frame that read it
    // has finished. The clusters and the shadow map are written and read in GPU order, so one of
    // each serves every frame. A frame without an environment, a sky or a fog volume names the
    // black images.
    struct FrameRecordOffsets { // of each record in a slice; the lights and materials vary in use
        std::size_t cascades = 0;
        std::size_t environment = 0;
        std::size_t atmosphere = 0;
        std::size_t fog = 0;
        std::size_t terrain = 0;
        std::size_t vegetation = 0;
        std::size_t lights = 0;
        std::size_t materials = 0;
        std::size_t stride = 0; // bytes of one slice
    };
    rhi::BufferHandle frame_records_{};
    FrameRecordOffsets record_offsets_;
    std::vector<std::byte> frame_record_bytes_; // the slice being written
    rhi::BufferHandle cluster_ranges_{};
    rhi::BufferHandle light_indices_{};
    rhi::ImageHandle shadow_map_{};
    bool has_shadow_map_ = false; // false: shadow_map_ is a 1 x 1 stand-in for the binding
    rhi::ImageHandle black_cube_{};
    rhi::ImageHandle black_image_{};
    rhi::ImageHandle black_volume_{};
    std::vector<rhi::BindGroupResource> frame_block_;
    std::vector<rhi::BindGroupResource> scene_block_;
    rhi::BufferRange lights_range_{}; // this frame's records, for the passes that name them
    rhi::BufferRange atmosphere_range_{};
    rhi::BufferRange fog_range_{};
    rhi::BufferRange vegetation_range_{};
    // What begin_frame chose for the two blocks (with cascades_, light_set_ and
    // vegetation_params_).
    EnvironmentRecord environment_record_;
    bool sky_diffuse_ = false; // the diffuse coefficients are sky_diffuse_buffer_'s
    lighting::AtmosphereParams atmosphere_record_{};
    lighting::FogParams fog_record_{};
    TerrainParams terrain_record_{};
    std::vector<gpu_layouts::MaterialParams> materials_;

    // Frame state (copied in begin_frame).
    core::Camera camera_{};
    float cluster_range_ = kMinClusterRange; // cluster_range(camera_, light_set_.lights)
    float background_fog_distance_ = 0.0F;   // background_fog_distance(camera_, input)
    std::uint32_t render_width_ = 0;
    std::uint32_t render_height_ = 0;
    LightSet light_set_;
    std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades_{};
    DrawPlan plan_; // drawable draws in winding-grouped order + their instances (terrain's after)
    // This frame's terrain: its chunks (copied), index buffers and plan.
    std::vector<TerrainChunk> terrain_chunks_;
    std::array<rhi::BufferHandle, kTerrainLodLevels> terrain_index_buffers_{};
    std::array<std::uint32_t, kTerrainLodLevels> terrain_index_counts_{};

    TerrainPlan terrain_plan_;

    // The vegetation (0038:T003): the buffer of the current revision (recreated, never rewritten
    // from the CPU, so no in-flight frame reads a changed buffer), its layout, a copy of the
    // frame's draws, their slot bases and the frame's record; whether this frame culls and whether
    // it recorded the culling.
    rhi::BufferHandle vegetation_buffer_{};
    std::uint64_t vegetation_revision_ = 0;
    bool vegetation_has_revision_ = false;
    VegetationBufferLayout vegetation_layout_;
    std::vector<VegetationDrawInput> vegetation_draws_;
    std::vector<std::uint32_t> vegetation_slot_bases_;
    std::vector<std::uint8_t> vegetation_draw_casts_;
    VegetationParams vegetation_params_{};
    bool vegetation_active_ = false;
    bool vegetation_recorded_ = false;
    std::uint32_t vegetation_instance_count_ = 0;
    std::uint32_t vegetation_type_count_ = 0;

    // The grass (0038:T003b): the buffer of the current terrain revision (recreated like the
    // vegetation buffer), its layout, the blades' material and whether this frame generates and
    // recorded the grass; the last warning, logged once per change.
    rhi::BufferHandle grass_buffer_{};
    std::uint64_t grass_revision_ = 0;
    std::uint32_t grass_sample_count_ = 0;
    bool grass_has_revision_ = false;
    GrassBufferLayout grass_layout_;
    std::uint32_t grass_material_index_ = 0;
    std::uint32_t grass_texture_index_ = kNoTexture;
    bool grass_active_ = false;
    bool grass_recorded_ = false;
    std::string grass_warning_;

    bool shadows_active_ = false;
    bool heatmap_ = false;
    bool frame_uploaded_ = true;
    bool light_culling_ = true;
    bool background_active_ = false;

    rhi::ResourceState shadow_map_state_ = rhi::ResourceState::Undefined; // direct path only
    FrameStats stats_{};
};

} // namespace aurore::scene_renderer
