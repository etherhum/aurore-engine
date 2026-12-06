#pragma once

// Reusable scene renderer (ADR-0020, 0021:T001a): lit mesh pipelines, clustered light culling and
// 4-cascade directional shadows extracted from samples/lighting_demo. Pass-granular recording
// with caller-owned targets: the caller owns colour/depth/id images and their transitions and
// decides how the passes are scheduled; the renderer owns the instance buffers, the pipelines
// and (on the direct path) the shadow-map and cluster-buffer synchronization.
//
// Per frame: begin_frame() (CPU only, before Device::render_frame), then inside the render_frame
// callback either the individual record_* calls (the render-graph path samples use; the graph
// owns the shadow-map transitions) or record_prepasses() (the direct path the editor uses; the
// renderer owns them), then draw() inside a rendering scope the caller began.

#include <aurore/core/camera.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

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
    // Directory holding the compiled SPIR-V and reflection JSON; empty =
    // default_shader_directory().
    std::filesystem::path shader_directory;
    // Colour attachment format of the lit pipelines; Undefined = the swapchain format.
    rhi::Format color_format = rhi::Format::Undefined;
    rhi::Format depth_format = rhi::Format::D32_SFLOAT;
    // Adds the R32G32_UINT entity-id auxiliary attachment (ADR-0017) to the lit pipelines.
    bool entity_id_output = false;
    // Initial instance-buffer capacity in draws; grows by recreation (deferred destruction).
    std::uint32_t instance_capacity = 1024;
    // Creates the clustered light-culling pipeline. False (a preview renderer, ADR-0022 section
    // 2) creates none: record_light_culling and record_prepasses then never dispatch, so this
    // renderer cannot touch the device-global cluster buffers the scene's renderer owns.
    bool light_culling = true;
    // Creates the environment background pipeline (ADR-0023 section 7, 0024:T005). False (a
    // preview renderer, ADR-0022 section 2) creates none: the preview never draws the environment.
    bool environment_background = false;
    // Creates the atmosphere pipelines: the lookups, the sky view and the aerial perspective
    // (ADR-0033 sections 1 and 3, 0035:T001a, T002 and T002a). False (a preview
    // renderer, ADR-0022 section 2) creates none: the preview never touches the device-global sky.
    bool atmosphere = true;
};

struct FrameInput {
    core::Camera camera; // camera.aspect must match render_width / render_height
    std::uint32_t render_width = 0;
    std::uint32_t render_height = 0;
    std::span<const lighting::LightData> lights;
    std::span<const Draw> draws;
    bool shadows_enabled = true;
    // False (a preview renderer, ADR-0022 section 2): begin_frame uploads neither the light
    // array nor the shadow cascades, which are device-global and belong to the scene's renderer,
    // and the frame is never shadowed. Draws then rely on kInstanceFlagPreviewRig lighting.
    bool upload_lights = true;
    // The device-global environment (ADR-0023 section 4): bound and uploaded by begin_frame when
    // `upload_environment`, replacing the constant ambient term of the lit shader. The default
    // (no environment) binds the placeholders and uploads a zeroed record, which shades exactly
    // as before the skylight.
    EnvironmentFrame environment{};
    // False (a preview renderer, ADR-0022 section 2 and ADR-0023 section 5): begin_frame neither
    // binds nor uploads the environment, which is device-global and belongs to the scene's
    // renderer; the preview rig never reads it.
    bool upload_environment = true;
    // The scene's manual exposure (ADR-0033 section 5): the lit and background shaders multiply
    // radiance by core::exposure_from_ev100(ev100) before the tone map. Uploaded with the
    // environment record (EnvironmentParams::ev100_offset), so a frame with `upload_environment`
    // false leaves it to the scene's renderer; a non-finite value is the default and a finite one
    // is clamped to [core::kMinEv100, core::kMaxEv100].
    float ev100 = core::kDefaultEv100;
    // The scene's sky (ADR-0033 sections 1 and 6): null = no sky, which binds the atmosphere
    // placeholders, uploads a zeroed record and records no atmosphere pass. Not retained past
    // begin_frame. Like the environment it is device-global: a frame with `upload_environment`
    // false neither binds nor uploads it. Invalid settings (lighting::atmosphere_settings_error)
    // count as no sky.
    const lighting::AtmosphereSettings* atmosphere = nullptr;
    // With a sky (0035:T002): draw it, with the sun disc, as the background of the view in place of
    // the environment's (ADR-0033 section 1). Only when the renderer was created with
    // SceneRendererDesc::environment_background; the sky still lights the frame when false.
    bool sky_background = true;
    bool debug_heatmap = false; // per-cluster light-count heatmap instead of lit colour
};

struct FrameStats {
    std::uint32_t draws_submitted = 0;
    // Draws left out: no attribute stream / invalid buffers / zero indices (ADR-0020 section 3).
    std::uint32_t draws_skipped = 0;
    bool has_sun = false;
    std::uint32_t ignored_directional = 0;
    std::uint32_t ignored_point = 0;
    bool shadows_active = false;
    // True when this frame bound a usable environment (false when none was supplied or the frame
    // does not upload the environment).
    bool environment_active = false;
    // True when draw() will first draw a background: the environment's, or with a sky the sky's
    // (drawn only when this frame recorded the sky view, record_sky_view: a frame that did not,
    // such as a render-graph caller that never calls it, draws no sky rather than a stale one).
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
    // before draw(); one that does not applies the volume as last written.
    bool aerial_perspective_active = false;
    // True when this frame is lit by the sky's environment (ADR-0033 section 4, 0035:T002b): a
    // frame with a sky once an earlier frame's sky view was built into it. A frame with a sky but
    // no built sky environment yet (the first one) has the constant ambient term; the image
    // environment of FrameInput::environment never lights a frame with a sky.
    bool sky_environment_active = false;
    // True when begin_frame rebuilt the sky environment (blocking jobs) from the sky view the
    // previous frame wrote, because the sun or the settings changed: at most once per frame.
    bool sky_environment_rebuilt = false;
    std::uint32_t instance_capacity = 0;
};

class SceneRenderer {
public:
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
    // (nothing is retained by reference), builds the light array, fits the cascades and queues the
    // light/cascade uploads (applied at the start of the next recorded frame). With a sky it may
    // first rebuild the sky environment by blocking compute jobs (EnvironmentBuilder::build_sky)
    // from the sky view the previous frame wrote, so it must not be called inside render_frame.
    void begin_frame(const FrameInput& input);

    // Records cascade `cascade_index`'s depth-only pass (begins and ends its own rendering).
    // No-op when this frame has no active shadows. Does not transition the shadow map.
    void record_shadow_cascade(rhi::CommandList& cmd, std::uint32_t cascade_index);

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
    // dispatch from the frame's camera and sun that samples the settings-dependent lookups at set 0
    // (moved to ComputeShaderReadOnly around it and back to ShaderReadOnly) and leaves the sky view
    // in ShaderReadOnly for the background. Records nothing without a sky or while the lookups do
    // not hold this frame's medium; a refused bind is logged and that frame draws no sky. Run it
    // after
    // record_atmosphere_lookups and before draw().
    void record_sky_view(rhi::CommandList& cmd);

    // Records the per-frame aerial-perspective volume (ADR-0033 section 3, 0035:T002a): one
    // in-frame compute dispatch from the frame's camera (its ray basis) and sun that samples the
    // settings-dependent lookups at set 0 (moved to ComputeShaderReadOnly around it and back to
    // ShaderReadOnly) and leaves the volume in ShaderReadOnly for the lit draws. Records nothing
    // without a sky or while the lookups do not hold this frame's medium; a refused bind is logged
    // and the volume stays as it was. Run it after record_atmosphere_lookups and before draw().
    void record_aerial_perspective(rhi::CommandList& cmd);

    // Direct path: atmosphere lookups + sky view + aerial perspective + shadow-map transitions +
    // all cascades + light
    // culling. Do
    // not mix with the render-graph path on one renderer (the shadow-map state would be tracked
    // twice).
    void record_prepasses(rhi::CommandList& cmd);

    // Issues every draw of the frame; call inside a rendering scope begun by the caller with
    // colour (and the id attachment when desc.entity_id_output) and depth targets matching the
    // renderer's formats.
    void draw(rhi::CommandList& cmd);

    [[nodiscard]] const FrameStats& frame_stats() const noexcept {
        return stats_;
    }

private:
    void create_resources(const SceneRendererDesc& desc);
    void destroy_resources() noexcept;
    void create_instance_buffers(std::uint32_t capacity);
    // Writes this frame's instances into the current slot's buffer. Runs inside the
    // render_frame callback (the slot's previous user has finished by then), lazily, once.
    void ensure_instances_uploaded();
    [[nodiscard]] rhi::PipelineHandle lit_pipeline(WindingVariant variant) const noexcept;

    rhi::Device& device_;
    std::array<std::array<rhi::PipelineHandle, 3>, 2> lit_pipelines_{}; // [winding][mode]
    rhi::PipelineHandle shadow_pipeline_{};
    rhi::PipelineHandle culling_pipeline_{};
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
    void bind_atmosphere_frame(const lighting::AtmosphereParams* params);
    rhi::ImageHandle transmittance_image_{};
    rhi::ImageHandle multi_scattering_image_{};
    rhi::ImageHandle sky_view_image_{};
    rhi::ResourceState sky_view_state_ = rhi::ResourceState::Undefined;
    bool sky_view_recorded_ = false; // this frame wrote the sky view (draw() may sample it)
    // The camera froxel volume (ADR-0033 section 3); ShaderReadOnly once a frame has written it.
    rhi::ImageHandle aerial_perspective_image_{};
    rhi::ResourceState aerial_perspective_state_ = rhi::ResourceState::Undefined;
    bool sky_background_ = false; // this frame draws the sky as its background
    lighting::AtmosphereParams lookup_params_{};
    bool lookups_built_ = false;
    bool atmosphere_rebuild_ = false;
    bool atmosphere_record_active_ = false; // the device's record is this renderer's sky
    rhi::ResourceState lookup_state_ = rhi::ResourceState::Undefined;
    lighting::AtmosphereParams frame_sky_params_{}; // this frame's record (with a sky)

    // The sky's environment (ADR-0033 section 4, 0035:T002b): built by blocking jobs in
    // begin_frame from the sky view the previous frame wrote, when that frame's sun or settings
    // differ from the ones the environment holds (same_sky_lighting), at most once per frame. The
    // diffuse coefficients stay on the GPU (Device::bind_environment_diffuse).
    void sync_sky_environment();
    std::filesystem::path shader_directory_;
    std::unique_ptr<EnvironmentBuilder> sky_builder_; // created at the first build
    std::optional<lighting::EnvironmentMap> sky_map_;
    rhi::BufferHandle sky_diffuse_buffer_{};
    bool sky_diffuse_bound_ = false; // a refused bind is logged by the device (not detected here)
    bool sky_last_frame_ = false;    // the previous scene frame had a sky
    // The record of the frame that last wrote the sky view, and the one the sky environment (or
    // its last failed build, which is then not retried until the sun or settings change) used.
    std::optional<lighting::AtmosphereParams> sky_view_params_;
    std::optional<lighting::AtmosphereParams> sky_environment_params_;

    static constexpr std::uint32_t kInstanceSlots = 2;
    std::array<rhi::BufferHandle, kInstanceSlots> instance_buffers_{};
    std::uint32_t instance_capacity_ = 0;
    std::uint64_t uploaded_frames_ = 0;
    rhi::BufferHandle current_instance_buffer_{};

    // Frame state (copied in begin_frame).
    core::Camera camera_{};
    std::uint32_t render_width_ = 0;
    std::uint32_t render_height_ = 0;
    LightSet light_set_;
    std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades_{};
    DrawPlan plan_; // drawable draws in winding-grouped order + their instances
    bool shadows_active_ = false;
    bool heatmap_ = false;
    bool instances_uploaded_ = true;
    bool light_culling_ = true;
    bool background_active_ = false;

    rhi::ResourceState shadow_map_state_ = rhi::ResourceState::Undefined; // direct path only
    FrameStats stats_{};
};

} // namespace aurore::scene_renderer
