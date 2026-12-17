#pragma once

// Vegetation authoring for the editor (ADR-0037 sections 4, 5 and 7, 0038:T004): create or add the
// scene's one vegetation, take a plant type from a model placed in the scene, fill it by its rules,
// paint plants with the Add and Erase brushes and keep them on the terrain when its heights change,
// each recorded in the EditHistory (one entry per action, fill or stroke; a re-snap rides on the
// terrain entry that moved the surface). ImGui-free so every rule is testable; the widgets live in
// inspector_panel.cpp and the pointer routing in main.cpp.

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "placement.hpp"

namespace aurore::editor {

class EditHistory;
class SelectionState;

// The name of an entity made by create_vegetation_entity.
inline constexpr std::string_view kVegetationEntityName = "Vegetation";

// The widget limits for authored values (unmeasured initial constants inside the loader's ranges,
// world::validate_vegetation_settings).
inline constexpr float kMinAuthoredPlantDrawDistance = 1.0F; // m
inline constexpr float kMinAuthoredGrassDrawDistance = 1.0F; // m
inline constexpr float kMinAuthoredGrassBladeSize = 0.005F;  // m
inline constexpr float kMaxAuthoredTrunkSize = 50.0F;        // m, half extent or radius
inline constexpr float kMinAuthoredTrunkSize = 0.01F;        // m

// The outcome of one authoring action: `message` says what happened or why nothing did.
struct VegetationAuthoringResult {
    bool ok = false;
    std::string message;
};

// Brings every setting inside the loader's ranges, so what is authored saves and loads unchanged:
// a non-finite value takes the default (world::PlantType{} / world::GrassSettings{}) before
// clamping, in a range the min wins (the max is raised to it). Instances and parts are untouched.
void clamp_vegetation_settings(world::Vegetation& vegetation) noexcept;

// Create > Vegetation: a new root entity named kVegetationEntityName at the origin with an empty
// vegetation (default grass, no plant types), selected and recorded as ONE entry. Refused
// (kNullEntity, nothing recorded) when the scene already has one (ADR-0037 section 7).
[[nodiscard]] ecs::Entity create_vegetation_entity(scene_io::Scene& current_scene,
                                                   EditHistory& history, SelectionState& selection);

// Add Component > Vegetation: an empty vegetation. Refused for an invalid entity, one that has it,
// and while another entity has one.
VegetationAuthoringResult add_vegetation(ecs::Registry& registry, EditHistory& history,
                                         ecs::Entity entity);
VegetationAuthoringResult remove_vegetation(ecs::Registry& registry, EditHistory& history,
                                            ecs::Entity entity);

// The scene's models a plant type can be taken from: root entities (no Parent) other than the
// terrain's and the vegetation's whose subtree has a MeshRenderer, in registry order.
struct PlantModelCandidate {
    ecs::Entity entity = ecs::kNullEntity;
    std::string label; // its name, or "Entity <index>"
};
[[nodiscard]] std::vector<PlantModelCandidate> plant_model_candidates(ecs::Registry& registry);

// A plant type drawn like `model` draws: one part per entity of its subtree (the model included)
// with a MeshRenderer of the first such entity's mesh, in hierarchy order, each with its
// MaterialRef (null when it has none) and its transform relative to the model (the model's own
// transform is not part of the plant; the instance places it). Named after the model, with the
// component defaults for everything else. nullopt for no such entity or more than
// world::kMaxPlantParts.
[[nodiscard]] std::optional<world::PlantType> plant_type_from_model(const ecs::Registry& registry,
                                                                    ecs::Entity model);

// "Add Plant Type": appends plant_type_from_model(model) as one settings entry. Refused for a
// missing vegetation, an unusable model or world::kMaxPlantTypes types.
VegetationAuthoringResult add_plant_type(ecs::Registry& registry, EditHistory& history,
                                         ecs::Entity vegetation, ecs::Entity model);

// "Remove Type": the type and its plants go, and the later types' plants are renumbered; one
// component entry.
VegetationAuthoringResult remove_plant_type(ecs::Registry& registry, EditHistory& history,
                                            ecs::Entity vegetation, std::uint32_t plant_type);

// "Scatter by Rules": fills the whole drawn terrain (world::colliding_terrain) with `plant_type`,
// or every type when nullopt, by their rules (procedural::scatter_vegetation): one instances entry.
// Refused without a drawn terrain, with no type, for invalid settings or data, and while the
// vegetation is not the scene's (another one is).
VegetationAuthoringResult scatter_by_rules(ecs::Registry& registry, EditHistory& history,
                                           ecs::Entity vegetation,
                                           std::optional<std::uint32_t> plant_type);

// After an action that may have moved the drawn terrain's surface (a sculpt stroke, Regenerate,
// Import, a new sample count, a height scale or spacing change, an undo-free terrain add): puts the
// scene's plants back on it (procedural::resnap_vegetation) and attaches their old and new heights
// to the history's newest entry when that action recorded one (`pushes_before` is
// EditHistory::pushes() before it), so undo restores both. Returns the plants moved. Without a
// drawn terrain or a vegetation nothing moves.
std::size_t resnap_plants(ecs::Registry& registry, EditHistory& history,
                          std::uint64_t pushes_before);

// The plant brushes (ADR-0037 section 4).
enum class PlantBrushMode : std::uint8_t { Add, Erase };

inline constexpr float kMinPlantBrushRadius = 0.5F;   // m
inline constexpr float kMaxPlantBrushRadius = 128.0F; // m
// A new dab needs the cursor this fraction of the radius away from the last one, so one stroke
// adds about the brush density over the ground it covers.
inline constexpr float kPlantDabSpacing = 0.5F;

struct PlantBrushSettings {
    PlantBrushMode mode = PlantBrushMode::Add;
    float radius = 5.0F;   // m
    float density = 10.0F; // plants per 100 m², Add only
    std::uint32_t plant_type = 0;
    bool erase_all_types = false; // Erase only
    bool operator==(const PlantBrushSettings&) const = default;
};

// Clamps into range (a non-finite value takes the default; the type is not clamped: a type out of
// range refuses the dab).
[[nodiscard]] PlantBrushSettings clamp_plant_brush(PlantBrushSettings settings) noexcept;

// The plant tool mode: its settings, edited in the Inspector, and the stroke in progress with the
// scene and history it started on (both must outlive it: the editor finishes the stroke before it
// replaces the scene, stops Play or replays the history).
struct PlantStroke {
    ecs::Entity vegetation = ecs::kNullEntity;
    std::vector<world::PlantInstance> before;
    core::Vec3 last_dab{0.0F};
    std::uint32_t dabs = 0;
};
struct PlantToolState {
    bool active = false;
    PlantBrushSettings settings;
    std::optional<PlantStroke> stroke;
    scene_io::Scene* stroke_scene = nullptr;
    EditHistory* stroke_history = nullptr;
    std::uint32_t next_seed = 1; // each dab draws anew
};

// The end of a stroke: whether one was open, whether it recorded an undo entry and the plants it
// added and removed overall.
struct PlantStrokeEnd {
    bool ended = false;
    bool recorded = false;
    std::size_t added = 0;
    std::size_t removed = 0;
};

// One frame of the tool's pointer.
struct PlantToolFrame {
    std::optional<core::Vec3> hover; // where the ray meets the drawn terrain (world)
    bool changed = false;            // a dab changed the plants this frame
    PlantStrokeEnd end;              // a stroke that ended this frame
};

// Ends the open stroke, recording the instances before and after it as one entry into the history
// it started with (nothing when none is open, nothing changed or the vegetation is gone).
PlantStrokeEnd finish_plant_stroke(PlantToolState& state);

// Runs one frame of the tool on the scene's vegetation (world::choose_vegetation) over its drawn
// terrain, like update_terrain_tool: a fresh press that hits the terrain while `state.active`
// starts a stroke with a dab there; while held, a dab every kPlantDabSpacing x radius of cursor
// travel (Add: procedural::add_plants; Erase: procedural::erase_plants); a release, the tool
// turning off or the vegetation going away ends it. Another scene or history than the stroke's
// drops it unrecorded without touching them. A refused dab changes nothing.
PlantToolFrame update_plant_tool(PlantToolState& state, scene_io::Scene& scene,
                                 EditHistory& history, const std::optional<CursorRay>& ray,
                                 bool pressed, bool down);

} // namespace aurore::editor
