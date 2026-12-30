#include "particle_feature.hpp"

#include <aurore/core/logging.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <glm/gtc/type_ptr.hpp>
#include <span>
#include <utility>
#include <vector>

#include "mesh_pipelines.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::array<std::uint32_t, 6> kSquare = {0, 1, 2, 2, 1, 3};

} // namespace

ParticleFeature::ParticleFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                                 bool enabled)
    : device_(device), leaves_(device, shaders, enabled) {
    if (!enabled) {
        return;
    }
    rhi::ComputePipelineDesc simulation{};
    simulation.push_constant_size = sizeof(gpu_layouts::ParticlePushConstants);
    for (std::size_t spots = 0; spots < simulation_pipelines_.size(); ++spots) {
        simulation.compute_shader =
            shaders.load("particles.comp", {{"SPOT_SHADOWS", spots == 0 ? "0" : "1"}});
        simulation_pipelines_.at(spots) = {device, device.create_compute_pipeline(simulation)};
    }

    rhi::GraphicsPipelineDesc drawing{};
    drawing.vertex_shader = shaders.load("particles.vert");
    drawing.fragment_shader = shaders.load("particles.frag");
    drawing.vertex_input = {
        .bindings = {rhi::VertexInputBinding{.binding = 0,
                                             .stride = sizeof(Particle),
                                             .input_rate = rhi::VertexInputRate::Instance}},
        .attributes = {rhi::VertexAttribute{.location = 0,
                                            .binding = 0,
                                            .format = rhi::Format::R32G32B32A32_SFLOAT,
                                            .offset = offsetof(Particle, position)},
                       rhi::VertexAttribute{.location = 1,
                                            .binding = 0,
                                            .format = rhi::Format::R32G32B32A32_SFLOAT,
                                            .offset = offsetof(Particle, color)},
                       rhi::VertexAttribute{.location = 2,
                                            .binding = 0,
                                            .format = rhi::Format::R32G32B32A32_SFLOAT,
                                            .offset = offsetof(Particle, landing)}}};
    drawing.color_attachment_format = SceneRenderer::kHdrColorFormat;
    drawing.blend = rhi::BlendMode::StraightAlpha;
    drawing.push_constant_size = sizeof(gpu_layouts::ParticleDrawPushConstants);
    drawing_pipeline_ = {device, device.create_graphics_pipeline(drawing)};

    square_indices_ = {device, device.create_buffer({.size = sizeof(kSquare),
                                                     .usage = rhi::BufferUsage::IndexBuffer |
                                                              rhi::BufferUsage::TransferDst,
                                                     .memory = rhi::MemoryUsage::GpuOnly})};
    device.upload_buffer_data(square_indices_.get(), 0, kSquare.data(), sizeof(kSquare));
}

ParticleParams ParticleFeature::prepare(FrameView& frame, const FrameInput& input) {
    frame.stats.particles = 0;
    for (Slots& slots : slots_) {
        slots.drawn = 0;
    }
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const double before = std::exchange(last_time_, now).value_or(now);
    if (!input.upload_environment || input.particles == nullptr ||
        !simulation_pipelines_[0].get().valid()) {
        return {};
    }
    const ParticleParams params =
        make_particle_params(*input.particles, frame.quality.particles, frame.camera, frame.width,
                             frame.height, frame.cluster_range, now, now - before);
    const std::array<std::uint32_t, kParticleKindCount> counts =
        particle_slots(frame.quality.particles);
    for (std::size_t kind = 0; kind < slots_.size(); ++kind) {
        if (params.kinds[kind].in_use > 0.0F &&
            ensure_slots(slots_[kind], params.kinds[kind], counts[kind])) {
            slots_[kind].drawn = static_cast<std::uint32_t>(std::ceil(params.kinds[kind].in_use));
            frame.stats.particles += slots_[kind].drawn;
        }
    }
    return params;
}

bool ParticleFeature::ensure_slots(Slots& slots, const ParticleKind& kind, std::uint32_t count) {
    if (slots.count == count) {
        return slots.buffer.get().valid();
    }
    slots.buffer = {};
    slots.count = count;
    std::vector<Particle> particles(count);
    for (std::uint32_t slot = 0; slot < count; ++slot) {
        const core::Vec3 start = particle_start(kind, slot);
        std::memcpy(particles[slot].position, glm::value_ptr(start), sizeof(start));
    }
    const std::span<const std::byte> bytes = std::as_bytes(std::span(particles));
    try {
        OwnedBuffer buffer(device_,
                           device_.create_buffer({.size = bytes.size(),
                                                  .usage = rhi::BufferUsage::VertexBuffer |
                                                           rhi::BufferUsage::StorageBuffer |
                                                           rhi::BufferUsage::TransferDst,
                                                  .memory = rhi::MemoryUsage::GpuOnly}));
        device_.upload_buffer_data(buffer.get(), 0, bytes.data(), bytes.size());
        slots.buffer = std::move(buffer);
    } catch (const std::exception& error) {
        AURORE_LOG_WARN("SceneRenderer",
                        "{} particles could not be created; the scene has none of them until the "
                        "quality changes: {}",
                        count, error.what());
    }
    return slots.buffer.get().valid();
}

void ParticleFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                 FrameView& frame) {
    if (frame.stats.particles == 0) {
        return;
    }
    simulated_ = false;
    const bool point_lights = textures.cluster_ranges.valid();
    const bool spot_shadows = point_lights && reads_spot_shadows(frame);
    const std::uint32_t flags =
        (frame.shadows_active && textures.shadow_map.valid() ? gpu_layouts::kParticleShadows : 0U) |
        (point_lights ? gpu_layouts::kParticlePointLights : 0U);
    const rg::GraphImageHandle cover_map =
        textures.cover_map.valid() ? textures.cover_map : textures.scene_depth;
    rg::PassDesc simulation{
        .name = "Particle simulation",
        .kind = rg::PassKind::Compute,
        .execute = [this, &graph, &frame, flags, spot_shadows, cover_map](rhi::CommandList& cmd) {
            record_simulation(cmd, frame, flags, spot_shadows, graph.image(cover_map));
        }};
    for (const rg::GraphImageHandle image :
         {cover_map, textures.shadow_map,
          spot_shadows ? textures.spot_shadow_map : rg::GraphImageHandle{}, textures.cloud_shadow,
          textures.aerial_perspective, textures.fog_volume}) {
        if (image.valid()) {
            simulation.images.push_back({.image = image, .usage = rg::Usage::ComputeRead});
        }
    }
    for (const rg::GraphBufferHandle buffer :
         {textures.cluster_ranges, textures.light_indices, textures.environment_diffuse,
          textures.clear_sky_diffuse, textures.exposure}) {
        if (buffer.valid()) {
            simulation.buffers.push_back({.buffer = buffer, .usage = rg::Usage::ComputeRead});
        }
    }
    textures.particles = graph.create_image(
        "particles",
        {.width = frame.width, .height = frame.height, .format = SceneRenderer::kHdrColorFormat});
    rg::PassDesc drawing{
        .name = "Particles",
        .color = {{.image = textures.particles, .clear = {0.0F, 0.0F, 0.0F, 0.0F}}},
        .images = {{.image = textures.scene_depth}},
        .execute = [this, &graph, &frame, depth = textures.scene_depth](rhi::CommandList& cmd) {
            record_drawing(cmd, frame, graph.image(depth));
        }};
    for (const Slots& slots : slots_) {
        if (slots.drawn == 0) {
            continue;
        }
        // Every graph leaves it where its drawing reads it, so the next frame's simulation waits
        // for this frame's drawing.
        const rg::GraphBufferHandle buffer = graph.import_buffer(
            "particle slots", {.buffer = slots.buffer.get(),
                               .initial_state = rhi::ResourceState::VertexBufferRead,
                               .final_state = rhi::ResourceState::VertexBufferRead});
        simulation.buffers.push_back({.buffer = buffer, .usage = rg::Usage::ComputeReadWrite});
        drawing.buffers.push_back({.buffer = buffer, .usage = rg::Usage::VertexBuffer});
    }
    graph.add_pass(std::move(simulation));
    graph.add_pass(std::move(drawing));
}

void ParticleFeature::record_simulation(rhi::CommandList& cmd, const FrameView& frame,
                                        std::uint32_t flags, bool spot_shadows,
                                        rhi::ImageHandle cover_map) {
    const rhi::PipelineHandle pipeline = simulation_pipelines_.at(spot_shadows ? 1 : 0).get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "frame", frame.frame_block);
        for (std::uint32_t kind = 0; kind < kParticleKindCount; ++kind) {
            const Slots& slots = slots_[kind];
            if (slots.drawn == 0) {
                continue;
            }
            cmd.bind_group(pipeline, "pass",
                           {{"params", frame.particle_record},
                            {"particles", rhi::BufferRange{.buffer = slots.buffer.get()}},
                            {"cover", frame.cover_record},
                            {"cover_map", rhi::SampledTextureView{.image = cover_map}}});
            const gpu_layouts::ParticlePushConstants push{
                .kind = kind, .flags = flags, .air_flags = post_flags(frame)};
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.dispatch(group_count(slots.drawn, gpu_layouts::kParticleGroupSize), 1, 1);
        }
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Particle simulation not recorded: {}", error.what());
        return;
    }
    simulated_ = true;
}

void ParticleFeature::record_drawing(rhi::CommandList& cmd, const FrameView& frame,
                                     rhi::ImageHandle scene_depth) const {
    if (!simulated_) {
        return; // the empty image
    }
    const rhi::PipelineHandle pipeline = drawing_pipeline_.get();
    cmd.bind_pipeline(pipeline);
    cmd.bind_group(pipeline, "pass",
                   {{"params", frame.particle_record},
                    {"scene_depth", rhi::SampledTextureView{.image = scene_depth}}});
    cmd.bind_index_buffer(square_indices_.get());
    for (std::uint32_t kind = 0; kind < kParticleKindCount; ++kind) {
        const Slots& slots = slots_[kind];
        if (slots.drawn > 0) {
            const gpu_layouts::ParticleDrawPushConstants push{.kind = kind};
            cmd.push_constants(pipeline, &push, sizeof(push));
            cmd.bind_vertex_buffer(slots.buffer.get());
            cmd.draw_indexed(static_cast<std::uint32_t>(kSquare.size()), 0, slots.drawn);
        }
    }
}

} // namespace aurore::scene_renderer
