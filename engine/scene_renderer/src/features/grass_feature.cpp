#include "grass_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/shadows.hpp>
#include <aurore/gpu_layouts/vegetation.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <exception>
#include <span>

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

// The streams of the grass pipelines: the blade strip and the generated blades.
rhi::VertexInputDesc grass_vertex_input() {
    return {.bindings = {rhi::VertexInputBinding{.binding = 0, .stride = 2 * sizeof(float)},
                         rhi::VertexInputBinding{.binding = 1,
                                                 .stride = sizeof(GrassBlade),
                                                 .input_rate = rhi::VertexInputRate::Instance}},
            .attributes = {
                attribute(0, 0, rhi::Format::R32G32_SFLOAT, 0),
                attribute(1, 1, rhi::Format::R32G32B32A32_SFLOAT, offsetof(GrassBlade, position)),
                attribute(2, 1, rhi::Format::R32G32_SFLOAT, offsetof(GrassBlade, width)),
                attribute(3, 1, rhi::Format::R32G32_UINT, offsetof(GrassBlade, normal))}};
}

} // namespace

GrassFeature::GrassFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled,
                           bool entity_ids)
    : device_(device) {
    if (!enabled) {
        return;
    }
    rhi::ComputePipelineDesc generate{};
    generate.compute_shader = shaders.load("grass_generate.comp");
    generate.push_constant_size = sizeof(gpu_layouts::GrassPushConstants);
    generate_pipeline_ = {device, device.create_compute_pipeline(generate)};

    const auto create_static = [&](rhi::BufferUsage usage, std::span<const std::byte> bytes) {
        OwnedBuffer buffer(device,
                           device.create_buffer({.size = bytes.size(),
                                                 .usage = usage | rhi::BufferUsage::TransferDst,
                                                 .memory = rhi::MemoryUsage::GpuOnly}));
        device.upload_buffer_data(buffer.get(), 0, bytes.data(), bytes.size());
        return buffer;
    };
    const std::array<float, kGrassBladeVertexCount * 2> strip = grass_blade_vertices();
    const std::array<std::uint32_t, kGrassBladeIndexCount> indices = grass_blade_indices();
    strip_vertices_ =
        create_static(rhi::BufferUsage::VertexBuffer, std::as_bytes(std::span(strip)));
    strip_indices_ =
        create_static(rhi::BufferUsage::IndexBuffer, std::as_bytes(std::span(indices)));

    // Both faces are drawn (the vertex stage turns the normal to the viewer), with the opaque lit
    // fragment stage.
    rhi::GraphicsPipelineDesc lit = lit_pipeline_desc(shaders, entity_ids);
    lit.vertex_shader = shaders.load("grass.vert");
    lit.vertex_input = grass_vertex_input();
    lit.cull_mode = rhi::CullMode::None;
    for (std::size_t mode = 0; mode < kLitModes.size(); ++mode) {
        lit.fragment_shader = shaders.load("textured_mesh.frag",
                                           lit_frag_defines(kLitModes[mode], entity_ids, false));
        lit_pipelines_[mode] = {device, device.create_graphics_pipeline(lit)};
    }
    // The blades' caster (0038:T005b).
    rhi::GraphicsPipelineDesc shadow = caster_pipeline_desc(shaders);
    shadow.vertex_shader = shaders.load("grass_shadow.vert");
    shadow.vertex_input = grass_vertex_input();
    shadow_pipeline_ = {device, device.create_graphics_pipeline(shadow)};
}

void GrassFeature::prepare(FrameView& frame, const FrameInput& input) {
    active_ = false;
    generated_ = false;
    frame.stats.grass_cells = 0;
    frame.stats.grass_uploaded = false;
    frame.stats.grass_shadow_cascades = 0;
    if (!input.upload_environment) {
        return;
    }
    const GrassInput* grass = input.vegetation != nullptr ? input.vegetation->grass : nullptr;
    if (grass == nullptr || !generate_pipeline_.get().valid() ||
        std::ranges::none_of(grass->layer_density, [](float d) { return d > 0.0F; })) {
        release_buffer();
        warning_.clear();
        return;
    }
    GrassInput scaled = *grass;
    scaled.draw_distance *= frame.quality.grass.distance_scale;
    for (float& density : scaled.layer_density) {
        density *= frame.quality.grass.density_scale;
    }
    if (!update_buffer(frame, scaled)) {
        return;
    }
    material_index_ = grass->material_index;
    texture_index_ = grass->bindless_texture_index;
    // The grass casts the sun's shadows when the cascades are drawn (0038:T005b).
    float shadow_margin = 0.0F;
    if (frame.shadows_active) {
        const auto& sun = frame.lights.lights[0].position_or_direction;
        shadow_margin = grass_shadow_margin(grass->height_max, core::Vec3{sun[0], sun[1], sun[2]});
    }
    fill_grass_params(frame.vegetation, scaled, layout_, frame.camera.position, shadow_margin);
    frame.stats.grass_cells = static_cast<std::uint32_t>(frame.vegetation.grass_grid[2]) *
                              static_cast<std::uint32_t>(frame.vegetation.grass_grid[3]);
    active_ = frame.stats.grass_cells > 0;
}

bool GrassFeature::update_buffer(FrameView& frame, const GrassInput& input) {
    const std::string error = grass_input_error(input);
    if (!error.empty()) {
        if (error != warning_) {
            AURORE_LOG_WARN("SceneRenderer", "Grass not drawn: {}", error);
            warning_ = error;
        }
        release_buffer();
        return false;
    }
    warning_.clear();
    if (!has_revision_ || input.terrain_revision != revision_ ||
        input.sample_count != sample_count_) {
        buffer_ = {};
        has_revision_ = true;
        revision_ = input.terrain_revision;
        sample_count_ = input.sample_count;
        layout_ = build_grass_buffer(input);
        try {
            buffer_ =
                create_generated_instances(device_, layout_.total_size, layout_.initial_bytes);
        } catch (const std::exception& failure) {
            AURORE_LOG_ERROR("SceneRenderer", "Grass buffer not created: {}", failure.what());
        }
        layout_.initial_bytes.clear();
        layout_.initial_bytes.shrink_to_fit();
        frame.stats.grass_uploaded = buffer_.get().valid();
    }
    return buffer_.get().valid();
}

void GrassFeature::release_buffer() {
    buffer_ = {};
    has_revision_ = false;
}

void GrassFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                              const FrameView& frame) {
    if (!active_) {
        return;
    }
    generated_ = true;
    textures.grass = import_generated_instances(graph, "grass", buffer_.get());
    // The buffer is one storage binding, so every dispatch reads and writes all of it: a pass each.
    const auto add = [&](const char* name, std::uint32_t mode, std::uint32_t groups_x,
                         std::uint32_t groups_y) {
        graph.add_pass(
            {.name = name,
             .kind = rg::PassKind::Compute,
             .buffers = {{.buffer = textures.grass, .usage = rg::Usage::ComputeReadWrite}},
             .execute = [this, &frame, mode, groups_x, groups_y](rhi::CommandList& cmd) {
                 dispatch(cmd, frame, mode, groups_x, groups_y);
             }});
    };
    const auto groups = [](std::int32_t cells) {
        return group_count(static_cast<std::uint32_t>(cells), kGrassGroupSide);
    };
    add("Grass arguments", 0, 1, 1);
    add("Grass generation", 1, groups(frame.vegetation.grass_grid[2]),
        groups(frame.vegetation.grass_grid[3]));
    add("Grass clamp", 2, 1, 1);
}

void GrassFeature::dispatch(rhi::CommandList& cmd, const FrameView& frame, std::uint32_t mode,
                            std::uint32_t groups_x, std::uint32_t groups_y) {
    if (!generated_) {
        return; // an earlier pass was refused
    }
    const rhi::PipelineHandle pipeline = generate_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"params", frame.vegetation_record},
                        {"grass", rhi::BufferRange{.buffer = buffer_.get()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Grass generation not recorded: {}", error.what());
        generated_ = false;
        return;
    }
    const gpu_layouts::GrassPushConstants push{.mode = mode};
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(groups_x, groups_y, 1);
}

void GrassFeature::draw(rhi::CommandList& cmd, const FrameView& frame) const {
    if (!generated_) {
        return;
    }
    const rhi::PipelineHandle pipeline = lit_pipelines_[lit_mode(frame)].get();
    bind_lit_pipeline(cmd, pipeline, frame);
    gpu_layouts::LitPushConstants push = lit_push_constants(frame);
    push.bindless_texture_index = texture_index_;
    push.material_index = material_index_;
    cmd.push_constants(pipeline, &push, sizeof(push));
    draw_indirect(cmd);
}

void GrassFeature::draw_shadow(rhi::CommandList& cmd, FrameView& frame,
                               std::uint32_t cascade) const {
    if (!generated_) {
        return;
    }
    // The cascade selects its receivers by view depth from the previous cascade's far split; a
    // blade (no deeper than its horizontal distance, at most the draw distance) shades a receiver
    // at most the margin away, so a cascade starting beyond both has no grass shadow.
    if (cascade > 0 && frame.cascades[cascade - 1].far_split_depth >
                           frame.vegetation.grass_view[0] + frame.vegetation.grass_shadow_margin) {
        return;
    }
    const rhi::PipelineHandle pipeline = shadow_pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "scene", frame.scene_block);
    gpu_layouts::ShadowPushConstants push{};
    std::memcpy(push.view_projection, frame.cascades[cascade].view_projection,
                sizeof(push.view_projection));
    cmd.push_constants(pipeline, &push, sizeof(push));
    draw_indirect(cmd);
    ++frame.stats.grass_shadow_cascades;
}

void GrassFeature::draw_indirect(rhi::CommandList& cmd) const {
    const rhi::BufferHandle buffers[2] = {strip_vertices_.get(), buffer_.get()};
    const std::uint64_t offsets[2] = {0, layout_.output_offset};
    cmd.bind_vertex_buffers(0, buffers, offsets);
    cmd.bind_index_buffer(strip_indices_.get());
    cmd.draw_indexed_indirect(buffer_.get(), layout_.args_offset, 1,
                              rhi::kDrawIndexedIndirectCommandSize);
}

} // namespace aurore::scene_renderer
