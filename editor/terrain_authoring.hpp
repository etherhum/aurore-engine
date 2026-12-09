#pragma once

// Terrain authoring for the editor (ADR-0035 sections 4 and 5, 0037:T003): create a terrain from
// the procedural generator, import a 16-bit height image, edit its settings, layers and rule
// thresholds and re-apply the rules, each applied and recorded in the EditHistory as one undo step.
// ImGui-free so every rule is testable; the widgets live in inspector_panel.cpp and the OS dialogs
// in main.cpp. Sculpting and painting are 0037:T003a and T003b.

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/height_image.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/terrain.hpp>
#include <aurore/scene/scene.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace aurore::editor {

class EditHistory;
class SelectionState;

// The sizes the Inspector offers: every valid sample count (scene::valid_terrain_sample_count).
inline constexpr std::array<std::uint32_t, 6> kAuthoredTerrainSampleCounts = {65,  129,  257,
                                                                              513, 1025, 2049};
// The widget limits (unmeasured initial constants). Every value inside them passes
// scene::validate_terrain_settings once clamp_terrain_settings has kept each range's min below its
// max, so what is authored saves and loads unchanged.
inline constexpr float kMinAuthoredTerrainHeightScale = 0.1F; // meters
inline constexpr float kMinAuthoredTerrainTiling = 0.05F;     // meters (the shader's own minimum)
inline constexpr float kMaxAuthoredTerrainTiling = 1024.0F;   // meters
inline constexpr float kMinAuthoredTerrainWavelength = 1.0F;  // meters
inline constexpr float kMaxAuthoredTerrainWavelength = 8192.0F;
inline constexpr float kMinAuthoredTerrainPersistence = 0.05F; // the loader needs (0, 1)
inline constexpr float kMaxAuthoredTerrainPersistence = 0.95F;
inline constexpr float kMinAuthoredTerrainLacunarity = 1.1F; // the loader needs (1, 4]
inline constexpr float kMaxAuthoredTerrainLacunarity = 4.0F;
// The smallest max - min gap the clamp keeps in a rule range.
inline constexpr float kMinTerrainSlopeGapDegrees = 0.5F;
inline constexpr float kMinTerrainHeightGap = 0.01F; // a fraction of the height range
// The name of an entity made by create_terrain_entity.
inline constexpr std::string_view kTerrainEntityName = "Terrain";

// The outcome of one authoring action: `message` says what happened or why nothing did.
struct TerrainAuthoringResult {
    bool ok = false;
    std::string message;
};

// The map slots of one terrain layer (ecs::TerrainLayer).
enum class TerrainLayerMap : std::uint8_t { BaseColor, Normal, Roughness, Height };

// The asset id in `map` of `layer`.
[[nodiscard]] const assets::AssetId& terrain_layer_map(const ecs::TerrainLayer& layer,
                                                       TerrainLayerMap map) noexcept;

// Brings every setting but the sample count inside the limits above. A non-finite value takes the
// component default (ecs::Terrain{}) before clamping. In a rule range the min wins: it is clamped
// to leave room for the gap and the max is raised to at least min + gap.
void clamp_terrain_settings(ecs::Terrain& terrain) noexcept;

// Create > Terrain: a new root entity named kTerrainEntityName at the origin with a terrain
// generated from the component defaults, selected and recorded as ONE entry. Refused (kNullEntity,
// nothing recorded) when the scene already has a terrain (one per scene, ADR-0035 section 1).
[[nodiscard]] ecs::Entity create_terrain_entity(scene::Scene& current_scene, EditHistory& history,
                                                SelectionState& selection);

// Add Component > Terrain: a terrain generated from the component defaults. Refused for an invalid
// entity, one that has a terrain, and while another entity has one.
TerrainAuthoringResult add_terrain(ecs::Registry& registry, EditHistory& history,
                                   ecs::Entity entity);
TerrainAuthoringResult remove_terrain(ecs::Registry& registry, EditHistory& history,
                                      ecs::Entity entity);

// "Regenerate": new heights from the terrain's generator settings and new weights from its rules
// (imported or painted data is replaced). One data entry.
TerrainAuthoringResult regenerate_terrain(ecs::Registry& registry, EditHistory& history,
                                          ecs::Entity entity);

// A new sample count: the terrain is regenerated at that size (its data cannot be resampled).
// Refused for a count that is not valid; the same count changes nothing.
TerrainAuthoringResult set_terrain_sample_count(ecs::Registry& registry, EditHistory& history,
                                                ecs::Entity entity, std::uint32_t sample_count);

// "Import Height Map": the image's samples become the heights (the sample count becomes its side)
// and the rules fill the weights (scene::make_imported_terrain). The file form loads a `.png`
// (16-bit greyscale) or `.r16` first. A refused image changes nothing.
TerrainAuthoringResult import_terrain_heights(ecs::Registry& registry, EditHistory& history,
                                              ecs::Entity entity, const assets::HeightImage& image);
TerrainAuthoringResult import_terrain_file(ecs::Registry& registry, EditHistory& history,
                                           ecs::Entity entity, const std::filesystem::path& file);

// "Apply Rules": every weight refilled from the slope and height rules
// (scene::apply_terrain_rules). Weights that already match change nothing.
TerrainAuthoringResult apply_terrain_rules_action(ecs::Registry& registry, EditHistory& history,
                                                  ecs::Entity entity);

// A layer map set to `texture` (a null id clears it): one settings entry.
TerrainAuthoringResult set_terrain_layer_texture(ecs::Registry& registry, EditHistory& history,
                                                 ecs::Entity entity, std::uint32_t layer,
                                                 TerrainLayerMap map,
                                                 const assets::AssetId& texture);

// Why the entity's terrain is not drawn or collided with, for the Inspector: another terrain is
// the scene's one (ADR-0035 section 1), it is not a root, it has no finite Transform position, or
// its data is invalid. nullopt for the drawn terrain and for an entity without one.
[[nodiscard]] std::optional<std::string> terrain_status_message(ecs::Registry& registry,
                                                                ecs::Entity entity);

} // namespace aurore::editor
