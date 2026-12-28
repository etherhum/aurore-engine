#include "spot_shadow_feature.hpp"

#include <aurore/core/logging.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <format>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "generated_instances.hpp"
#include "skinning_feature.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

SpotShadowFeature::SpotShadowFeature(rhi::Device& device, bool enabled)
    : device_(device), enabled_(enabled), stand_in_(create_image(1)) {
    if (!stand_in_.get().valid()) {
        throw std::runtime_error("the device cannot create the stand-in of the spots' shadow maps");
    }
}

OwnedImage SpotShadowFeature::create_image(std::uint32_t size) const {
    return {device_, device_.create_image({.width = size,
                                           .height = size,
                                           .format = rhi::Format::D32_SFLOAT,
                                           .usage = rhi::ImageUsage::DepthStencilAttachment |
                                                    rhi::ImageUsage::Sampled,
                                           .memory = rhi::MemoryUsage::GpuOnly,
                                           .array_layers = kSpotShadowCount})};
}

void SpotShadowFeature::release() noexcept {
    map_ = {};
    size_ = 0;
    drawn_ = {};
}

bool SpotShadowFeature::ensure_map(std::uint32_t size) {
    if (size_ == size) {
        return has_maps();
    }
    release();
    size_ = size;
    try {
        map_.image = create_image(size);
    } catch (const std::exception& error) {
        AURORE_LOG_WARN("SceneRenderer", "{}", error.what());
    }
    if (!has_maps()) {
        AURORE_LOG_WARN("SceneRenderer",
                        "The shadow maps of the spots ({0} x {0}) could not be created; no spot "
                        "casts a shadow until the quality changes",
                        size);
    }
    return has_maps();
}

void SpotShadowFeature::prepare(FrameView& frame, const FrameInput& input) {
    frame.spot_views = {};
    frame.stats.spot_shadows = 0;
    frame.stats.spot_shadows_drawn = 0;
    without_.clear();
    for (lighting::LightData& light : frame.lights.lights) {
        light.shadow_index = gpu_layouts::kNoLightShadow;
    }
    if (!enabled_ || !input.upload_lights || input.spot_shadows.empty()) {
        release();
        slots_ = {};
        return;
    }

    const core::Mat4 view_projection = reverse_z_view_projection(frame.camera);
    std::unordered_map<std::uint64_t, std::size_t> light_of; // in frame.lights
    std::vector<SpotShadowCandidate> candidates;
    for (const SpotShadowRequest& request : input.spot_shadows) {
        const auto source = std::ranges::find(frame.lights.sources, request.light);
        if (source == frame.lights.sources.end()) {
            continue; // past the lights that a frame has
        }
        const auto index = static_cast<std::size_t>(source - frame.lights.sources.begin());
        const lighting::LightData& light = frame.lights.lights[index];
        if (!casts_spot_shadow(light) || !spot_in_view(light, view_projection) ||
            !light_of.emplace(request.key, index).second) {
            continue;
        }
        const core::Vec3 position = glm::make_vec3(light.position_or_direction);
        candidates.push_back(
            {.key = request.key, .distance = glm::distance(position, frame.camera.position)});
    }
    const std::uint32_t size = frame.quality.shadows.spot_map_size;
    if (candidates.empty() || !ensure_map(size)) {
        return;
    }
    SpotShadowChoice choice = choose_spot_shadows(candidates, slots_);
    slots_ = choice.slots;
    without_ = std::move(choice.without);
    for (std::uint32_t slot = 0; slot < kSpotShadowCount; ++slot) {
        if (!slots_.at(slot).has_value()) {
            continue;
        }
        lighting::LightData& light = frame.lights.lights[light_of.at(*slots_.at(slot))];
        light.shadow_index = slot;
        records_.at(slot) = make_spot_shadow(light, size);
        frame.spot_views.at(slot) = glm::make_mat4(records_.at(slot).view_projection);
        ++frame.stats.spot_shadows;
    }
}

SpotShadowFeature::Shown SpotShadowFeature::shown_in(const FrameView& frame,
                                                     const FrameInput& input,
                                                     const core::Mat4& view_projection) {
    CastersInView found = casters_in_view(frame, input, view_projection, true);
    Shown shown{.view_projection = view_projection,
                .quality = frame.quality,
                .casters = std::move(found.content),
                .pose = std::move(found.pose)};
    if (input.terrain == nullptr || !input.terrain->casts_shadow || !is_drawable(*input.terrain)) {
        return shown;
    }
    const TerrainInput& terrain = *input.terrain;
    const core::Vec3& camera = frame.camera.position;
    shown.terrain_translation = terrain.translation;
    const float lod_distance = terrain_lod_distance(terrain, frame.quality.terrain);
    for (const TerrainChunk& chunk : terrain.chunks) {
        if (box_outside_view(view_projection, chunk.bounds_min + terrain.translation,
                             chunk.bounds_max + terrain.translation, true)) {
            continue;
        }
        const TerrainChunkLevel level = terrain_chunk_level(chunk, terrain.translation, camera,
                                                            lod_distance, frame.quality.terrain);
        shown.chunks.push_back(chunk.lods[level.lod].vertex_buffer);
        if (level.morphs) {
            shown.camera = camera;
        }
    }
    return shown;
}

void SpotShadowFeature::keep_drawn_maps(FrameView& frame, const FrameInput& input) {
    for (std::uint32_t slot = 0; slot < kSpotShadowCount; ++slot) {
        std::optional<core::Mat4>& view = frame.spot_views.at(slot);
        if (!view.has_value()) {
            continue;
        }
        shown_.at(slot) = shown_in(frame, input, *view);
        if (drawn_.at(slot) == shown_.at(slot)) {
            view.reset();
        } else {
            ++frame.stats.spot_shadows_drawn;
        }
    }
}

void SpotShadowFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                   const FrameView& frame, const DrawCasters& casters) {
    if (frame.stats.spot_shadows == 0) {
        return;
    }
    textures.spot_shadow_map = map_.import_into(graph, "spot shadow maps", kSpotShadowCount);
    for (std::uint32_t slot = 0; slot < kSpotShadowCount; ++slot) {
        const bool due = frame.spot_views.at(slot).has_value();
        // A new map is cleared in the layers without a spot too: the scene pass reads all of them.
        if (!due && map_.written) {
            continue;
        }
        rg::PassDesc pass{.name = std::format("Spot shadow {}", slot),
                          .depth = {{.image = textures.spot_shadow_map, .layer = slot}},
                          .execute = [this, slot, due, casters](rhi::CommandList& cmd) {
                              if (due) {
                                  casters(cmd, kFirstSpotView + slot);
                                  drawn_.at(slot) = shown_.at(slot);
                              }
                              map_.written = true;
                          }};
        if (due) {
            read_generated_instances(pass, textures);
            read_moved_vertices(pass, textures);
        }
        graph.add_pass(std::move(pass));
    }
}

} // namespace aurore::scene_renderer
