#pragma once

#include <aurore/assets/material_asset.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "entity_ops.hpp"

namespace aurore::editor {

// The resident material store as the history sees it (ADR-0021 section 9): replaces the values
// of a resident material and reads them back. Implemented over the SceneAssets by
// material_authoring.hpp; fakes implement it in tests.
class MaterialApplier {
public:
    virtual ~MaterialApplier() = default;
    // Replaces the material's values; false when it cannot (not resident, a texture that cannot
    // be resolved, a full device table). A false result leaves the material unchanged.
    [[nodiscard]] virtual bool apply(const core::AssetId& material,
                                     const assets::MaterialAsset& values) = 0;
    // The material's current values, nullopt when it is not resident.
    [[nodiscard]] virtual std::optional<assets::MaterialAsset>
    current(const core::AssetId& material) const = 0;
};

class SelectionState;

// The physics and Play components of one entity as the history sees them (ADR-0025 section 7, the
// CharacterController of ADR-0028 section 4 and the Camera of ADR-0029 section 1): nullopt means
// the component is absent. One
// PhysicsEdit holds this state before and after an edit, so adding, removing, a shape change and
// a value edit are all the same kind of entry.
struct PhysicsState {
    std::optional<world::RigidBody> rigid_body;
    std::optional<world::Collider> collider;
    std::optional<world::CharacterController> character_controller;
    std::optional<world::Camera> camera;
};

// The entity's current RigidBody, Collider, CharacterController and Camera (all nullopt for an
// invalid entity).
[[nodiscard]] PhysicsState capture_physics(const ecs::Registry& registry, ecs::Entity entity);

// Writes `state` to a valid entity: each component is replaced, added or removed to match.
void apply_physics(ecs::Registry& registry, ecs::Entity entity, const PhysicsState& state);

// Exact equality (the widgets write exact values; no float noise to forgive).
[[nodiscard]] bool same_physics(const PhysicsState& a, const PhysicsState& b) noexcept;

// A terrain's settings as the history sees them (ADR-0035 section 4, 0037:T003): the component with
// empty heights and weights, so a settings edit costs no data.
[[nodiscard]] world::Terrain terrain_settings(const world::Terrain& terrain);

// Writes every setting of `settings` onto `target` except the sample count, which is bound to the
// size of the data `target` keeps (heights and weights are untouched).
void apply_terrain_settings(world::Terrain& target, const world::Terrain& settings);

// A rectangle of terrain samples (ADR-0035 section 4, 0037:T003a): `width` x `depth` samples from
// sample (x, z); empty when either side is 0.
struct TerrainSampleRect {
    std::uint32_t x = 0;
    std::uint32_t z = 0;
    std::uint32_t width = 0;
    std::uint32_t depth = 0;

    [[nodiscard]] bool empty() const noexcept {
        return width == 0 || depth == 0;
    }
    [[nodiscard]] std::size_t samples() const noexcept {
        return static_cast<std::size_t>(width) * depth;
    }
    bool operator==(const TerrainSampleRect&) const = default;
};

// The vegetation's settings as the history sees them (ADR-0037 section 7, 0038:T004): the component
// without its instances, so a settings edit costs no instance data.
[[nodiscard]] world::Vegetation vegetation_settings(const world::Vegetation& vegetation);

// Writes the plant types and the grass settings of `settings` onto `target`; its instances are
// untouched.
void apply_vegetation_settings(world::Vegetation& target, const world::Vegetation& settings);

// The height of one stored plant before and after a terrain height edit re-snapped it (ADR-0037
// section 4): only the height moves, so only it is held.
struct PlantHeightChange {
    std::uint32_t index = 0;
    float before = 0.0F;
    float after = 0.0F;
    bool operator==(const PlantHeightChange&) const = default;
};

// The two bounds of the undo stack (ADR-0018 section 3): unmeasured initial constants, oldest
// entries are evicted first and the newest entry is always kept, even if it alone exceeds
// `max_bytes`. Tests use small values; the editor uses the defaults.
struct EditHistoryLimits {
    std::size_t max_entries = 256;
    std::size_t max_bytes = static_cast<std::size_t>(16) * 1024 * 1024;
};

// The editor-local, bounded, linear undo/redo history (ADR-0018 section 3, U3). It records
// edits that were already applied (value entries) or applies and records them itself
// (structural entries), and replays them through entity_ops and the shared SelectionState.
//
// Lifetime: entries are plain values (handles, snapshots, strings); nothing points into a
// Scene, Registry, component or asset, and the Scene is passed to every replay. A restored
// entity keeps its GUID but gets a new handle; every handle that referred to the old one
// is rewritten across both stacks at that moment, so a later entry can never resolve to a
// recycled replacement. The editor clears the history when a scene replacement commits
// (load_scene_preserving_selection).
//
// Only the owner of an edit calls record_*/create/erase/duplicate; each mutation has exactly
// one recorder. Not thread-safe (editor main thread only).
class EditHistory {
public:
    explicit EditHistory(EditHistoryLimits limits = {});

    // Value entries: the edit is already applied. An edit whose before and after are equal
    // records nothing. Every recorded edit clears the redo stack.
    void record_transform(ecs::Entity entity, const world::Transform& before,
                          const world::Transform& after);
    // Explicit JSON edits retain even changes inside the gizmo's tolerance.
    void record_exact_transform(ecs::Entity entity, const world::Transform& before,
                                const world::Transform& after);
    void record_mesh_renderer(ecs::Entity entity, const world::MeshRenderer& before,
                              const world::MeshRenderer& after);
    // A name is its normalized text; nullopt means unnamed.
    void record_name(ecs::Entity entity, std::optional<std::string> before,
                     std::optional<std::string> after);
    void record_reparent(ecs::Entity entity, const ParentSlot& before, const ParentSlot& after);

    // Close any pending interaction before applying a separate command. This keeps the
    // command's changes out of the preceding drag or scrub.
    void finish_interactions(const ecs::Registry& registry);

    // Interaction coalescing for transforms (one gizmo drag or Inspector scrub is one entry).
    // begin captures the entity's Transform (or the given value, for a widget that may already
    // have changed it this frame); end records one entry if the Transform changed since, and
    // nothing otherwise (also when the entity is gone). A begin while another interaction is
    // open first ends the open one. cancel drops the open interaction without recording.
    // These take plain values, no ImGui.
    void begin_transform_edit(const ecs::Registry& registry, ecs::Entity entity);
    void begin_transform_edit(const ecs::Registry& registry, ecs::Entity entity,
                              const world::Transform& before);
    void end_transform_edit(const ecs::Registry& registry);
    void cancel_transform_edit() noexcept;
    [[nodiscard]] bool transform_edit_open() const noexcept;

    // The same interaction coalescing for the Light component (ADR-0020 section 7): one
    // Inspector drag or typed value is one entry holding the Light before and after. At most one
    // interaction of either kind is open: beginning one first ends the other, and an undo/redo
    // ends whichever is open. Values only, no ImGui.
    void record_light(ecs::Entity entity, const world::Light& before, const world::Light& after);
    void begin_light_edit(const ecs::Registry& registry, ecs::Entity entity);
    void begin_light_edit(const ecs::Registry& registry, ecs::Entity entity,
                          const world::Light& before);
    void end_light_edit(const ecs::Registry& registry);
    void cancel_light_edit() noexcept;
    [[nodiscard]] bool light_edit_open() const noexcept;

    // Physics edits (ADR-0025 section 7, ADR-0028 section 4): one PhysicsEdit holds the entity's
    // RigidBody, Collider and CharacterController before and after an edit that was already
    // applied (add, remove, shape change, fit, motion type, or a value interaction). Replay writes
    // the three components back, adding or removing them as the state says. The same interaction
    // coalescing as the Light component: one drag or typed value is one entry, at most one
    // interaction of any kind is open.
    void record_physics(ecs::Entity entity, const PhysicsState& before, const PhysicsState& after);
    void begin_physics_edit(const ecs::Registry& registry, ecs::Entity entity);
    void begin_physics_edit(const ecs::Registry& registry, ecs::Entity entity,
                            const PhysicsState& before);
    void end_physics_edit(const ecs::Registry& registry);
    void cancel_physics_edit() noexcept;
    [[nodiscard]] bool physics_edit_open() const noexcept;

    // Terrain edits (ADR-0035 section 4, 0037:T003). A data edit holds the whole Terrain before and
    // after an edit that was already applied (nullopt: the component is absent): adding or removing
    // it, regenerating, importing, a new sample count and "apply rules"; its heights and weights
    // count against the byte bound. A settings edit holds only terrain_settings() and replays them
    // onto the entity's existing terrain (apply_terrain_settings), keeping its data. The same
    // interaction coalescing as the Light component: begin captures the settings, end records one
    // settings edit if they changed; at most one interaction of any kind is open.
    void record_terrain(ecs::Entity entity, std::optional<world::Terrain> before,
                        std::optional<world::Terrain> after);
    void record_terrain_settings(ecs::Entity entity, const world::Terrain& before,
                                 const world::Terrain& after);
    void begin_terrain_edit(const ecs::Registry& registry, ecs::Entity entity,
                            const world::Terrain& before);
    void end_terrain_edit(const ecs::Registry& registry);
    void cancel_terrain_edit() noexcept;
    [[nodiscard]] bool terrain_edit_open() const noexcept;
    // One sculpt stroke (ADR-0035 section 4, 0037:T003a): the heights of its dirty rectangle before
    // and after (row-major by z, rect.samples() each) on a terrain of `sample_count` samples per
    // side, so its cost scales with the stroke, not the terrain. Replaying writes the rectangle
    // back; it fails (like any precondition failure) when the entity has no Terrain of that sample
    // count. Nothing is recorded for an empty rectangle, mismatched sizes or equal samples.
    void record_terrain_heights(ecs::Entity entity, std::uint32_t sample_count,
                                TerrainSampleRect rect, std::vector<std::uint16_t> before,
                                std::vector<std::uint16_t> after);
    // One paint stroke (0037:T003b): the same for the layer weights, four bytes per sample
    // (rect.samples() x world::kTerrainLayerCount each), replayed onto a terrain of that sample
    // count.
    void record_terrain_weights(ecs::Entity entity, std::uint32_t sample_count,
                                TerrainSampleRect rect, std::vector<std::uint8_t> before,
                                std::vector<std::uint8_t> after);
    // The plants a terrain height edit re-snapped (ADR-0037 section 4, 0038:T004): attached to the
    // newest entry when it is a terrain entry (data, settings or heights: the edit that moved the
    // surface) without plants yet and nothing waits to be redone, so one undo restores the surface
    // and the plants' heights together; otherwise nothing is recorded. Replaying writes each
    // plant's height after the terrain; it fails when the vegetation entity or an index is gone.
    // Nothing is attached for no change.
    void attach_plant_heights(ecs::Entity vegetation, std::vector<PlantHeightChange> changes);

    // Vegetation edits (ADR-0037 sections 4 and 7, 0038:T004), shaped like the terrain's. A
    // component edit holds the whole Vegetation before and after (nullopt: absent): adding or
    // removing it, removing a plant type (which removes its plants and renumbers the later types').
    // A settings edit holds only vegetation_settings() and replays them onto the existing
    // component, keeping its instances; the same interaction coalescing as the Terrain (begin
    // captures, end records one entry if they changed; at most one interaction of any kind open).
    void record_vegetation(ecs::Entity entity, std::optional<world::Vegetation> before,
                           std::optional<world::Vegetation> after);
    void record_vegetation_settings(ecs::Entity entity, const world::Vegetation& before,
                                    const world::Vegetation& after);
    void begin_vegetation_edit(const ecs::Registry& registry, ecs::Entity entity,
                               const world::Vegetation& before);
    void end_vegetation_edit(const ecs::Registry& registry);
    void cancel_vegetation_edit() noexcept;
    [[nodiscard]] bool vegetation_edit_open() const noexcept;
    // One fill or brush stroke (ADR-0037 section 4): the instances before and after it, held as the
    // removed ones (with their indices) and the appended ones, so its cost scales with what
    // changed. `after` is read as the instances of `before` that it keeps, in their order, then new
    // ones; undo and redo rebuild each list exactly. Nothing is recorded for equal lists.
    void record_vegetation_instances(ecs::Entity entity,
                                     const std::vector<world::PlantInstance>& before,
                                     const std::vector<world::PlantInstance>& after);

    // Material edits (ADR-0021 section 9). Replaying a MaterialEdit needs the resident material
    // store, which the history does not know: `main` sets a MaterialApplier (not owned; it must
    // outlive the history's use). Without one a MaterialEdit cannot be replayed, which is a
    // failed apply (the history is cleared with an error, like any precondition failure).
    void set_material_applier(MaterialApplier* applier) noexcept;
    // An assignment (the entity's MaterialRef id, null = no reference) that was already applied.
    void record_material_assignment(ecs::Entity entity, const core::AssetId& before,
                                    const core::AssetId& after);
    // A change of a material's values that was already applied (a texture slot change is one
    // such step). An edit whose before and after are equal records nothing.
    void record_material(const core::AssetId& material, const assets::MaterialAsset& before,
                         const assets::MaterialAsset& after);
    // The same interaction coalescing as the Light component (one factor drag or typed value is
    // one entry), at most one interaction of any kind open: beginning one first ends the others,
    // and an undo/redo ends whichever is open. begin captures the applier's current values (or
    // the given ones); end records one entry if the values changed since, and nothing otherwise
    // (also without an applier or when the material is no longer resident).
    void begin_material_edit(const ecs::Registry& registry, const core::AssetId& material);
    void begin_material_edit(const ecs::Registry& registry, const core::AssetId& material,
                             const assets::MaterialAsset& before);
    void end_material_edit();
    void cancel_material_edit() noexcept;
    [[nodiscard]] bool material_edit_open() const noexcept;

    // Environment edits (ADR-0023 section 6): the scene-level environment (assign, clear,
    // intensity, yaw, visible) is one undo step per edit. A change that was already applied is
    // recorded with the value before and after it; a change whose values are equal records
    // nothing. A continuous interaction (an intensity or yaw drag) is bracketed by begin and end:
    // while it is open every recorded change merges into one entry, and a drag that returns to
    // where it started leaves no entry. At most one interaction of any kind is open: beginning
    // one first ends the others and any undo/redo ends this one; another recorded edit does not
    // close the bracket but splits it (the next change then starts a new entry).
    void record_environment(const std::optional<world::EnvironmentSettings>& before,
                            const std::optional<world::EnvironmentSettings>& after);
    void begin_environment_edit(const ecs::Registry& registry);
    void end_environment_edit() noexcept;
    [[nodiscard]] bool environment_edit_open() const noexcept;

    // The scene's exposure and sky (ADR-0033 section 6, 0035:T003) are recorded the same way, one
    // undo step per change, and share the environment interaction: a drag of the EV100, the
    // aerosol density or the ground albedo is bracketed by begin/end_environment_edit and merges
    // into one entry. A sky of nullopt is "no computed sky".
    void record_exposure(const world::ExposureSettings& before,
                         const world::ExposureSettings& after);
    void record_sky(const std::optional<world::SkySettings>& before,
                    const std::optional<world::SkySettings>& after);
    // The scene's volumetric fog (ADR-0034 section 7, 0036:T003), recorded and merged the same
    // way. A fog of nullopt is "no fog".
    void record_fog(const std::optional<world::FogSettings>& before,
                    const std::optional<world::FogSettings>& after);
    // The scene's wind (ADR-0037 section 5, 0038:T002), recorded and merged the same way.
    void record_wind(const world::WindSettings& before, const world::WindSettings& after);

    // Structural entries: performed through entity_ops, recorded, and the shared selection
    // follows (created/duplicated entity selected). Return the same results as the entity_ops
    // function they wrap; nothing is recorded when they do nothing.
    ecs::Entity create(scene_io::Scene& current_scene, SelectionState& selection,
                       ecs::Entity parent);
    // A new light under `parent` (entity_ops::create_light), selected and recorded as ONE entry
    // like create. Returns the new entity.
    ecs::Entity create_light(scene_io::Scene& current_scene, SelectionState& selection,
                             ecs::Entity parent, world::LightType type);
    bool erase(scene_io::Scene& current_scene, SelectionState& selection, ecs::Entity entity);
    // Moves `entity` to be the last child of `new_parent` (kNullEntity: a root) and records
    // it. Refused (false, nothing changed or recorded) for an invalid entity or parent, the
    // entity itself, or one of its descendants (KI-0016): that would build a Parent cycle.
    bool reparent(scene_io::Scene& current_scene, ecs::Entity entity, ecs::Entity new_parent);
    ecs::Entity duplicate(scene_io::Scene& current_scene, SelectionState& selection,
                          ecs::Entity source);
    // Instantiates `snapshot` (entity_ops::instantiate_subtree) as the last child of `parent`
    // (kNullEntity or an invalid entity: a root), selects its root and records the whole subtree
    // as ONE entry, so a single undo removes it all and a redo recreates it (an imported model,
    // ADR-0019 section 5). Returns the new root, or kNullEntity (nothing created or recorded)
    // for an empty snapshot.
    ecs::Entity insert_subtree(scene_io::Scene& current_scene, SelectionState& selection,
                               const EntitySnapshot& snapshot, ecs::Entity parent);

    // Replays the newest undo entry backwards / the newest redo entry forwards and moves it to
    // the other stack. The selection follows the affected entity when it exists afterwards and
    // is cleared when the replay removed entities (undone create/duplicate, redone delete).
    // An interaction still open is ended first, like any other recorded edit: it becomes the
    // newest entry (and so ends the redo branch, which makes a redo with a changed open
    // interaction return false). Returns false when there is nothing to replay, or when an
    // entry's entities are no longer valid: that is an invariant violation under linear
    // history, so it is logged, nothing is mutated and the whole history is cleared.
    bool undo(scene_io::Scene& current_scene, SelectionState& selection);
    bool redo(scene_io::Scene& current_scene, SelectionState& selection);

    // Drops every entry. The scene then counts as changed until mark_saved(): a failed replay ends
    // here too.
    void clear() noexcept;

    // The scene is now what its file holds (saved, loaded or new). Undoing or redoing back to this
    // point makes it unmodified again, unless its entry was evicted. End open interactions first
    // (finish_interactions): what they changed is not in an entry yet.
    void mark_saved() noexcept {
        saved_ = position();
    }
    [[nodiscard]] bool modified() const noexcept {
        return position() != saved_;
    }

    [[nodiscard]] bool can_undo() const noexcept {
        return !undo_stack_.empty();
    }
    [[nodiscard]] bool can_redo() const noexcept {
        return !redo_stack_.empty();
    }
    [[nodiscard]] std::size_t undo_count() const noexcept {
        return undo_stack_.size();
    }
    [[nodiscard]] std::size_t redo_count() const noexcept {
        return redo_stack_.size();
    }
    // How many entries were ever recorded (never decreases): a caller compares it before and after
    // an action to know whether the action recorded one.
    [[nodiscard]] std::uint64_t pushes() const noexcept {
        return pushes_;
    }
    // The estimated bytes held by the undo stack (what the byte bound limits).
    [[nodiscard]] std::size_t undo_bytes() const noexcept {
        return undo_bytes_;
    }

private:
    struct TransformEdit {
        ecs::Entity entity;
        world::Transform before;
        world::Transform after;
    };
    struct MeshRendererEdit {
        ecs::Entity entity;
        world::MeshRenderer before;
        world::MeshRenderer after;
    };
    struct NameEdit {
        ecs::Entity entity;
        std::optional<std::string> before;
        std::optional<std::string> after;
    };
    struct ReparentEdit {
        ecs::Entity entity;
        ParentSlot before;
        ParentSlot after;
    };
    // A subtree that was created (create, create-child) or duplicated: undo destroys the whole
    // subtree, redo recreates it from the snapshot at `slot`.
    struct InsertEdit {
        ecs::Entity root;
        EntitySnapshot snapshot;
        ParentSlot slot;
    };
    // One deleted entity: its children were reparented, not destroyed. Undo recreates the
    // entity at `slot` and re-adopts `children` in their original order; redo deletes it again.
    struct DeleteEdit {
        ecs::Entity entity;
        EntitySnapshot snapshot;
        ParentSlot slot;
        std::vector<ecs::Entity> children;
    };
    struct LightEdit {
        ecs::Entity entity;
        world::Light before;
        world::Light after;
    };
    // The MaterialRef of an entity: a null id means the component is absent (ADR-0021 section 9).
    struct MaterialAssignmentEdit {
        ecs::Entity entity;
        core::AssetId before;
        core::AssetId after;
    };
    // The values of one material asset. No entity handle: the material is identified by its id,
    // and replay goes through the MaterialApplier.
    struct MaterialEdit {
        core::AssetId material;
        assets::MaterialAsset before;
        assets::MaterialAsset after;
    };
    // The scene's environment (ADR-0023 section 6): nullopt is "no environment". No entity
    // handle and no asset reference to resolve: replay writes the value into the Scene.
    struct EnvironmentEdit {
        std::optional<world::EnvironmentSettings> before;
        std::optional<world::EnvironmentSettings> after;
    };
    // The scene's exposure and sky (ADR-0033 section 6): written into the Scene like the
    // environment.
    struct ExposureEdit {
        world::ExposureSettings before;
        world::ExposureSettings after;
    };
    struct SkyEdit {
        std::optional<world::SkySettings> before;
        std::optional<world::SkySettings> after;
    };
    struct FogEdit {
        std::optional<world::FogSettings> before;
        std::optional<world::FogSettings> after;
    };
    struct WindEdit {
        world::WindSettings before;
        world::WindSettings after;
    };
    // The RigidBody, Collider and CharacterController of one entity (ADR-0025 section 7).
    struct PhysicsEdit {
        ecs::Entity entity;
        PhysicsState before;
        PhysicsState after;
    };
    // The plants re-snapped by a terrain height edit (attach_plant_heights).
    struct PlantHeights {
        ecs::Entity vegetation = ecs::kNullEntity;
        std::vector<PlantHeightChange> changes;
    };
    // The Terrain of one entity (ADR-0035 section 4): the whole component, or only its settings
    // (`settings_only`, data empty) replayed onto the existing terrain.
    struct TerrainEdit {
        ecs::Entity entity;
        std::optional<world::Terrain> before;
        std::optional<world::Terrain> after;
        bool settings_only = false;
        PlantHeights plants;
    };
    // The heights of one stroke's dirty rectangle (record_terrain_heights).
    struct TerrainHeightsEdit {
        ecs::Entity entity;
        std::uint32_t sample_count = 0;
        TerrainSampleRect rect;
        std::vector<std::uint16_t> before;
        std::vector<std::uint16_t> after;
        PlantHeights plants;
    };
    // The Vegetation of one entity: the whole component, or only its settings (`settings_only`,
    // instances empty) replayed onto the existing one.
    struct VegetationEdit {
        ecs::Entity entity;
        std::optional<world::Vegetation> before;
        std::optional<world::Vegetation> after;
        bool settings_only = false;
    };
    // One fill or stroke (record_vegetation_instances): `before_count` instances before it; the
    // removed ones in ascending index order with those indices, and the ones appended after the
    // kept ones.
    struct VegetationInstancesEdit {
        ecs::Entity entity;
        std::size_t before_count = 0;
        std::vector<std::uint32_t> removed_indices;
        std::vector<world::PlantInstance> removed;
        std::vector<world::PlantInstance> added;
    };
    // The layer weights of one paint stroke's dirty rectangle (record_terrain_weights).
    struct TerrainWeightsEdit {
        ecs::Entity entity;
        std::uint32_t sample_count = 0;
        TerrainSampleRect rect;
        std::vector<std::uint8_t> before;
        std::vector<std::uint8_t> after;
    };
    using Entry = std::variant<TransformEdit, MeshRendererEdit, NameEdit, ReparentEdit, InsertEdit,
                               DeleteEdit, LightEdit, MaterialAssignmentEdit, MaterialEdit,
                               EnvironmentEdit, ExposureEdit, SkyEdit, FogEdit, WindEdit,
                               PhysicsEdit, TerrainEdit, TerrainHeightsEdit, TerrainWeightsEdit,
                               VegetationEdit, VegetationInstancesEdit>;

    struct Stored {
        Entry entry;
        std::size_t bytes = 0;
        std::uint64_t state = 0; // names the scene right after this entry
    };

    // Names the present state of the scene; no two states share a name.
    [[nodiscard]] std::uint64_t position() const noexcept {
        return undo_stack_.empty() ? base_ : undo_stack_.back().state;
    }

    void push(Entry entry);
    // Records one scene-level setting change (environment, exposure, sky or fog), merging into the
    // open environment interaction's entry while it is the newest.
    template <typename Edit, typename Value>
    void record_scene_setting(const Value& before, const Value& after);
    bool replay(scene_io::Scene& current_scene, SelectionState& selection, bool undoing);
    void rewrite_handles(const std::vector<HandleRemap>& remap);

    EditHistoryLimits limits_;
    std::deque<Stored> undo_stack_;  // oldest first
    std::vector<Stored> redo_stack_; // newest (next redo) last
    std::size_t undo_bytes_ = 0;
    std::uint64_t pushes_ = 0;
    std::uint64_t last_state_ = 0;
    std::uint64_t base_ = 0; // the state before the oldest entry
    std::uint64_t saved_ = 0;

    struct OpenTransformEdit {
        ecs::Entity entity;
        world::Transform before;
    };
    std::optional<OpenTransformEdit> open_edit_;
    struct OpenLightEdit {
        ecs::Entity entity;
        world::Light before;
    };
    std::optional<OpenLightEdit> open_light_edit_;
    struct OpenPhysicsEdit {
        ecs::Entity entity;
        PhysicsState before;
    };
    std::optional<OpenPhysicsEdit> open_physics_edit_;
    struct OpenTerrainEdit {
        ecs::Entity entity;
        world::Terrain before; // settings only
    };
    std::optional<OpenTerrainEdit> open_terrain_edit_;
    struct OpenVegetationEdit {
        ecs::Entity entity;
        world::Vegetation before; // settings only
    };
    std::optional<OpenVegetationEdit> open_vegetation_edit_;
    struct OpenMaterialEdit {
        core::AssetId material;
        assets::MaterialAsset before;
    };
    std::optional<OpenMaterialEdit> open_material_edit_;
    MaterialApplier* material_applier_ = nullptr;
    // The environment interaction (ADR-0023 section 6): while it is open, consecutive changes
    // merge into the one entry it pushed first; `environment_entry_live_` says that entry is
    // still the newest on the undo stack.
    bool environment_open_ = false;
    bool environment_entry_live_ = false;
};

} // namespace aurore::editor
