#include "leaf_feature.hpp"

#include <aurore/core/logging.hpp>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <span>
#include <utility>

#include "mesh_pipelines.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

LeafFeature::LeafFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled)
    : device_(device) {
    if (!enabled) {
        return;
    }
    rhi::ComputePipelineDesc simulation{};
    simulation.compute_shader = shaders.load("leaves.comp");
    simulation_pipeline_ = {device, device.create_compute_pipeline(simulation)};

    rhi::GraphicsPipelineDesc drawing = lit_pipeline_desc(shaders, false);
    drawing.vertex_shader = shaders.load("leaves.vert");
    drawing.vertex_input = {
        .bindings = {rhi::VertexInputBinding{
            .binding = 0, .stride = sizeof(Leaf), .input_rate = rhi::VertexInputRate::Instance}},
        .attributes = {attribute(0, 0, rhi::Format::R32G32B32A32_SFLOAT, offsetof(Leaf, position)),
                       attribute(1, 0, rhi::Format::R32G32B32A32_SFLOAT, offsetof(Leaf, rotation)),
                       attribute(2, 0, rhi::Format::R32G32B32_SFLOAT, offsetof(Leaf, color)),
                       attribute(3, 0, rhi::Format::R32G32_UINT, offsetof(Leaf, seed))}};
    drawing.cull_mode = rhi::CullMode::None;
    for (std::size_t shadows = 0; shadows < drawing_pipelines_.size(); ++shadows) {
        const shader_system::ShaderDefines defines = {
            {"ENABLE_SHADOWS", (shadows & 1U) != 0 ? "1" : "0"},
            {"SPOT_SHADOWS", (shadows & 2U) != 0 ? "1" : "0"}};
        drawing.fragment_shader = shaders.load("leaves.frag", defines);
        drawing_pipelines_.at(shadows) = {device, device.create_graphics_pipeline(drawing)};
    }

    const std::array<std::uint32_t, kLeafIndexCount> indices = leaf_indices();
    indices_ = {device, device.create_buffer(
                            {.size = sizeof(indices),
                             .usage = rhi::BufferUsage::IndexBuffer | rhi::BufferUsage::TransferDst,
                             .memory = rhi::MemoryUsage::GpuOnly})};
    device.upload_buffer_data(indices_.get(), 0, indices.data(), sizeof(indices));
}

void LeafFeature::prepare(FrameView& frame, const FrameInput& input) {
    drawn_ = 0;
    simulated_ = false;
    graph_slots_ = {};
    frame.stats.leaves = 0;
    frame.stats.leaves_spread = false;
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const double before = std::exchange(last_time_, now).value_or(now);
    const VegetationInput* const vegetation = input.vegetation;
    const std::uint32_t count = frame.quality.particles.leaf_slots;
    const bool wanted = simulation_pipeline_.get().valid() && input.upload_environment &&
                        input.particles != nullptr && vegetation != nullptr &&
                        frame.ground_active &&
                        particles_in_use(input.particles->leaves, count) > 0.0F;
    if (!wanted) {
        last_camera_.reset();
        return;
    }
    if (crown_revision_ != vegetation->revision) {
        crown_revision_ = vegetation->revision;
        crowns_ = vegetation_input_error(*vegetation).empty() ? tree_crowns(*vegetation)
                                                              : std::vector<LeafCrown>{};
    }
    if (crowns_.empty() || !ensure_slots(count)) {
        last_camera_.reset();
        return;
    }
    const core::Vec3& camera = frame.camera.position;
    const std::optional<core::Vec3> last = std::exchange(last_camera_, camera);
    const bool spread = !last.has_value() || glm::distance(*last, camera) > kLeafCameraJump ||
                        input.particles->restart;
    near_ = crowns_near(crowns_, camera);
    params_ = make_leaf_params(*input.particles, count, near_, camera, now, now - before, spread);
    unlit_ = (vegetation->instance_flags & kInstanceFlagUnlit) != 0;
    drawn_ = static_cast<std::uint32_t>(std::ceil(params_.in_use));
    frame.stats.leaves = drawn_;
    frame.stats.leaves_spread = spread;
}

const LeafParams* LeafFeature::record() const noexcept {
    return drawn_ > 0 ? &params_ : nullptr;
}

std::span<const LeafCrown> LeafFeature::crowns() const noexcept {
    return drawn_ > 0 ? std::span<const LeafCrown>(near_) : std::span<const LeafCrown>{};
}

bool LeafFeature::ensure_slots(std::uint32_t count) {
    if (slot_count_ == count) {
        return slots_.get().valid();
    }
    slots_ = {};
    slot_count_ = count;
    last_camera_.reset(); // they start anew
    const std::vector<Leaf> leaves(count);
    const std::span<const std::byte> bytes = std::as_bytes(std::span(leaves));
    try {
        OwnedBuffer buffer(device_,
                           device_.create_buffer({.size = bytes.size(),
                                                  .usage = rhi::BufferUsage::VertexBuffer |
                                                           rhi::BufferUsage::StorageBuffer |
                                                           rhi::BufferUsage::TransferDst,
                                                  .memory = rhi::MemoryUsage::GpuOnly}));
        device_.upload_buffer_data(buffer.get(), 0, bytes.data(), bytes.size());
        slots_ = std::move(buffer);
    } catch (const std::exception& error) {
        AURORE_LOG_WARN("SceneRenderer",
                        "{} leaves could not be created; the scene has none until the quality "
                        "changes: {}",
                        count, error.what());
    }
    return slots_.get().valid();
}

void LeafFeature::add_simulation(rg::RenderGraph& graph, const FrameTextures& textures,
                                 const FrameView& frame) {
    if (drawn_ == 0 || !textures.ground_map.valid()) {
        return;
    }
    // Every graph leaves it where its drawing reads it, so the next frame's simulation waits for
    // this frame's drawing.
    graph_slots_ =
        graph.import_buffer("leaves", {.buffer = slots_.get(),
                                       .initial_state = rhi::ResourceState::VertexBufferRead,
                                       .final_state = rhi::ResourceState::VertexBufferRead});
    graph.add_pass({.name = "Leaf simulation",
                    .kind = rg::PassKind::Compute,
                    .images = {{.image = textures.ground_map, .usage = rg::Usage::ComputeRead}},
                    .buffers = {{.buffer = graph_slots_, .usage = rg::Usage::ComputeReadWrite}},
                    .execute = [this, &graph, &frame,
                                ground_map = textures.ground_map](rhi::CommandList& cmd) {
                        record_simulation(cmd, frame, graph.image(ground_map));
                    }});
}

void LeafFeature::record_simulation(rhi::CommandList& cmd, const FrameView& frame,
                                    rhi::ImageHandle ground_map) {
    const rhi::PipelineHandle pipeline = simulation_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"params", frame.leaf_record},
                        {"crowns", frame.leaf_crowns},
                        {"leaves", rhi::BufferRange{.buffer = slots_.get()}},
                        {"cover", frame.cover_record},
                        {"ground_map", rhi::SampledTextureView{.image = ground_map}}});
        // Every slot, so that one out of use begins anew.
        cmd.dispatch(group_count(slot_count_, gpu_layouts::kLeafGroupSize), 1, 1);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Leaf simulation not recorded: {}", error.what());
        return;
    }
    simulated_ = true;
}

void LeafFeature::add_drawing(rg::RenderGraph& graph, const FrameTextures& textures,
                              const FrameView& frame) {
    if (!graph_slots_.valid()) {
        return;
    }
    rg::PassDesc pass{
        .name = "Leaves",
        .color = {{.image = textures.scene_color, .load = rhi::LoadOp::Load}},
        .depth = {{.image = textures.scene_depth, .load = rhi::LoadOp::Load}},
        .buffers = {{.buffer = graph_slots_, .usage = rg::Usage::VertexBuffer}},
        .execute = [this, &frame](rhi::CommandList& cmd) { record_drawing(cmd, frame); }};
    read_scene_light(pass, textures);
    graph.add_pass(std::move(pass));
}

void LeafFeature::record_drawing(rhi::CommandList& cmd, const FrameView& frame) const {
    if (!simulated_) {
        return;
    }
    const std::size_t shadows =
        (frame.shadows_active ? 1U : 0U) + (reads_spot_shadows(frame) ? 2U : 0U);
    const rhi::PipelineHandle pipeline = drawing_pipelines_.at(shadows).get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "frame", frame.frame_block);
    gpu_layouts::LitPushConstants push = lit_push_constants(frame);
    push.material_index = unlit_ ? gpu_layouts::kLeavesUnlit : gpu_layouts::kLeavesLit;
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.bind_vertex_buffer(slots_.get());
    cmd.bind_index_buffer(indices_.get());
    cmd.draw_indexed(static_cast<std::uint32_t>(kLeafIndexCount), 0, drawn_);
}

} // namespace aurore::scene_renderer
