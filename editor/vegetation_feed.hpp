#pragma once

// ImGui-free editor-to-renderer translation of the scene's stored plants (ADR-0037 section 3,
// 0038:T003): the frame's scene_renderer::VegetationInput of the one vegetation a scene draws
// (world::choose_vegetation), with each plant type's parts resolved to mesh ranges and materials.

#include <aurore/assets/asset_manager.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/world/vegetation_data.hpp>
#include <aurore/world/wind_settings.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "scene_draws.hpp"

namespace aurore::editor {

// A plant type's parts as draws (appended to `out`) and its culling radius: each part selects
// the primitive of the type's mesh whose range starts at its first_index (a part that selects none
// is left out, like an entity), placed by its transform, with its material resolved like a
// MaterialRef (null: `default_material`; unresolved: `error_material`). A type with no parts draws
// every primitive of its mesh with the default material. A mesh that is not loaded gives no draw.
// The radius bounds every drawn part's box around the plant's origin (1 m for a part without
// bounds). Returns the radius.
float resolve_plant_type(const world::PlantType& type, const assets::AssetManager& assets,
                         const DrawMaterial& default_material, const DrawMaterial& error_material,
                         std::vector<scene_renderer::VegetationDrawInput>& out);

// The frame's grass extras (0038:T003b): the material the blades shade with and the character's
// pushers (empty outside Play).
struct GrassFrame {
    DrawMaterial material{};
    std::span<const scene_renderer::GrassPusher> pushers;
};

// Owns the frame's vegetation input. The revision changes whenever the chosen entity, its plant
// types' resolved draws or stiffness, or its instances change, so the renderer rebuilds its buffer
// only then (comparing the instances costs one pass over them per frame). The procedural grass
// (0038:T003b) is drawn when the vegetation's grass is enabled and the scene has a drawn terrain
// (world::colliding_terrain): its terrain revision changes whenever that terrain's entity, shape,
// position, heights or weights change. A scene with more than
// one vegetation logs one warning naming how many are ignored each time that number changes.
class VegetationFeed {
public:
    // The frame's vegetation for a view, or null when the scene has none, bending in the scene's
    // wind (0038:T003a; a wind change does not change the revision). Valid until the next
    // update().
    [[nodiscard]] const scene_renderer::VegetationInput*
    update(ecs::Registry& registry, const assets::AssetManager& assets, ViewMode mode,
           const DrawMaterial& default_material, const DrawMaterial& error_material,
           const world::WindSettings& wind = {}, const GrassFrame& grass = {});

    [[nodiscard]] std::uint64_t revision() const noexcept {
        return input_.revision;
    }

private:
    // Fills the grass input from the drawn terrain; false when there is no grass to draw.
    bool update_grass(ecs::Registry& registry, const world::GrassSettings& settings,
                      const GrassFrame& frame);

    std::vector<scene_renderer::VegetationTypeInput> types_;
    std::vector<scene_renderer::VegetationDrawInput> draws_;
    std::vector<scene_renderer::VegetationInstance> instances_;
    std::vector<world::PlantInstance> source_instances_;
    // The grass's copy of the drawn terrain (compared every frame for its revision).
    scene_renderer::GrassInput grass_input_{};
    std::vector<std::uint16_t> grass_heights_;
    std::vector<std::uint8_t> grass_weights_;
    std::uint32_t grass_terrain_index_ = scene_renderer::kNoEntity;
    std::uint32_t grass_terrain_generation_ = 0;
    std::vector<scene_renderer::VegetationTypeInput> next_types_;
    std::vector<scene_renderer::VegetationDrawInput> next_draws_;
    scene_renderer::VegetationInput input_{};
    std::uint32_t entity_index_ = scene_renderer::kNoEntity;
    std::uint32_t entity_generation_ = 0;
    bool has_input_ = false;
    std::size_t ignored_ = 0;
};

} // namespace aurore::editor
