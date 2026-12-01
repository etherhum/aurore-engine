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
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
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
    // True when draw() will first draw the environment as the background of the view.
    bool background_active = false;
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
    // light/cascade uploads (applied at the start of the next recorded frame).
    void begin_frame(const FrameInput& input);

    // Records cascade `cascade_index`'s depth-only pass (begins and ends its own rendering).
    // No-op when this frame has no active shadows. Does not transition the shadow map.
    void record_shadow_cascade(rhi::CommandList& cmd, std::uint32_t cascade_index);

    // Records the clustered light-culling dispatch with its barriers (the previous frame's cluster
    // reads before the writes, the compute-write to fragment-read dependency after).
    void record_light_culling(rhi::CommandList& cmd);

    // Direct path: shadow-map transitions + all cascades + light culling. Do not mix with the
    // render-graph path on one renderer (the shadow-map state would be tracked twice).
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
