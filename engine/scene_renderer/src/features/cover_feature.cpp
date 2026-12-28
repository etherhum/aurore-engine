#include "cover_feature.hpp"

#include <aurore/core/logging.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <span>
#include <utility>

#include "generated_instances.hpp"
#include "skinning_feature.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

// Whether what falls in this frame may land on something, or the map itself is shown.
[[nodiscard]] bool needs_cover(const FrameInput& input) noexcept {
    const ParticleInput* const particles = input.particles;
    return input.debug_cover ||
           (particles != nullptr &&
            (particles->leaves > 0.0F || particles->rain > 0.0F || particles->snow > 0.0F));
}

} // namespace

CoverFeature::CoverFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled,
                           rhi::Format output_format)
    : device_(device) {
    if (!enabled) {
        return;
    }
    rhi::GraphicsPipelineDesc desc{};
    desc.vertex_shader = shaders.load("environment_background.vert");
    desc.fragment_shader = shaders.load("cover_view.frag");
    desc.topology = rhi::PrimitiveTopology::TriangleList;
    desc.polygon_mode = rhi::PolygonMode::Fill;
    desc.cull_mode = rhi::CullMode::None;
    desc.depth_test_enable = false;
    desc.depth_write_enable = false;
    desc.color_attachment_format = output_format;
    desc.push_constant_size = sizeof(gpu_layouts::CoverViewPushConstants);
    view_pipeline_ = {device, device.create_graphics_pipeline(desc)};
}

void CoverFeature::release() noexcept {
    map_ = {};
    size_ = 0;
    ground_ = {};
    ground_size_ = 0;
    drawn_.reset();
}

PersistentImage CoverFeature::create_map(std::uint32_t size) {
    PersistentImage map;
    try {
        map.image = {device_,
                     device_.create_image({.width = size,
                                           .height = size,
                                           .format = rhi::Format::D32_SFLOAT,
                                           .usage = rhi::ImageUsage::DepthStencilAttachment |
                                                    rhi::ImageUsage::Sampled,
                                           .memory = rhi::MemoryUsage::GpuOnly})};
    } catch (const std::exception& error) {
        AURORE_LOG_WARN("SceneRenderer", "{}", error.what());
    }
    return map;
}

bool CoverFeature::ensure_ground(std::uint32_t size, bool wanted) {
    if (!wanted) {
        ground_ = {};
        ground_size_ = 0;
        return false;
    }
    if (ground_size_ != size) {
        ground_ = {};
        ground_ = create_map(size);
        ground_size_ = size;
        if (!ground_.handle().valid()) {
            AURORE_LOG_WARN("SceneRenderer",
                            "The ground map ({0} x {0}) could not be created; no leaves fall until "
                            "the quality changes",
                            size);
        }
    }
    return ground_.handle().valid();
}

bool CoverFeature::ensure_map(std::uint32_t size) {
    if (size_ == size) {
        return map_.handle().valid();
    }
    release();
    size_ = size;
    map_ = create_map(size);
    if (!map_.handle().valid()) {
        AURORE_LOG_WARN("SceneRenderer",
                        "The map from above ({0} x {0}) could not be created; nothing stops what "
                        "falls until the quality changes",
                        size);
    }
    return map_.handle().valid();
}

void CoverFeature::follow_rain(const FrameInput& input) {
    const float rain = input.particles != nullptr ? input.particles->rain : 0.0F;
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const std::optional<double> before = std::exchange(last_time_, now);
    // A scene that begins in the rain is already wet.
    wetness_ = before.has_value() && !input.reset_fog_history
                   ? next_wetness(wetness_, rain, now - *before)
                   : settled_wetness(rain);
}

void CoverFeature::prepare(FrameView& frame, const FrameInput& input) {
    frame.above.reset();
    frame.ground_active = false;
    frame.stats.cover_active = false;
    frame.stats.cover_drawn = false;
    params_ = {};
    if (!input.upload_environment) {
        return;
    }
    if (!view_pipeline_.get().valid()) {
        return;
    }
    follow_rain(input);
    params_.wetness = wetness_;
    if ((!needs_cover(input) && !(wetness_ > 0.0F)) || !core::is_finite(frame.camera.position)) {
        release();
        return;
    }
    const std::uint32_t size = frame.quality.particles.cover_size;
    if (!ensure_map(size)) {
        return;
    }
    shown_ = shown_in(frame, input);
    Content& content = shown_.content;
    frame.ground_active =
        ensure_ground(size, input.particles != nullptr && input.particles->leaves > 0.0F &&
                                input.vegetation != nullptr);
    content.ground = frame.ground_active;
    params_ = make_cover_params(content.center, size);
    params_.wetness = wetness_;
    frame.stats.cover_active = true;
    if (is_due()) {
        frame.stats.cover_drawn = true;
        frame.above = AboveView{.view_projection = cover_view_projection(content.center),
                                .texel_size = kCoverExtent / static_cast<float>(size)};
    }
}

bool CoverFeature::is_due() const {
    if (!drawn_.has_value() || drawn_->content != shown_.content) {
        return true;
    }
    const double elapsed = shown_.seconds - drawn_->seconds;
    // A clock that went back tells nothing about the time that passed.
    return drawn_->pose != shown_.pose && (elapsed < 0.0 || elapsed >= kCoverPoseSeconds);
}

CoverFeature::Shown CoverFeature::shown_in(FrameView& frame, const FrameInput& input) const {
    Shown shown;
    shown.seconds = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    Content& content = shown.content;
    content.center =
        cover_center(drawn_.has_value() ? std::optional(drawn_->content.center) : std::nullopt,
                     frame.camera.position);
    content.quality = frame.quality;
    const core::Mat4 view_projection = cover_view_projection(content.center);
    bool masked = false;
    std::uint32_t posed = kNotSkinned; // the parts of a model follow each other
    for (std::size_t i = 0; i < frame.plan.draws.size(); ++i) {
        const Draw& draw = frame.plan.draws[i];
        // The editor's own markers cast no shadow, and nothing lands on them.
        if (!draw.casts_shadow ||
            (draw.bounds.valid && box_outside_view(view_projection * draw.model, draw.bounds.min,
                                                   draw.bounds.max, false))) {
            continue;
        }
        frame.culling.views[i] |= cascade_view(kAboveView);
        masked |= draw.alpha_masked;
        content.meshes.push_back(
            {.position_buffer = draw.position_buffer,
             .index_buffer = draw.index_buffer,
             .first_index = draw.first_index,
             .index_count = draw.index_count,
             .material_index = draw.alpha_masked ? draw.material_index : 0U,
             .texture_index = draw.alpha_masked ? draw.bindless_texture_index : 0U,
             .model = draw.model});
        if (draw.skinned != posed && draw.skinned < input.skinned.size()) {
            posed = draw.skinned;
            const std::span<const core::Mat4> joints = input.skinned[posed].joints;
            shown.pose.insert(shown.pose.end(), joints.begin(), joints.end());
        }
    }
    if (input.terrain != nullptr) {
        content.terrain_translation = input.terrain->translation;
        for (const TerrainChunk& chunk : input.terrain->chunks) {
            if (!box_outside_view(view_projection, chunk.bounds_min + input.terrain->translation,
                                  chunk.bounds_max + input.terrain->translation, false)) {
                content.chunks.push_back(chunk.lods[0].vertex_buffer);
            }
        }
    }
    if (input.vegetation != nullptr) {
        content.plants_revision = input.vegetation->revision;
        masked |= std::ranges::any_of(input.vegetation->draws, &VegetationDrawInput::alpha_masked);
    }
    if (masked) {
        const std::span<const std::byte> bytes = std::as_bytes(input.materials);
        content.materials.assign(bytes.begin(), bytes.end());
    }
    return shown;
}

void CoverFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                              const FrameView& frame,
                              const std::function<void(rhi::CommandList&)>& draw_solid,
                              const std::function<void(rhi::CommandList&)>& draw_plants) {
    if (!frame.stats.cover_active) {
        return;
    }
    textures.cover_map = map_.import_into(graph, "map from above");
    if (frame.ground_active) {
        textures.ground_map = ground_.import_into(graph, "ground map");
    }
    if (!frame.above.has_value()) {
        return;
    }
    rg::PassDesc pass{.name = "Map from above",
                      .depth = {{.image = textures.cover_map}},
                      .execute = [this, draw_solid, draw_plants](rhi::CommandList& cmd) {
                          draw_solid(cmd);
                          draw_plants(cmd);
                          map_.written = true;
                          drawn_ = shown_;
                      }};
    read_generated_instances(pass, textures);
    read_moved_vertices(pass, textures);
    graph.add_pass(std::move(pass));
    if (frame.ground_active) {
        rg::PassDesc ground{.name = "Ground map",
                            .depth = {{.image = textures.ground_map}},
                            .execute = [this, draw_solid](rhi::CommandList& cmd) {
                                draw_solid(cmd);
                                ground_.written = true;
                            }};
        read_moved_vertices(ground, textures);
        graph.add_pass(std::move(ground));
    }
}

bool CoverFeature::add_view(rg::RenderGraph& graph, const FrameTextures& textures,
                            const FrameView& frame) {
    if (!textures.cover_map.valid()) {
        return false;
    }
    graph.add_pass({.name = "Map from above view",
                    .color = {{.image = frame.view.color, .load = rhi::LoadOp::Discard}},
                    .images = {{.image = textures.cover_map}},
                    .execute = [this, &frame](rhi::CommandList& cmd) {
                        gpu_layouts::CoverViewPushConstants push{};
                        push.cover = params_;
                        push.screen_size[0] = static_cast<float>(frame.width);
                        push.screen_size[1] = static_cast<float>(frame.height);
                        push.height = frame.camera.position.y;
                        const rhi::PipelineHandle pipeline = view_pipeline_.get();
                        cmd.bind_pipeline(pipeline);
                        cmd.bind_group(
                            pipeline, "pass",
                            {{"cover_map", rhi::SampledTextureView{.image = map_.handle()}}});
                        cmd.push_constants(pipeline, &push, sizeof(push));
                        cmd.draw(3);
                    }});
    return true;
}

bool CoverFeature::readable(const FrameView& frame, const ViewDesc& view) const noexcept {
    return frame.stats.cover_active &&
           (map_.written || (view.prepasses && frame.above.has_value()));
}

CoverMap CoverFeature::map() const noexcept {
    return {.image = params_.flags != 0 ? map_.handle() : rhi::ImageHandle{}, .params = params_};
}

} // namespace aurore::scene_renderer
