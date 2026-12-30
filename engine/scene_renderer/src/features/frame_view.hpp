#pragma once

// What SceneRenderer's feature modules share (ADR-0044 Decision 3). A module owns its persistent
// GPU resources. Where it has CPU work, prepare() does it in SceneRenderer::begin_frame;
// add_passes() adds its passes to the view's graph, reading and filling the FrameTextures.

#include <aurore/core/camera.hpp>
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/render_graph/resource.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <cstdint>
#include <glm/gtc/type_ptr.hpp>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace aurore::scene_renderer {

// The view of the map from above in a frame that draws it (cover_feature.hpp).
struct AboveView {
    core::Mat4 view_projection{1.0F};
    float texel_size = 0.0F; // m
};

// A view that only takes the depth of what is drawn into it: a sun cascade, by its index, this one,
// the map from above, or a spot's shadow map, from kFirstSpotView on.
inline constexpr std::uint32_t kAboveView = shadows::kCascadeCount;
static_assert(kFirstSpotView == kAboveView + 1);

// One frame as the modules read it. SceneRenderer fills it and keeps it unchanged in place until
// the frame's graph has been executed, so a pass may refer to it.
struct FrameView {
    // Set by begin_frame.
    core::Camera camera{};
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool preview = false; // an asset preview, which shares the viewport's command list
    bool heatmap = false;
    bool debug_cover = false; // the map from above in place of the scene
    LightSet lights{};
    bool clock = false;       // the hour turns the sun or the moon (FrameInput::night)
    QualityProfile quality{}; // changes only between frames, with the resources it sizes
    float cluster_range = kMinClusterRange; // the clusters' far plane (scene_logic.hpp)
    float background_fog_distance = 0.0F;
    bool shadows_enabled = false; // the frame asks for the sun's shadows
    float shadow_distance = kDefaultShadowDistance;
    bool shadows_active = false; // ShadowFeature draws them, with these cascades
    std::span<const shadows::ShadowCascadeData> cascades{}; // as many as the quality asks for
    SpotViews spot_views{};           // the spots' shadow maps that this frame draws
    std::optional<AboveView> above{}; // CoverFeature draws the map from above
    bool ground_active = false;       // CoverFeature has a ground map for this frame
    bool fog_volumes = false;         // the fog passes run, if the view has prepasses
    bool near_clouds = false; // the fog volume of this frame also takes the clouds near the camera
    // The distance up to which the volume that the post pass reads holds the clouds: the march
    // starts there. 0 when it holds none.
    float near_clouds_end = 0.0F;
    bool cloud_shadows = false;   // the frame block names the map of the clouds' shadows
    bool exposure_adapts = false; // ExposureFeature measures this frame for the next one
    bool background_active = false;
    bool sky_background = false; // the background is the sky, not the environment
    // The drawable draws in variant order and every instance, the terrain's after the draws'.
    DrawPlan plan{};
    DrawCulling culling{};         // which views draw each of the plan's draws
    VegetationParams vegetation{}; // the record of the plants and the grass

    // Set by add_passes, with the frame's uploaded data.
    ViewDesc view{};
    rhi::BufferHandle instances{};
    rhi::BufferRange light_records{}; // the records, for the passes that name them themselves
    rhi::BufferRange atmosphere_record{};
    rhi::BufferRange fog_record{};
    rhi::BufferRange cloud_record{};
    rhi::BufferRange cloud_shadow_record{};
    rhi::BufferRange vegetation_record{};
    rhi::BufferRange particle_record{};
    rhi::BufferRange cover_record{};
    rhi::BufferRange leaf_record{}; // of a frame with leaves, like its crowns
    rhi::BufferRange leaf_crowns{};
    rhi::BufferRange exposure{};          // the ExposureState that this frame's light is written in
    rhi::BufferRange authored_exposure{}; // the scene's own, whose change is 1
    rhi::BufferRange exposure_params{};
    std::span<const rhi::BindGroupResource> frame_block{};
    std::span<const rhi::BindGroupResource> scene_block{};

    // Set by an earlier pass of the graph while it records: the sky background may be drawn.
    bool sky_view_written = false;
    // The same: the exposure that the image is to be shown in, which the next frame has. None in a
    // frame that measures nothing.
    rhi::BufferRange next_exposure{};

    // Black images, for a slot whose volume holds nothing yet, or that this frame does not fill.
    rhi::ImageHandle black_volume{};
    rhi::ImageHandle black_image{};
    // Each module fills in its own; the passes add to them while they record.
    FrameStats stats{};
};

// The graph resources the frame's passes hand on. One that this frame does not have is invalid.
struct FrameTextures {
    render_graph::GraphImageHandle shadow_map{};
    render_graph::GraphImageHandle spot_shadow_map{};
    render_graph::GraphBufferHandle cluster_ranges{};
    render_graph::GraphBufferHandle light_indices{};
    std::vector<render_graph::GraphBufferHandle> moved_vertices{}; // skinning_feature.hpp
    render_graph::GraphBufferHandle plants{};                      // generated_instances.hpp
    render_graph::GraphBufferHandle grass{};
    // What lights the frame's surfaces and fog, when that is the sky's.
    render_graph::GraphImageHandle environment_specular{};
    render_graph::GraphImageHandle environment_brdf{};
    render_graph::GraphBufferHandle environment_diffuse{};
    render_graph::GraphBufferHandle clear_sky_diffuse{}; // when environment_diffuse has clouds
    render_graph::GraphBufferHandle exposure{};          // when the frame before wrote it
    render_graph::GraphBufferHandle next_exposure{};
    render_graph::GraphImageHandle transmittance{};
    render_graph::GraphImageHandle multi_scattering{};
    render_graph::GraphImageHandle sky_view{};
    render_graph::GraphImageHandle aerial_perspective{};
    render_graph::GraphImageHandle fog_volume{};
    render_graph::GraphImageHandle scene_color{};
    render_graph::GraphImageHandle scene_depth{};
    render_graph::GraphImageHandle cloud_map{};
    render_graph::GraphImageHandle cloud_shape{};
    render_graph::GraphImageHandle cloud_detail{};
    render_graph::GraphImageHandle cloud_thin{};   // once a frame had thin clouds
    render_graph::GraphImageHandle cloud_shadow{}; // read by all that the sun lights
    render_graph::GraphImageHandle cloud_color{};
    render_graph::GraphImageHandle cloud_distance{};
    render_graph::GraphImageHandle particles{};
    render_graph::GraphImageHandle cover_map{};  // of this frame's surroundings
    render_graph::GraphImageHandle ground_map{}; // the same without the plants
};

// The part of the exposure that a history of exposed light depends on. One that adapts has none:
// the history is brought to it (ExposureState::change).
[[nodiscard]] inline float history_ev100(const FrameInput& input) noexcept {
    return input.adaptive_exposure.has_value() ? std::numeric_limits<float>::infinity()
                                               : core::kDefaultEv100 + ev100_offset(input.ev100);
}

// The view-projection of a view that only takes depth, by columns.
[[nodiscard]] inline const float* depth_view_matrix(const FrameView& frame,
                                                    std::uint32_t view) noexcept {
    if (view >= kFirstSpotView) {
        return glm::value_ptr(*frame.spot_views[view - kFirstSpotView]);
    }
    return view == kAboveView ? glm::value_ptr(frame.above->view_projection)
                              : &frame.cascades[view].view_projection[0];
}

// What the passes recorded so far put into the frame's air (gpu_layouts::kPost*, without the
// particles), for the passes that look through it.
[[nodiscard]] inline std::uint32_t post_flags(const FrameView& frame) noexcept {
    // The volume is sampled only when the frame block names it and this frame rewrote it.
    std::uint32_t flags = frame.stats.fog_volume_bound && frame.stats.fog_volume_recorded
                              ? gpu_layouts::kPostFogVolume
                              : 0U;
    if (frame.stats.clouds_recorded) {
        flags |= gpu_layouts::kPostClouds;
    }
    if (frame.near_clouds_end > 0.0F && frame.stats.fog_volume_recorded) {
        flags |= gpu_layouts::kPostNearClouds;
    }
    return flags;
}

// The workgroups of `edge` invocations that cover `count` of them.
[[nodiscard]] constexpr std::uint32_t group_count(std::uint32_t count,
                                                  std::uint32_t edge) noexcept {
    return (count + edge - 1) / edge;
}

} // namespace aurore::scene_renderer
