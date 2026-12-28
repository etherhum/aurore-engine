#include "vegetation_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/shadows.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <exception>
#include <string>

namespace aurore::scene_renderer {

namespace rg = render_graph;

VegetationFeature::VegetationFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                                     bool enabled, bool entity_ids)
    : device_(device) {
    if (!enabled) {
        return;
    }
    rhi::ComputePipelineDesc cull{};
    cull.compute_shader = shaders.load("vegetation_cull.comp");
    cull.push_constant_size = sizeof(gpu_layouts::VegetationCullPushConstants);
    cull_pipeline_ = {device, device.create_compute_pipeline(cull)};

    // The meshes' pipelines with the vertex stages that bend the plants in the wind (0038:T003a).
    for_each_lit_pipeline(
        shaders, "foliage_mesh.vert", entity_ids,
        [&](std::size_t variant, std::size_t mode, const rhi::GraphicsPipelineDesc& desc) {
            lit_pipelines_[variant][mode] = {device, device.create_graphics_pipeline(desc)};
        });
    // The casters also read the foliage word (stream 2, location 9).
    const rhi::VertexAttribute flags =
        attribute(9, 2, rhi::Format::R32G32_UINT, offsetof(InstanceData, flags));
    rhi::GraphicsPipelineDesc shadow = caster_pipeline_desc(shaders);
    shadow.vertex_shader = shaders.load("foliage_shadow.vert");
    shadow.vertex_input.attributes.push_back(flags);
    shadow_pipeline_ = {device, device.create_graphics_pipeline(shadow)};
    rhi::GraphicsPipelineDesc shadow_alpha = alpha_caster_pipeline_desc(shaders);
    shadow_alpha.vertex_shader = shaders.load("foliage_shadow_alpha.vert");
    shadow_alpha.vertex_input.attributes.push_back(flags);
    shadow_alpha_pipeline_ = {device, device.create_graphics_pipeline(shadow_alpha)};
}

void VegetationFeature::prepare(FrameView& frame, const FrameInput& input) {
    active_ = false;
    culled_ = false;
    spot_views_ = {};
    frame.vegetation = {};
    frame.stats.vegetation_instances = 0;
    frame.stats.vegetation_uploaded = false;
    if (!input.upload_environment) {
        return;
    }
    const VegetationInput* vegetation = input.vegetation;
    if (vegetation == nullptr || !cull_pipeline_.get().valid()) {
        buffer_ = {};
        revision_.reset();
        draws_.clear();
        return;
    }
    // The first map from above, or of a spot, needs a buffer with room for its instances.
    const bool new_revision = revision_ != vegetation->revision;
    if (new_revision) {
        most_extra_views_ = kVegetationExtraViewCount;
    }
    const auto spots = static_cast<std::uint32_t>(
        std::ranges::count_if(frame.spot_views, [](const auto& view) { return view.has_value(); }));
    const std::uint32_t extra_views =
        std::min((frame.above.has_value() ? 1U : 0U) + spots, most_extra_views_);
    const bool grow = !new_revision && buffer_.get().valid() && extra_views > extra_views_;
    if (new_revision || grow) {
        revision_ = vegetation->revision;
        buffer_ = {};
        draws_.clear();
        draw_casts_.clear();
        draw_has_plants_.clear();
        const std::string error = vegetation_input_error(*vegetation);
        if (!error.empty()) {
            AURORE_LOG_WARN("SceneRenderer", "Vegetation not drawn: {}", error);
        } else if (!vegetation->instances.empty() && !vegetation->draws.empty()) {
            create_buffer(*vegetation, extra_views);
            frame.stats.vegetation_uploaded = buffer_.get().valid();
        }
    }
    active_ = buffer_.get().valid();
    // The counts of the buffer's revision, not of this frame's spans.
    VegetationInput counts = *vegetation;
    counts.instances = {};
    counts.types = {};
    counts.draws = {};
    frame.vegetation = make_vegetation_params(counts, active_ ? layout_ : VegetationBufferLayout{},
                                              frame.camera.view_projection(), frame.cascades,
                                              frame.camera.position, input.time_seconds,
                                              frame.quality.vegetation, frame.height);
    if (active_) {
        frame.vegetation.instance_count = instance_count_;
        frame.vegetation.type_count = type_count_;
        frame.vegetation.draw_count = static_cast<std::uint32_t>(draws_.size());
        frame.vegetation.flags = kVegetationFlagActive;
        frame.stats.vegetation_instances = instance_count_;
        std::uint32_t room = extra_views_;
        if (frame.above.has_value() && room > 0) {
            add_view_from_above(frame.vegetation, frame.above->view_projection,
                                frame.above->texel_size, frame.quality.vegetation);
            --room;
        }
        for (std::size_t spot = 0; spot < spot_views_.size() && room > 0; ++spot) {
            if (const std::optional<core::Mat4>& view = frame.spot_views.at(spot)) {
                spot_views_.at(spot) =
                    add_spot_view(frame.vegetation, *view, frame.quality.shadows.spot_map_size,
                                  frame.quality.vegetation);
                --room;
            }
        }
    }
}

void VegetationFeature::create_buffer(const VegetationInput& input, std::uint32_t extra_views) {
    layout_ = build_vegetation_buffer(input, slot_bases_, extra_views);
    extra_views_ = extra_views;
    if (extra_views > 0 && layout_.total_size - layout_.output_offset > kMaxVegetationOutputBytes) {
        // vegetation_input_error has left room for the camera and the cascades.
        extra_views_ = static_cast<std::uint32_t>(
            (kMaxVegetationOutputBytes / (layout_.slots_per_view * sizeof(InstanceData))) -
            kVegetationOutputSlots);
        most_extra_views_ = extra_views_;
        AURORE_LOG_WARN("SceneRenderer",
                        "The vegetation leaves memory for its plants in only {} of the maps from "
                        "above and of the spots",
                        extra_views_);
        layout_ = build_vegetation_buffer(input, slot_bases_, extra_views_);
    }
    try {
        buffer_ = create_generated_instances(device_, layout_.total_size, layout_.initial_bytes);
    } catch (const std::exception& failure) {
        if (extra_views_ > 0) {
            AURORE_LOG_WARN("SceneRenderer",
                            "The map from above and the spots' shadows have no plants: {}",
                            failure.what());
            most_extra_views_ = 0;
            create_buffer(input, 0);
            return;
        }
        AURORE_LOG_ERROR("SceneRenderer", "Vegetation buffer not created: {}", failure.what());
        return;
    }
    layout_.initial_bytes.clear();
    layout_.initial_bytes.shrink_to_fit();
    draws_.assign(input.draws.begin(), input.draws.end());
    draw_casts_.assign(draws_.size(), 0);
    draw_has_plants_.assign(draws_.size(), 0);
    std::vector<std::uint8_t> type_has_plants(input.types.size(), 0);
    for (const VegetationInstance& instance : input.instances) {
        type_has_plants[instance.plant_type] = 1;
    }
    for (std::size_t t = 0; t < input.types.size(); ++t) {
        const VegetationTypeInput& type = input.types[t];
        for (std::uint32_t d = type.first_draw; d < type.first_draw + type.draw_count; ++d) {
            draw_casts_[d] = type.cast_shadows ? 1 : 0;
            draw_has_plants_[d] = type_has_plants[t];
        }
    }
    instance_count_ = static_cast<std::uint32_t>(input.instances.size());
    type_count_ = static_cast<std::uint32_t>(input.types.size());
}

void VegetationFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                   const FrameView& frame) {
    if (!active_) {
        return;
    }
    culled_ = true;
    textures.plants = import_generated_instances(graph, "plants", buffer_.get());
    // The buffer is one storage binding, so every dispatch reads and writes all of it: a pass each.
    const auto add = [&](const char* name, std::uint32_t mode, std::uint32_t threads) {
        const gpu_layouts::VegetationCullPushConstants push{.mode = mode};
        graph.add_pass(
            {.name = name,
             .kind = rg::PassKind::Compute,
             .buffers = {{.buffer = textures.plants, .usage = rg::Usage::ComputeReadWrite}},
             .execute = [this, &frame, push, threads](rhi::CommandList& cmd) {
                 dispatch(cmd, frame, push, threads);
             }});
    };
    const std::uint32_t draws = frame.vegetation.view_count * frame.vegetation.draw_count;
    const std::uint32_t plants = frame.vegetation.instance_count;
    add("Vegetation arguments", gpu_layouts::kVegetationModeReset, draws);
    add("Vegetation counting", gpu_layouts::kVegetationModeCount, plants);
    add("Vegetation ranges", gpu_layouts::kVegetationModeRanges, draws);
    add("Vegetation culling", gpu_layouts::kVegetationModeWrite, plants);
}

void VegetationFeature::dispatch(rhi::CommandList& cmd, const FrameView& frame,
                                 const gpu_layouts::VegetationCullPushConstants& push,
                                 std::uint32_t threads) {
    if (!culled_) {
        return; // an earlier pass was refused
    }
    const rhi::PipelineHandle pipeline = cull_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"params", frame.vegetation_record},
                        {"vegetation", rhi::BufferRange{.buffer = buffer_.get()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Vegetation culling not recorded: {}", error.what());
        culled_ = false;
        return;
    }
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(threads, kVegetationGroupSize), 1, 1);
}

void VegetationFeature::draw(rhi::CommandList& cmd, const FrameView& frame) const {
    if (!culled_) {
        return;
    }
    gpu_layouts::LitPushConstants push = lit_push_constants(frame);
    rhi::PipelineHandle bound_pipeline{};
    for (std::uint32_t d = 0; d < draws_.size(); ++d) {
        const VegetationDrawInput& draw = draws_[d];
        if (draw_has_plants_[d] == 0) {
            continue;
        }
        Draw variant_of{};
        variant_of.model = draw.part_transform;
        // The dither of a cross-fade needs the stage that discards.
        variant_of.alpha_masked = draw.alpha_masked || draw.version_count > 0;
        variant_of.double_sided = draw.double_sided;
        const rhi::PipelineHandle pipeline =
            lit_pipelines_[lit_variant(variant_of)][lit_mode(frame)].get();
        if (!(pipeline == bound_pipeline)) {
            bind_lit_pipeline(cmd, pipeline, frame);
            bound_pipeline = pipeline;
        }
        const rhi::BufferHandle buffers[3] = {draw.position_buffer, draw.attribute_buffer,
                                              buffer_.get()};
        const std::uint64_t offsets[3] = {0, 0,
                                          vegetation_output_offset(layout_, 0, slot_bases_[d])};
        cmd.bind_vertex_buffers(0, buffers, offsets);
        push.bindless_texture_index = draw.bindless_texture_index;
        push.material_index = draw.material_index;
        cmd.push_constants(pipeline, &push, sizeof(push));
        draw_indirect(cmd, 0, d);
    }
}

void VegetationFeature::draw_shadow(rhi::CommandList& cmd, const FrameView& frame,
                                    std::uint32_t depth_view) const {
    const bool above = depth_view == kAboveView;
    // The main view is 0, as is a map without plants.
    const std::uint32_t view = depth_view >= kFirstSpotView
                                   ? spot_views_.at(depth_view - kFirstSpotView)
                               : above ? frame.vegetation.above_view
                                       : depth_view + 1;
    if (!culled_ || view == 0) {
        return;
    }
    const float* const view_projection = depth_view_matrix(frame, depth_view);
    rhi::PipelineHandle bound_pipeline{};
    for (std::uint32_t d = 0; d < draws_.size(); ++d) {
        const VegetationDrawInput& draw = draws_[d];
        if ((draw_casts_[d] == 0 && !above) || draw_has_plants_[d] == 0) {
            continue;
        }
        const rhi::PipelineHandle pipeline =
            draw.alpha_masked ? shadow_alpha_pipeline_.get() : shadow_pipeline_.get();
        if (!(pipeline == bound_pipeline)) {
            cmd.bind_pipeline(pipeline);
            cmd.bind_group(pipeline, "scene", frame.scene_block);
            bound_pipeline = pipeline;
        }
        const std::uint64_t instances_at = vegetation_output_offset(layout_, view, slot_bases_[d]);
        if (draw.alpha_masked) {
            gpu_layouts::ShadowAlphaPushConstants push{};
            std::memcpy(push.view_projection, view_projection, sizeof(push.view_projection));
            push.material_index = draw.material_index;
            push.bindless_texture_index = draw.bindless_texture_index;
            cmd.push_constants(pipeline, &push, sizeof(push));
            const rhi::BufferHandle buffers[3] = {draw.position_buffer, draw.attribute_buffer,
                                                  buffer_.get()};
            const std::uint64_t offsets[3] = {0, 0, instances_at};
            cmd.bind_vertex_buffers(0, buffers, offsets);
        } else {
            gpu_layouts::ShadowPushConstants push{};
            std::memcpy(push.view_projection, view_projection, sizeof(push.view_projection));
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.bind_vertex_buffer(draw.position_buffer); // binding 0
            const rhi::BufferHandle instances[1] = {buffer_.get()};
            const std::uint64_t offset[1] = {instances_at};
            cmd.bind_vertex_buffers(2, instances, offset);
        }
        draw_indirect(cmd, view, d);
    }
}

void VegetationFeature::draw_indirect(rhi::CommandList& cmd, std::uint32_t view,
                                      std::uint32_t draw) const {
    cmd.bind_index_buffer(draws_[draw].index_buffer);
    cmd.draw_indexed_indirect(
        buffer_.get(),
        vegetation_args_offset(layout_, static_cast<std::uint32_t>(draws_.size()), view, draw),
        draws_[draw].version_count + 1, rhi::kDrawIndexedIndirectCommandSize);
}

} // namespace aurore::scene_renderer
