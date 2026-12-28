#pragma once

// The sections of the Inspector, one per component (component_inspector_registry). Each shows the
// last of `entities`, which all have the component and are at least one, and changes all of them.
// It returns whether a value changed this frame and records its edits in `history`.

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/terrain.hpp>

#include <array>
#include <span>

#include "terrain_authoring.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

class EditHistory;
struct MaterialInspectorContext;

// inspector_components.cpp
bool draw_transform_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                              EditHistory& history, MaterialInspectorContext& context);
bool draw_light_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                          EditHistory& history, MaterialInspectorContext& context);
bool draw_rigid_body_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                               EditHistory& history, MaterialInspectorContext& context);
bool draw_collider_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                             EditHistory& history, MaterialInspectorContext& context);
bool draw_character_controller_inspector(ecs::Registry& registry,
                                         std::span<const ecs::Entity> entities,
                                         EditHistory& history, MaterialInspectorContext& context);
bool draw_camera_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                           EditHistory& history, MaterialInspectorContext& context);

// inspector_animator.cpp
bool draw_animator_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                             EditHistory& history, MaterialInspectorContext& context);
// The preview of a clip, for the selected entities that have a skinned
// model. Not in the registry of components: it shows a model, whose mesh may be on the children.
void draw_animation_section(const ecs::Registry& registry, std::span<const ecs::Entity> entities,
                            MaterialInspectorContext& context);

// inspector_material.cpp
bool draw_material_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                             EditHistory& history, MaterialInspectorContext& context);

// inspector_terrain.cpp
bool draw_terrain_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                            EditHistory& history, MaterialInspectorContext& context);
void log_terrain_result(const TerrainAuthoringResult& result);
inline constexpr std::array<const char*, world::kTerrainLayerCount> kTerrainLayerNames = {
    "Dirt", "Grass", "Rock", "Spare"};

// inspector_vegetation.cpp
bool draw_vegetation_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                               EditHistory& history, MaterialInspectorContext& context);
void log_vegetation_result(const VegetationAuthoringResult& result);

} // namespace aurore::editor
