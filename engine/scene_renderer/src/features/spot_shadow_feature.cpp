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

bool SpotShadowFeature::ensure_map() {
    if (map_.handle().valid() || refused_) {
        return !refused_;
    }
    try {
        map_ = {};
        map_.image = create_image(kSpotShadowMapSize);
    } catch (const std::exception& error) {
        AURORE_LOG_WARN("SceneRenderer", "{}", error.what());
    }
    refused_ = !map_.handle().valid();
    if (refused_) {
        AURORE_LOG_WARN("SceneRenderer",
                        "The shadow maps of the spots ({0} x {0}) could not be created; no spot "
                        "casts a shadow",
                        kSpotShadowMapSize);
    }
    return !refused_;
}

void SpotShadowFeature::prepare(FrameView& frame, const FrameInput& input) {
    frame.spot_views = {};
    frame.stats.spot_shadows = 0;
    without_.clear();
    for (lighting::LightData& light : frame.lights.lights) {
        light.shadow_index = gpu_layouts::kNoLightShadow;
    }
    if (!enabled_ || !input.upload_lights || input.spot_shadows.empty()) {
        map_ = {};
        refused_ = false;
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
    if (candidates.empty() || !ensure_map()) {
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
        records_.at(slot) = make_spot_shadow(light, kSpotShadowMapSize);
        frame.spot_views.at(slot) = glm::make_mat4(records_.at(slot).view_projection);
        ++frame.stats.spot_shadows;
    }
}

void SpotShadowFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                   const FrameView& frame, const DrawCasters& casters) {
    if (frame.stats.spot_shadows == 0) {
        return;
    }
    textures.spot_shadow_map = map_.import_into(graph, "spot shadow maps", kSpotShadowCount);
    for (std::uint32_t slot = 0; slot < kSpotShadowCount; ++slot) {
        const bool used = frame.spot_views.at(slot).has_value();
        // A new map is cleared in the layers without a spot too: the scene pass reads all of them.
        if (!used && map_.written) {
            continue;
        }
        rg::PassDesc pass{.name = std::format("Spot shadow {}", slot),
                          .depth = {{.image = textures.spot_shadow_map, .layer = slot}},
                          .execute = [this, slot, used, casters](rhi::CommandList& cmd) {
                              if (used) {
                                  casters(cmd, kFirstSpotView + slot);
                              }
                              map_.written = true;
                          }};
        read_moved_vertices(pass, textures);
        graph.add_pass(std::move(pass));
    }
}

} // namespace aurore::scene_renderer
