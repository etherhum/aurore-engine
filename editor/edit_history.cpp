#include "edit_history.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>

#include "entity_name.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

namespace {

template <typename... Ts> struct Overloaded : Ts... {
    using Ts::operator()...;
};
template <typename... Ts> Overloaded(Ts...) -> Overloaded<Ts...>;

[[nodiscard]] std::uint64_t entity_key(ecs::Entity entity) noexcept {
    constexpr unsigned kGenerationShift = 32U;
    return (static_cast<std::uint64_t>(entity.generation) << kGenerationShift) | entity.index;
}

// Two transforms are "the same" when they differ only by float noise. The gizmo writes back a
// matrix decomposition every frame of a drag, and for a parented or scaled entity a press
// without movement can differ from the start value by a few ulp: that must not become an
// undo step that looks like it did nothing. The tolerance is far below what the Inspector
// shows (three decimals); a quaternion and its negation are the same rotation.
[[nodiscard]] bool same_transform(const world::Transform& a, const world::Transform& b) noexcept {
    constexpr float kTolerance = 1.0e-5F;
    const auto close = [](const glm::vec3& lhs, const glm::vec3& rhs) {
        return glm::all(glm::lessThanEqual(glm::abs(lhs - rhs), glm::vec3(kTolerance)));
    };
    const auto quat_close = [](const glm::quat& lhs, const glm::quat& rhs, float sign) {
        return std::abs(lhs.w - sign * rhs.w) <= kTolerance &&
               std::abs(lhs.x - sign * rhs.x) <= kTolerance &&
               std::abs(lhs.y - sign * rhs.y) <= kTolerance &&
               std::abs(lhs.z - sign * rhs.z) <= kTolerance;
    };
    return close(a.position, b.position) && close(a.scale, b.scale) &&
           (quat_close(a.rotation, b.rotation, 1.0F) || quat_close(a.rotation, b.rotation, -1.0F));
}

// Exact equality: a Light is only ever changed by widgets that write exact values, so unlike a
// matrix decomposition there is no float noise to forgive.
[[nodiscard]] bool same_light(const world::Light& a, const world::Light& b) noexcept {
    return a.type == b.type && a.color == b.color && a.intensity == b.intensity &&
           a.range == b.range && a.cast_shadows == b.cast_shadows;
}

[[nodiscard]] bool same_rigid_body(const world::RigidBody& a, const world::RigidBody& b) noexcept {
    return a.motion_type == b.motion_type && a.mass == b.mass && a.friction == b.friction &&
           a.restitution == b.restitution;
}

template <typename Component>
void write_optional(ecs::Registry& registry, ecs::Entity entity,
                    const std::optional<Component>& value) {
    if (!value.has_value()) {
        if (registry.has<Component>(entity)) {
            registry.remove<Component>(entity);
        }
    } else if (registry.has<Component>(entity)) {
        registry.get<Component>(entity) = *value;
    } else {
        registry.emplace<Component>(entity, *value);
    }
}

[[nodiscard]] bool valid_or_null(const ecs::Registry& registry, ecs::Entity entity) noexcept {
    return entity == ecs::kNullEntity || registry.valid(entity);
}

// Check every captured identity before replay creates even the first node. A scene change
// outside the history may have already restored one of them.
[[nodiscard]] bool can_restore(const ecs::Registry& registry, const EntitySnapshot& snapshot) {
    if (registry.find(snapshot.guid) != ecs::kNullEntity) {
        return false;
    }
    for (const EntitySnapshot& child : snapshot.children) {
        if (!can_restore(registry, child)) {
            return false;
        }
    }
    return true;
}

// True when making `new_parent` the parent of `entity` would put `entity` above itself.
// The step cap keeps a corrupt (already cyclic) hierarchy from looping forever.
[[nodiscard]] bool would_create_cycle(const ecs::Registry& registry, ecs::Entity entity,
                                      ecs::Entity new_parent) {
    constexpr int kMaxDepth = 100000;
    ecs::Entity cursor = new_parent;
    for (int step = 0; step < kMaxDepth && registry.valid(cursor); ++step) {
        if (cursor == entity) {
            return true;
        }
        if (!registry.has<world::Parent>(cursor)) {
            return false;
        }
        cursor = registry.get<world::Parent>(cursor).parent;
    }
    return false;
}

[[nodiscard]] std::size_t snapshot_bytes(const EntitySnapshot& snapshot) {
    std::size_t bytes = sizeof(EntitySnapshot) + snapshot.components.dump().size();
    for (const EntitySnapshot& child : snapshot.children) {
        bytes += snapshot_bytes(child);
    }
    return bytes;
}

// The heights and weights a terrain entry holds (its settings are a fixed-size part of the entry).
[[nodiscard]] std::size_t terrain_bytes(const std::optional<world::Terrain>& terrain) noexcept {
    if (!terrain.has_value()) {
        return 0;
    }
    return (terrain->heights.size() * sizeof(std::uint16_t)) + terrain->weights.size();
}

// The instances and parts a vegetation entry holds (an estimate of its variable part).
[[nodiscard]] std::size_t
vegetation_bytes(const std::optional<world::Vegetation>& vegetation) noexcept {
    if (!vegetation.has_value()) {
        return 0;
    }
    std::size_t bytes = vegetation->instances.size() * sizeof(world::PlantInstance);
    for (const world::PlantType& type : vegetation->plant_types) {
        bytes += sizeof(world::PlantType) + type.name.size() +
                 (type.parts.size() * sizeof(world::PlantPart));
    }
    return bytes;
}

// Whether every change of `plants` can be written: no change, or a live vegetation holding each
// index.
[[nodiscard]] bool plant_heights_ready(const ecs::Registry& registry,
                                       const std::vector<PlantHeightChange>& changes,
                                       ecs::Entity vegetation) {
    if (changes.empty()) {
        return true;
    }
    if (!registry.valid(vegetation) || !registry.has<world::Vegetation>(vegetation)) {
        return false;
    }
    const std::size_t count = registry.get<world::Vegetation>(vegetation).instances.size();
    return std::ranges::all_of(changes,
                               [count](const PlantHeightChange& c) { return c.index < count; });
}

void write_plant_heights(ecs::Registry& registry, const std::vector<PlantHeightChange>& changes,
                         ecs::Entity vegetation, bool undoing) {
    if (changes.empty()) {
        return;
    }
    std::vector<world::PlantInstance>& instances =
        registry.get<world::Vegetation>(vegetation).instances;
    for (const PlantHeightChange& change : changes) {
        instances[change.index].position[1] = undoing ? change.before : change.after;
    }
}

void rewrite_snapshot(EntitySnapshot& snapshot,
                      const std::unordered_map<std::uint64_t, ecs::Entity>& map) {
    if (const auto found = map.find(entity_key(snapshot.origin)); found != map.end()) {
        snapshot.origin = found->second;
    }
    for (EntitySnapshot& child : snapshot.children) {
        rewrite_snapshot(child, map);
    }
}

} // namespace

PhysicsState capture_physics(const ecs::Registry& registry, ecs::Entity entity) {
    PhysicsState state;
    if (!registry.valid(entity)) {
        return state;
    }
    if (registry.has<world::RigidBody>(entity)) {
        state.rigid_body = registry.get<world::RigidBody>(entity);
    }
    if (registry.has<world::Collider>(entity)) {
        state.collider = registry.get<world::Collider>(entity);
    }
    if (registry.has<world::CharacterController>(entity)) {
        state.character_controller = registry.get<world::CharacterController>(entity);
    }
    if (registry.has<world::Camera>(entity)) {
        state.camera = registry.get<world::Camera>(entity);
    }
    return state;
}

void apply_physics(ecs::Registry& registry, ecs::Entity entity, const PhysicsState& state) {
    write_optional(registry, entity, state.rigid_body);
    write_optional(registry, entity, state.collider);
    write_optional(registry, entity, state.character_controller);
    write_optional(registry, entity, state.camera);
}

bool same_physics(const PhysicsState& a, const PhysicsState& b) noexcept {
    const bool bodies_equal =
        a.rigid_body.has_value() == b.rigid_body.has_value() &&
        (!a.rigid_body.has_value() || same_rigid_body(*a.rigid_body, *b.rigid_body));
    return bodies_equal && a.collider == b.collider &&
           a.character_controller == b.character_controller && a.camera == b.camera;
}

world::Terrain terrain_settings(const world::Terrain& terrain) {
    world::Terrain settings;
    apply_terrain_settings(settings, terrain);
    settings.sample_count = terrain.sample_count;
    return settings;
}

void apply_terrain_settings(world::Terrain& target, const world::Terrain& settings) {
    target.spacing = settings.spacing;
    target.height_scale = settings.height_scale;
    target.layers = settings.layers;
    target.rules = settings.rules;
    target.generator = settings.generator;
}

EditHistory::EditHistory(EditHistoryLimits limits) : limits_(limits) {}

void EditHistory::finish_interactions(const ecs::Registry& registry) {
    end_transform_edit(registry);
    end_light_edit(registry);
    end_physics_edit(registry);
    end_terrain_edit(registry);
    end_vegetation_edit(registry);
    end_material_edit();
    end_environment_edit();
}

void EditHistory::record_transform(ecs::Entity entity, const world::Transform& before,
                                   const world::Transform& after) {
    if (same_transform(before, after)) {
        return;
    }
    record_exact_transform(entity, before, after);
}

void EditHistory::record_exact_transform(ecs::Entity entity, const world::Transform& before,
                                         const world::Transform& after) {
    if (before.position == after.position && before.rotation == after.rotation &&
        before.scale == after.scale) {
        return;
    }
    push(TransformEdit{.entity = entity, .before = before, .after = after});
}

void EditHistory::record_mesh_renderer(ecs::Entity entity, const world::MeshRenderer& before,
                                       const world::MeshRenderer& after) {
    if (before.mesh == after.mesh && before.first_index == after.first_index) {
        return;
    }
    push(MeshRendererEdit{.entity = entity, .before = before, .after = after});
}

void EditHistory::record_name(ecs::Entity entity, std::optional<std::string> before,
                              std::optional<std::string> after) {
    if (before == after) {
        return;
    }
    push(NameEdit{.entity = entity, .before = std::move(before), .after = std::move(after)});
}

void EditHistory::record_reparent(ecs::Entity entity, const ParentSlot& before,
                                  const ParentSlot& after) {
    if (before == after) {
        return;
    }
    push(ReparentEdit{.entity = entity, .before = before, .after = after});
}

void EditHistory::begin_transform_edit(const ecs::Registry& registry, ecs::Entity entity) {
    if (registry.valid(entity) && registry.has<world::Transform>(entity)) {
        begin_transform_edit(registry, entity, registry.get<world::Transform>(entity));
    } else {
        end_transform_edit(registry);
    }
}

void EditHistory::begin_transform_edit(const ecs::Registry& registry, ecs::Entity entity,
                                       const world::Transform& before) {
    finish_interactions(registry);
    if (registry.valid(entity) && registry.has<world::Transform>(entity)) {
        open_edit_ = OpenTransformEdit{.entity = entity, .before = before};
    }
}

void EditHistory::end_transform_edit(const ecs::Registry& registry) {
    if (!open_edit_.has_value()) {
        return;
    }
    const OpenTransformEdit open = *open_edit_;
    open_edit_.reset();
    if (registry.valid(open.entity) && registry.has<world::Transform>(open.entity)) {
        record_transform(open.entity, open.before, registry.get<world::Transform>(open.entity));
    }
}

void EditHistory::cancel_transform_edit() noexcept {
    open_edit_.reset();
}

bool EditHistory::transform_edit_open() const noexcept {
    return open_edit_.has_value();
}

void EditHistory::record_light(ecs::Entity entity, const world::Light& before,
                               const world::Light& after) {
    if (same_light(before, after)) {
        return;
    }
    push(LightEdit{.entity = entity, .before = before, .after = after});
}

void EditHistory::begin_light_edit(const ecs::Registry& registry, ecs::Entity entity) {
    if (registry.valid(entity) && registry.has<world::Light>(entity)) {
        begin_light_edit(registry, entity, registry.get<world::Light>(entity));
    } else {
        end_light_edit(registry);
    }
}

void EditHistory::begin_light_edit(const ecs::Registry& registry, ecs::Entity entity,
                                   const world::Light& before) {
    finish_interactions(registry);
    if (registry.valid(entity) && registry.has<world::Light>(entity)) {
        open_light_edit_ = OpenLightEdit{.entity = entity, .before = before};
    }
}

void EditHistory::end_light_edit(const ecs::Registry& registry) {
    if (!open_light_edit_.has_value()) {
        return;
    }
    const OpenLightEdit open = *open_light_edit_;
    open_light_edit_.reset();
    if (registry.valid(open.entity) && registry.has<world::Light>(open.entity)) {
        record_light(open.entity, open.before, registry.get<world::Light>(open.entity));
    }
}

void EditHistory::cancel_light_edit() noexcept {
    open_light_edit_.reset();
}

bool EditHistory::light_edit_open() const noexcept {
    return open_light_edit_.has_value();
}

void EditHistory::record_physics(ecs::Entity entity, const PhysicsState& before,
                                 const PhysicsState& after) {
    if (same_physics(before, after)) {
        return;
    }
    push(PhysicsEdit{.entity = entity, .before = before, .after = after});
}

void EditHistory::begin_physics_edit(const ecs::Registry& registry, ecs::Entity entity) {
    if (registry.valid(entity)) {
        begin_physics_edit(registry, entity, capture_physics(registry, entity));
    } else {
        end_physics_edit(registry);
    }
}

void EditHistory::begin_physics_edit(const ecs::Registry& registry, ecs::Entity entity,
                                     const PhysicsState& before) {
    finish_interactions(registry);
    if (registry.valid(entity)) {
        open_physics_edit_ = OpenPhysicsEdit{.entity = entity, .before = before};
    }
}

void EditHistory::end_physics_edit(const ecs::Registry& registry) {
    if (!open_physics_edit_.has_value()) {
        return;
    }
    const OpenPhysicsEdit open = *open_physics_edit_;
    open_physics_edit_.reset();
    if (registry.valid(open.entity)) {
        record_physics(open.entity, open.before, capture_physics(registry, open.entity));
    }
}

void EditHistory::cancel_physics_edit() noexcept {
    open_physics_edit_.reset();
}

bool EditHistory::physics_edit_open() const noexcept {
    return open_physics_edit_.has_value();
}

void EditHistory::record_terrain(ecs::Entity entity, std::optional<world::Terrain> before,
                                 std::optional<world::Terrain> after) {
    if (before == after) {
        return;
    }
    push(TerrainEdit{.entity = entity,
                     .before = std::move(before),
                     .after = std::move(after),
                     .settings_only = false,
                     .plants = {}});
}

void EditHistory::record_terrain_heights(ecs::Entity entity, std::uint32_t sample_count,
                                         TerrainSampleRect rect, std::vector<std::uint16_t> before,
                                         std::vector<std::uint16_t> after) {
    if (rect.empty() || before.size() != rect.samples() || after.size() != rect.samples() ||
        before == after) {
        return;
    }
    push(TerrainHeightsEdit{.entity = entity,
                            .sample_count = sample_count,
                            .rect = rect,
                            .before = std::move(before),
                            .after = std::move(after),
                            .plants = {}});
}

void EditHistory::record_terrain_weights(ecs::Entity entity, std::uint32_t sample_count,
                                         TerrainSampleRect rect, std::vector<std::uint8_t> before,
                                         std::vector<std::uint8_t> after) {
    const std::size_t bytes = rect.samples() * world::kTerrainLayerCount;
    if (rect.empty() || before.size() != bytes || after.size() != bytes || before == after) {
        return;
    }
    push(TerrainWeightsEdit{.entity = entity,
                            .sample_count = sample_count,
                            .rect = rect,
                            .before = std::move(before),
                            .after = std::move(after)});
}

void EditHistory::record_terrain_settings(ecs::Entity entity, const world::Terrain& before,
                                          const world::Terrain& after) {
    world::Terrain settings_before = terrain_settings(before);
    world::Terrain settings_after = terrain_settings(after);
    if (settings_before == settings_after) {
        return;
    }
    push(TerrainEdit{.entity = entity,
                     .before = std::move(settings_before),
                     .after = std::move(settings_after),
                     .settings_only = true,
                     .plants = {}});
}

void EditHistory::begin_terrain_edit(const ecs::Registry& registry, ecs::Entity entity,
                                     const world::Terrain& before) {
    finish_interactions(registry);
    if (registry.valid(entity) && registry.has<world::Terrain>(entity)) {
        open_terrain_edit_ = OpenTerrainEdit{.entity = entity, .before = terrain_settings(before)};
    }
}

void EditHistory::end_terrain_edit(const ecs::Registry& registry) {
    if (!open_terrain_edit_.has_value()) {
        return;
    }
    const OpenTerrainEdit open = std::move(*open_terrain_edit_);
    open_terrain_edit_.reset();
    if (registry.valid(open.entity) && registry.has<world::Terrain>(open.entity)) {
        record_terrain_settings(open.entity, open.before,
                                registry.get<world::Terrain>(open.entity));
    }
}

void EditHistory::cancel_terrain_edit() noexcept {
    open_terrain_edit_.reset();
}

bool EditHistory::terrain_edit_open() const noexcept {
    return open_terrain_edit_.has_value();
}

void EditHistory::attach_plant_heights(ecs::Entity vegetation,
                                       std::vector<PlantHeightChange> changes) {
    if (changes.empty() || undo_stack_.empty() || !redo_stack_.empty()) {
        return;
    }
    Stored& newest = undo_stack_.back();
    PlantHeights* plants =
        std::visit(Overloaded{
                       [](TerrainEdit& edit) -> PlantHeights* { return &edit.plants; },

                       [](TerrainHeightsEdit& edit) -> PlantHeights* { return &edit.plants; },
                       [](auto&) -> PlantHeights* { return nullptr; },
                   },
                   newest.entry);
    if (plants == nullptr || !plants->changes.empty()) {
        return;
    }
    const std::size_t bytes = changes.size() * sizeof(PlantHeightChange);
    plants->vegetation = vegetation;
    plants->changes = std::move(changes);
    newest.bytes += bytes;
    undo_bytes_ += bytes;
}

world::Vegetation vegetation_settings(const world::Vegetation& vegetation) {
    world::Vegetation settings;
    apply_vegetation_settings(settings, vegetation);
    return settings;
}

void apply_vegetation_settings(world::Vegetation& target, const world::Vegetation& settings) {
    target.plant_types = settings.plant_types;
    target.grass = settings.grass;
}

void EditHistory::record_vegetation(ecs::Entity entity, std::optional<world::Vegetation> before,
                                    std::optional<world::Vegetation> after) {
    if (before == after) {
        return;
    }
    push(VegetationEdit{.entity = entity, .before = std::move(before), .after = std::move(after)});
}

void EditHistory::record_vegetation_settings(ecs::Entity entity, const world::Vegetation& before,
                                             const world::Vegetation& after) {
    world::Vegetation settings_before = vegetation_settings(before);
    world::Vegetation settings_after = vegetation_settings(after);
    if (settings_before == settings_after) {
        return;
    }
    push(VegetationEdit{.entity = entity,
                        .before = std::move(settings_before),
                        .after = std::move(settings_after),
                        .settings_only = true});
}

void EditHistory::begin_vegetation_edit(const ecs::Registry& registry, ecs::Entity entity,
                                        const world::Vegetation& before) {
    finish_interactions(registry);
    if (registry.valid(entity) && registry.has<world::Vegetation>(entity)) {
        open_vegetation_edit_ =
            OpenVegetationEdit{.entity = entity, .before = vegetation_settings(before)};
    }
}

void EditHistory::end_vegetation_edit(const ecs::Registry& registry) {
    if (!open_vegetation_edit_.has_value()) {
        return;
    }
    const OpenVegetationEdit open = std::move(*open_vegetation_edit_);
    open_vegetation_edit_.reset();
    if (registry.valid(open.entity) && registry.has<world::Vegetation>(open.entity)) {
        record_vegetation_settings(open.entity, open.before,
                                   registry.get<world::Vegetation>(open.entity));
    }
}

void EditHistory::cancel_vegetation_edit() noexcept {
    open_vegetation_edit_.reset();
}

bool EditHistory::vegetation_edit_open() const noexcept {
    return open_vegetation_edit_.has_value();
}

void EditHistory::record_vegetation_instances(ecs::Entity entity,
                                              const std::vector<world::PlantInstance>& before,
                                              const std::vector<world::PlantInstance>& after) {
    if (before == after) {
        return;
    }
    // The instances of `before` that `after` keeps are matched in order; the rest were removed,
    // and what follows the last kept one in `after` was appended. Rebuilding is exact whatever the
    // match picks among equal instances.
    VegetationInstancesEdit edit{.entity = entity,
                                 .before_count = before.size(),
                                 .removed_indices = {},
                                 .removed = {},
                                 .added = {}};
    std::size_t kept = 0;
    for (std::size_t i = 0; i < before.size(); ++i) {
        if (kept < after.size() && before[i] == after[kept]) {
            ++kept;
        } else {
            edit.removed_indices.push_back(static_cast<std::uint32_t>(i));
            edit.removed.push_back(before[i]);
        }
    }
    edit.added.assign(after.begin() + static_cast<std::ptrdiff_t>(kept), after.end());
    push(std::move(edit));
}

void EditHistory::set_material_applier(MaterialApplier* applier) noexcept {
    material_applier_ = applier;
}

void EditHistory::record_material_assignment(ecs::Entity entity, const core::AssetId& before,
                                             const core::AssetId& after) {
    if (before == after) {
        return;
    }
    push(MaterialAssignmentEdit{.entity = entity, .before = before, .after = after});
}

void EditHistory::record_material(const core::AssetId& material,
                                  const assets::MaterialAsset& before,
                                  const assets::MaterialAsset& after) {
    if (before == after) {
        return;
    }
    push(MaterialEdit{.material = material, .before = before, .after = after});
}

void EditHistory::begin_material_edit(const ecs::Registry& registry,
                                      const core::AssetId& material) {
    const std::optional<assets::MaterialAsset> current =
        material_applier_ != nullptr ? material_applier_->current(material) : std::nullopt;
    if (current.has_value()) {
        begin_material_edit(registry, material, *current);
    } else {
        end_material_edit();
    }
}

template <typename Edit, typename Value>
void EditHistory::record_scene_setting(const Value& before, const Value& after) {
    if (before == after) {
        return;
    }
    if (environment_open_ && environment_entry_live_ && !undo_stack_.empty()) {
        // The open interaction's entry is still the newest: extend it instead of pushing.
        auto* entry = std::get_if<Edit>(&undo_stack_.back().entry);
        if (entry != nullptr) {
            entry->after = after;
            undo_stack_.back().state = ++last_state_;
            if (entry->before == entry->after) {
                // A drag that came back to where it started leaves nothing to undo.
                undo_bytes_ -= undo_stack_.back().bytes;
                undo_stack_.pop_back();
                environment_entry_live_ = false;
            }
            return;
        }
    }
    push(Edit{.before = before, .after = after});
    environment_entry_live_ = environment_open_;
}

void EditHistory::record_environment(const std::optional<world::EnvironmentSettings>& before,
                                     const std::optional<world::EnvironmentSettings>& after) {
    record_scene_setting<EnvironmentEdit>(before, after);
}

void EditHistory::record_exposure(const world::ExposureSettings& before,
                                  const world::ExposureSettings& after) {
    record_scene_setting<ExposureEdit>(before, after);
}

void EditHistory::record_sky(const std::optional<world::SkySettings>& before,
                             const std::optional<world::SkySettings>& after) {
    record_scene_setting<SkyEdit>(before, after);
}

void EditHistory::record_fog(const std::optional<world::FogSettings>& before,
                             const std::optional<world::FogSettings>& after) {
    record_scene_setting<FogEdit>(before, after);
}

void EditHistory::record_wind(const world::WindSettings& before, const world::WindSettings& after) {
    record_scene_setting<WindEdit>(before, after);
}

void EditHistory::begin_environment_edit(const ecs::Registry& registry) {
    finish_interactions(registry);
    environment_open_ = true;
}

void EditHistory::end_environment_edit() noexcept {
    environment_open_ = false;
    environment_entry_live_ = false;
}

bool EditHistory::environment_edit_open() const noexcept {
    return environment_open_;
}

void EditHistory::begin_material_edit(const ecs::Registry& registry, const core::AssetId& material,
                                      const assets::MaterialAsset& before) {
    finish_interactions(registry);
    open_material_edit_ = OpenMaterialEdit{.material = material, .before = before};
}

void EditHistory::end_material_edit() {
    if (!open_material_edit_.has_value()) {
        return;
    }
    const OpenMaterialEdit open = *open_material_edit_;
    open_material_edit_.reset();
    if (material_applier_ == nullptr) {
        return;
    }
    if (const std::optional<assets::MaterialAsset> now =
            material_applier_->current(open.material)) {
        record_material(open.material, open.before, *now);
    }
}

void EditHistory::cancel_material_edit() noexcept {
    open_material_edit_.reset();
}

bool EditHistory::material_edit_open() const noexcept {
    return open_material_edit_.has_value();
}

ecs::Entity EditHistory::create(scene_io::Scene& current_scene, SelectionState& selection,
                                ecs::Entity parent) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity created = create_entity(current_scene, parent);
    selection.select(registry, created);
    push(InsertEdit{.root = created,
                    .snapshot = capture_subtree(registry, created),
                    .slot = parent_slot(registry, created)});
    return created;
}

ecs::Entity EditHistory::create_light(scene_io::Scene& current_scene, SelectionState& selection,
                                      ecs::Entity parent, world::LightType type) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity created = editor::create_light(current_scene, parent, type);
    selection.select(registry, created);
    push(InsertEdit{.root = created,
                    .snapshot = capture_subtree(registry, created),
                    .slot = parent_slot(registry, created)});
    return created;
}

bool EditHistory::erase(scene_io::Scene& current_scene, SelectionState& selection,
                        ecs::Entity entity) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(entity)) {
        return false;
    }
    // Everything the undo needs is read before the entity is destroyed.
    DeleteEdit edit{.entity = entity,
                    .snapshot = capture_entity(registry, entity),
                    .slot = parent_slot(registry, entity),
                    .children = {}};
    if (registry.has<world::Children>(entity)) {
        edit.children = registry.get<world::Children>(entity).children;
    }
    const bool was_selected = selection.selected(registry) == entity;
    static_cast<void>(delete_entity(current_scene, entity));
    if (was_selected) {
        selection.clear();
    }
    push(std::move(edit));
    return true;
}

bool EditHistory::reparent(scene_io::Scene& current_scene, ecs::Entity entity,
                           ecs::Entity new_parent) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(entity) ||
        (new_parent != ecs::kNullEntity &&
         (!registry.valid(new_parent) || would_create_cycle(registry, entity, new_parent)))) {
        return false;
    }
    const ParentSlot before = parent_slot(registry, entity);
    place_child(
        current_scene, entity,
        ParentSlot{.parent = new_parent, .index = std::numeric_limits<std::uint32_t>::max()});
    record_reparent(entity, before, parent_slot(registry, entity));
    return true;
}

ecs::Entity EditHistory::duplicate(scene_io::Scene& current_scene, SelectionState& selection,
                                   ecs::Entity source) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity copy = duplicate_entity(current_scene, selection, source);
    if (copy == ecs::kNullEntity) {
        return ecs::kNullEntity;
    }
    push(InsertEdit{.root = copy,
                    .snapshot = capture_subtree(registry, copy),
                    .slot = parent_slot(registry, copy)});
    return copy;
}

ecs::Entity EditHistory::insert_subtree(scene_io::Scene& current_scene, SelectionState& selection,
                                        const EntitySnapshot& snapshot, ecs::Entity parent) {
    if (snapshot.components.empty() && snapshot.children.empty()) {
        return ecs::kNullEntity;
    }
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity root = instantiate_subtree(current_scene, snapshot, parent);
    selection.select(registry, root);
    // Captured from the live entities (not the argument), so the stored origins are the real
    // handles that later edits and undo/redo rewrite, exactly as for create and duplicate.
    push(InsertEdit{.root = root,
                    .snapshot = capture_subtree(registry, root),
                    .slot = parent_slot(registry, root)});
    return root;
}

bool EditHistory::undo(scene_io::Scene& current_scene, SelectionState& selection) {
    return replay(current_scene, selection, true);
}

bool EditHistory::redo(scene_io::Scene& current_scene, SelectionState& selection) {
    return replay(current_scene, selection, false);
}

void EditHistory::clear() noexcept {
    undo_stack_.clear();
    redo_stack_.clear();
    undo_bytes_ = 0;
    open_edit_.reset();
    open_light_edit_.reset();
    open_physics_edit_.reset();
    open_terrain_edit_.reset();
    open_vegetation_edit_.reset();
    open_material_edit_.reset();
    environment_open_ = false;
    environment_entry_live_ = false;
    base_ = ++last_state_;
}

void EditHistory::push(Entry entry) {
    ++pushes_;
    redo_stack_.clear();             // a new edit after an undo starts a new branch
    environment_entry_live_ = false; // the newest entry is not the open interaction's any more
    Stored stored{.entry = std::move(entry), .bytes = sizeof(Stored), .state = ++last_state_};
    stored.bytes += std::visit(
        Overloaded{
            [](const TransformEdit&) -> std::size_t { return 0; },
            [](const MeshRendererEdit&) -> std::size_t { return 0; },
            [](const NameEdit& edit) -> std::size_t {
                return edit.before.value_or("").size() + edit.after.value_or("").size();
            },
            [](const ReparentEdit&) -> std::size_t { return 0; },
            [](const LightEdit&) -> std::size_t { return 0; },
            [](const MaterialAssignmentEdit&) -> std::size_t { return 0; },
            [](const MaterialEdit&) -> std::size_t { return 0; },
            [](const EnvironmentEdit&) -> std::size_t { return 0; },
            [](const ExposureEdit&) -> std::size_t { return 0; },
            [](const SkyEdit&) -> std::size_t { return 0; },
            [](const FogEdit&) -> std::size_t { return 0; },
            [](const WindEdit&) -> std::size_t { return 0; },
            [](const PhysicsEdit&) -> std::size_t { return 0; },
            [](const TerrainEdit& edit) -> std::size_t {
                return terrain_bytes(edit.before) + terrain_bytes(edit.after) +
                       (edit.plants.changes.size() * sizeof(PlantHeightChange));
            },
            [](const TerrainHeightsEdit& edit) -> std::size_t {
                return ((edit.before.size() + edit.after.size()) * sizeof(std::uint16_t)) +
                       (edit.plants.changes.size() * sizeof(PlantHeightChange));
            },
            [](const VegetationEdit& edit) -> std::size_t {
                return vegetation_bytes(edit.before) + vegetation_bytes(edit.after);
            },
            [](const VegetationInstancesEdit& edit) -> std::size_t {
                return (edit.removed.size() + edit.added.size()) * sizeof(world::PlantInstance) +
                       (edit.removed_indices.size() * sizeof(std::uint32_t));
            },
            [](const TerrainWeightsEdit& edit) -> std::size_t {
                return edit.before.size() + edit.after.size();
            },
            [](const InsertEdit& edit) -> std::size_t { return snapshot_bytes(edit.snapshot); },
            [](const DeleteEdit& edit) -> std::size_t {
                return snapshot_bytes(edit.snapshot) + edit.children.size() * sizeof(ecs::Entity);
            },
        },
        stored.entry);
    undo_bytes_ += stored.bytes;
    undo_stack_.push_back(std::move(stored));

    // Oldest first; the newest entry always stays, even when it alone exceeds the byte bound.
    while (undo_stack_.size() > 1 &&
           (undo_stack_.size() > limits_.max_entries || undo_bytes_ > limits_.max_bytes)) {
        undo_bytes_ -= undo_stack_.front().bytes;
        base_ = undo_stack_.front().state;
        undo_stack_.pop_front();
    }
}

bool EditHistory::replay(scene_io::Scene& current_scene, SelectionState& selection, bool undoing) {
    ecs::Registry& registry = current_scene.registry();
    // An interaction still open belongs to the edit about to be replayed.
    finish_interactions(registry);

    if (undoing ? undo_stack_.empty() : redo_stack_.empty()) {
        return false;
    }
    Stored& stored = undoing ? undo_stack_.back() : redo_stack_.back();

    std::vector<HandleRemap> remap;
    // Each branch checks every entity it needs before it mutates anything, so a failed
    // precondition leaves the scene untouched.
    const bool applied = std::visit(
        Overloaded{
            [&](TransformEdit& edit) {
                if (!registry.valid(edit.entity) || !registry.has<world::Transform>(edit.entity)) {
                    return false;
                }
                registry.get<world::Transform>(edit.entity) = undoing ? edit.before : edit.after;
                selection.select(registry, edit.entity);
                return true;
            },
            [&](MeshRendererEdit& edit) {
                if (!registry.has<world::MeshRenderer>(edit.entity)) {
                    return false;
                }
                registry.get<world::MeshRenderer>(edit.entity) = undoing ? edit.before : edit.after;
                selection.select(registry, edit.entity);
                return true;
            },
            [&](NameEdit& edit) {
                if (!registry.valid(edit.entity)) {
                    return false;
                }
                const std::optional<std::string>& value = undoing ? edit.before : edit.after;
                static_cast<void>(set_entity_name(registry, edit.entity, value.value_or("")));
                selection.select(registry, edit.entity);
                return true;
            },
            [&](LightEdit& edit) {
                if (!registry.valid(edit.entity) || !registry.has<world::Light>(edit.entity)) {
                    return false;
                }
                registry.get<world::Light>(edit.entity) = undoing ? edit.before : edit.after;
                selection.select(registry, edit.entity);
                return true;
            },
            [&](PhysicsEdit& edit) {
                if (!registry.valid(edit.entity)) {
                    return false;
                }
                apply_physics(registry, edit.entity, undoing ? edit.before : edit.after);
                selection.select(registry, edit.entity);
                return true;
            },
            [&](TerrainEdit& edit) {
                if (!registry.valid(edit.entity) ||
                    !plant_heights_ready(registry, edit.plants.changes, edit.plants.vegetation)) {
                    return false;
                }
                const std::optional<world::Terrain>& target = undoing ? edit.before : edit.after;
                if (edit.settings_only) {
                    if (!target.has_value() || !registry.has<world::Terrain>(edit.entity)) {
                        return false;
                    }
                    apply_terrain_settings(registry.get<world::Terrain>(edit.entity), *target);
                } else {
                    write_optional(registry, edit.entity, target);
                }
                write_plant_heights(registry, edit.plants.changes, edit.plants.vegetation, undoing);
                selection.select(registry, edit.entity);
                return true;
            },
            [&](TerrainHeightsEdit& edit) {
                if (!registry.valid(edit.entity) || !registry.has<world::Terrain>(edit.entity) ||
                    !plant_heights_ready(registry, edit.plants.changes, edit.plants.vegetation)) {
                    return false;
                }
                world::Terrain& terrain = registry.get<world::Terrain>(edit.entity);
                const std::size_t n = terrain.sample_count;
                if (terrain.sample_count != edit.sample_count || terrain.heights.size() != n * n ||
                    std::size_t{edit.rect.x} + edit.rect.width > n ||
                    std::size_t{edit.rect.z} + edit.rect.depth > n) {
                    return false;
                }
                const std::vector<std::uint16_t>& source = undoing ? edit.before : edit.after;
                for (std::uint32_t row = 0; row < edit.rect.depth; ++row) {
                    const auto from = source.begin() + static_cast<std::ptrdiff_t>(
                                                           std::size_t{row} * edit.rect.width);
                    std::copy(from, from + edit.rect.width,
                              terrain.heights.begin() +
                                  static_cast<std::ptrdiff_t>(
                                      ((std::size_t{edit.rect.z} + row) * n) + edit.rect.x));
                }
                write_plant_heights(registry, edit.plants.changes, edit.plants.vegetation, undoing);
                selection.select(registry, edit.entity);
                return true;
            },
            [&](VegetationEdit& edit) {
                if (!registry.valid(edit.entity)) {
                    return false;
                }
                const std::optional<world::Vegetation>& target = undoing ? edit.before : edit.after;
                if (edit.settings_only) {
                    if (!target.has_value() || !registry.has<world::Vegetation>(edit.entity)) {
                        return false;
                    }
                    apply_vegetation_settings(registry.get<world::Vegetation>(edit.entity),
                                              *target);
                } else {
                    write_optional(registry, edit.entity, target);
                }
                selection.select(registry, edit.entity);
                return true;
            },
            [&](VegetationInstancesEdit& edit) {
                if (!registry.valid(edit.entity) || !registry.has<world::Vegetation>(edit.entity)) {
                    return false;
                }
                std::vector<world::PlantInstance>& instances =
                    registry.get<world::Vegetation>(edit.entity).instances;
                const std::size_t kept = edit.before_count - edit.removed.size();
                if (undoing) {
                    if (instances.size() != kept + edit.added.size()) {
                        return false;
                    }
                    // The kept ones in order, the removed ones back at their indices.
                    std::vector<world::PlantInstance> rebuilt;
                    rebuilt.reserve(edit.before_count);
                    std::size_t next_kept = 0;
                    std::size_t next_removed = 0;
                    for (std::size_t i = 0; i < edit.before_count; ++i) {
                        if (next_removed < edit.removed_indices.size() &&
                            edit.removed_indices[next_removed] == i) {
                            rebuilt.push_back(edit.removed[next_removed++]);
                        } else {
                            rebuilt.push_back(instances[next_kept++]);
                        }
                    }
                    instances = std::move(rebuilt);
                } else {
                    if (instances.size() != edit.before_count) {
                        return false;
                    }
                    std::vector<world::PlantInstance> rebuilt;
                    rebuilt.reserve(kept + edit.added.size());
                    std::size_t next_removed = 0;
                    for (std::size_t i = 0; i < instances.size(); ++i) {
                        if (next_removed < edit.removed_indices.size() &&
                            edit.removed_indices[next_removed] == i) {
                            ++next_removed;
                        } else {
                            rebuilt.push_back(instances[i]);
                        }
                    }
                    rebuilt.insert(rebuilt.end(), edit.added.begin(), edit.added.end());
                    instances = std::move(rebuilt);
                }
                selection.select(registry, edit.entity);
                return true;
            },
            [&](TerrainWeightsEdit& edit) {
                if (!registry.valid(edit.entity) || !registry.has<world::Terrain>(edit.entity)) {
                    return false;
                }
                world::Terrain& terrain = registry.get<world::Terrain>(edit.entity);
                constexpr std::size_t kLayers = world::kTerrainLayerCount;
                const std::size_t n = terrain.sample_count;
                if (terrain.sample_count != edit.sample_count ||
                    terrain.weights.size() != n * n * kLayers ||
                    std::size_t{edit.rect.x} + edit.rect.width > n ||
                    std::size_t{edit.rect.z} + edit.rect.depth > n) {
                    return false;
                }
                const std::vector<std::uint8_t>& source = undoing ? edit.before : edit.after;
                const std::size_t row_bytes = std::size_t{edit.rect.width} * kLayers;
                for (std::uint32_t row = 0; row < edit.rect.depth; ++row) {
                    const auto from =
                        source.begin() + static_cast<std::ptrdiff_t>(std::size_t{row} * row_bytes);
                    std::copy(
                        from, from + static_cast<std::ptrdiff_t>(row_bytes),
                        terrain.weights.begin() +
                            static_cast<std::ptrdiff_t>(
                                (((std::size_t{edit.rect.z} + row) * n) + edit.rect.x) * kLayers));
                }
                selection.select(registry, edit.entity);
                return true;
            },
            [&](MaterialAssignmentEdit& edit) {
                if (!registry.valid(edit.entity)) {
                    return false;
                }
                const core::AssetId& target = undoing ? edit.before : edit.after;
                if (target.is_null()) {
                    if (registry.has<world::MaterialRef>(edit.entity)) {
                        registry.remove<world::MaterialRef>(edit.entity);
                    }
                } else if (registry.has<world::MaterialRef>(edit.entity)) {
                    registry.get<world::MaterialRef>(edit.entity).material = target;
                } else {
                    registry.emplace<world::MaterialRef>(edit.entity,
                                                         world::MaterialRef{.material = target});
                }
                selection.select(registry, edit.entity);
                return true;
            },
            [&](MaterialEdit& edit) {
                // A failed apply leaves the material unchanged (MaterialApplier::apply).
                return material_applier_ != nullptr &&
                       material_applier_->apply(edit.material, undoing ? edit.before : edit.after);
            },
            [&](EnvironmentEdit& edit) {
                current_scene.set_environment(undoing ? edit.before : edit.after);
                return true;
            },
            [&](ExposureEdit& edit) {
                current_scene.set_exposure(undoing ? edit.before : edit.after);
                return true;
            },
            [&](SkyEdit& edit) {
                current_scene.set_sky(undoing ? edit.before : edit.after);
                return true;
            },
            [&](FogEdit& edit) {
                current_scene.set_fog(undoing ? edit.before : edit.after);
                return true;
            },
            [&](WindEdit& edit) {
                current_scene.set_wind(undoing ? edit.before : edit.after);
                return true;
            },
            [&](ReparentEdit& edit) {
                const ParentSlot& target = undoing ? edit.before : edit.after;
                if (!registry.valid(edit.entity) || !valid_or_null(registry, target.parent) ||
                    target.parent == edit.entity ||
                    would_create_cycle(registry, edit.entity, target.parent)) {
                    return false;
                }
                place_child(current_scene, edit.entity, target);
                selection.select(registry, edit.entity);
                return true;
            },
            [&](InsertEdit& edit) {
                if (undoing) {
                    // The subtree is gone: no entity is affected any more, so nothing stays
                    // selected (the ADR's "else clears"), whatever was selected before.
                    const bool removed = destroy_subtree(current_scene, edit.root);
                    if (removed) {
                        selection.clear();
                    }
                    return removed;
                }
                if (!valid_or_null(registry, edit.slot.parent) ||
                    !can_restore(registry, edit.snapshot)) {
                    return false;
                }
                const ecs::Entity created = restore_subtree(current_scene, edit.snapshot, remap);
                place_child(current_scene, created, edit.slot);
                selection.select(registry, created);
                return true;
            },
            [&](DeleteEdit& edit) {
                if (!undoing) {
                    const bool removed = delete_entity(current_scene, edit.entity);
                    if (removed) {
                        selection.clear();
                    }
                    return removed;
                }
                bool ready = valid_or_null(registry, edit.slot.parent);
                for (const ecs::Entity child : edit.children) {
                    ready = ready && registry.valid(child) && child != edit.slot.parent;
                }
                if (!ready || !can_restore(registry, edit.snapshot)) {
                    return false;
                }
                // Recreated as a root first so the original children can be adopted before
                // the entity takes its sibling position (the children were appended to the
                // grandparent when it was deleted and must not count as siblings).
                const ecs::Entity restored = restore_subtree(current_scene, edit.snapshot, remap);
                for (const ecs::Entity child : edit.children) {
                    current_scene.set_parent(child, restored);
                }
                place_child(current_scene, restored, edit.slot);
                selection.select(registry, restored);
                return true;
            },
        },
        stored.entry);

    if (!applied) {
        AURORE_LOG_ERROR("Editor",
                         "Edit history: an entry could not be replayed at {} (its entities are no "
                         "longer valid or a material could not be applied); the history is "
                         "cleared and nothing was changed",
                         undoing ? "undo" : "redo");
        clear();
        return false;
    }

    Stored moved = std::move(stored);
    if (undoing) {
        undo_stack_.pop_back();
        undo_bytes_ -= moved.bytes;
        redo_stack_.push_back(std::move(moved));
    } else {
        redo_stack_.pop_back();
        undo_bytes_ += moved.bytes;
        undo_stack_.push_back(std::move(moved));
    }
    rewrite_handles(remap);
    AURORE_LOG_INFO("Editor", "{} applied ({} undo, {} redo remaining)", undoing ? "Undo" : "Redo",
                    undo_stack_.size(), redo_stack_.size());
    return true;
}

void EditHistory::rewrite_handles(const std::vector<HandleRemap>& remap) {
    if (remap.empty()) {
        return;
    }
    std::unordered_map<std::uint64_t, ecs::Entity> map;
    for (const HandleRemap& entry : remap) {
        if (entry.from != ecs::kNullEntity) {
            map[entity_key(entry.from)] = entry.to;
        }
    }
    const auto fix = [&map](ecs::Entity& entity) {
        if (const auto found = map.find(entity_key(entity)); found != map.end()) {
            entity = found->second;
        }
    };
    const auto fix_entry = [&](Entry& entry) {
        std::visit(Overloaded{
                       [&](TransformEdit& edit) { fix(edit.entity); },
                       [&](MeshRendererEdit& edit) { fix(edit.entity); },
                       [&](NameEdit& edit) { fix(edit.entity); },
                       [&](LightEdit& edit) { fix(edit.entity); },
                       [&](PhysicsEdit& edit) { fix(edit.entity); },
                       [&](TerrainEdit& edit) {
                           fix(edit.entity);
                           fix(edit.plants.vegetation);
                       },
                       [&](TerrainHeightsEdit& edit) {
                           fix(edit.entity);
                           fix(edit.plants.vegetation);
                       },
                       [&](TerrainWeightsEdit& edit) { fix(edit.entity); },
                       [&](VegetationEdit& edit) { fix(edit.entity); },
                       [&](VegetationInstancesEdit& edit) { fix(edit.entity); },
                       [&](MaterialAssignmentEdit& edit) { fix(edit.entity); },
                       [](MaterialEdit&) {},
                       [](EnvironmentEdit&) {},
                       [](ExposureEdit&) {},
                       [](SkyEdit&) {},
                       [](FogEdit&) {},
                       [](WindEdit&) {},
                       [&](ReparentEdit& edit) {
                           fix(edit.entity);
                           fix(edit.before.parent);
                           fix(edit.after.parent);
                       },
                       [&](InsertEdit& edit) {
                           fix(edit.root);
                           fix(edit.slot.parent);
                           rewrite_snapshot(edit.snapshot, map);
                       },
                       [&](DeleteEdit& edit) {
                           fix(edit.entity);
                           fix(edit.slot.parent);
                           for (ecs::Entity& child : edit.children) {
                               fix(child);
                           }
                           rewrite_snapshot(edit.snapshot, map);
                       },
                   },
                   entry);
    };
    for (Stored& stored : undo_stack_) {
        fix_entry(stored.entry);
    }
    for (Stored& stored : redo_stack_) {
        fix_entry(stored.entry);
    }
}

} // namespace aurore::editor
