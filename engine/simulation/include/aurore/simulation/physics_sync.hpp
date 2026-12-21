#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// The one owner of the entity-to-body rule (ADR-0025 eligibility, ADR-0026 section 1).
// Owns bodies for one single-threaded registry/backend pair. Reset before replacing
// either owner, and destroy this helper before the registry or backend.
//
// It also owns the terrain's collision (ADR-0035 section 3): world::colliding_terrain becomes one
// static height-field body. The height field sits at the entity's translation (rotation and scale
// are not applied, ADR-0035 section 1) and matches the terrain's samples. Reconciliation follows a
// changed entity, sample count, spacing or height scale (rebuilt) and a moved translation (moved);
// it does not compare the samples themselves: after editing heights call rebuild_terrain().
//
// And the tree trunks (ADR-0037 section 6): one static body per tile of trees (ADR-0045 Decision
// 3), created once by create_tree_trunks().
class PhysicsSync final {
public:
    PhysicsSync(ecs::Registry& registry, physics::PhysicsBackend& backend);
    ~PhysicsSync();

    PhysicsSync(const PhysicsSync&) = delete;
    PhysicsSync& operator=(const PhysicsSync&) = delete;
    PhysicsSync(PhysicsSync&&) = delete;
    PhysicsSync& operator=(PhysicsSync&&) = delete;

    // One tick of the caller's TickClock (ADR-0027 section 5): reconcile, exactly one backend tick
    // (PhysicsBackend::step_one_tick), write back.
    void tick();

    // Brings bodies in line with the registry without simulating: creates, destroys and
    // recreates bodies and applies static poses and kinematic targets. For a frame that runs no
    // tick, so static edits still apply at once (ADR-0013).
    void reconcile();

    // Rebuilds the terrain's height field from its current samples (the end of a sculpting stroke,
    // ADR-0035 section 4), or reconciles when there is none yet.
    void rebuild_terrain();

    // The terrain's height-field body, if the terrain collides.
    [[nodiscard]] std::optional<physics::BodyHandle> terrain_body() const noexcept;

    // Creates the static tree trunk bodies (ADR-0037 section 6, ADR-0045 Decision 3) from the
    // registry's vegetation as it is now (one body per world::tree_trunk_tiles tile), replacing any
    // created before, and returns how many trees collide. Call it once at Play start: unlike the
    // entities' bodies and the terrain, the trunks are not reconciled afterwards, so later
    // vegetation edits do not move them (vegetation data edits are refused in Play); reset()
    // removes them. Private to the simulation: no entity, no component and nothing saved. A backend
    // failure leaves no trunk and propagates.
    std::size_t create_tree_trunks();

    // One body created by create_tree_trunks().
    struct TreeTile {
        physics::BodyHandle body;
        // The index in world::Vegetation::instances of each of the body's parts
        // (physics::SphereCastHit::part), as it was when the trunks were created.
        std::vector<std::uint32_t> instances;
    };
    // The bodies created by create_tree_trunks(), in world::tree_trunk_tiles order.
    [[nodiscard]] std::span<const TreeTile> tree_tiles() const noexcept;
    // The vegetation instance of the trunk a query touched; none when it touched something else.
    [[nodiscard]] std::optional<std::uint32_t>
    tree_instance(const physics::SphereCastHit& hit) const noexcept;

    void reset();

private:
    struct EntityHash {
        [[nodiscard]] std::size_t operator()(ecs::Entity entity) const noexcept;
    };

    using Components = world::PhysicsComponents;

    struct BodyRecord {
        physics::BodyHandle body;
        world::RigidBody rigid_body;
        world::Collider collider;
    };

    [[nodiscard]] std::optional<Components> eligible_components(ecs::Entity entity) const;
    [[nodiscard]] static bool same_configuration(const BodyRecord& record,
                                                 const Components& components) noexcept;
    [[nodiscard]] BodyRecord create_body(const Components& components);
    void add_body(ecs::Entity entity, const Components& components);
    void drive_body(const BodyRecord& record, const Components& components);
    void write_back();

    struct TerrainRecord {
        ecs::Entity entity;
        physics::BodyHandle body;
        core::Vec3 origin{0.0F, 0.0F, 0.0F};
        std::uint32_t sample_count = 0;
        float spacing = 0.0F;
        float height_scale = 0.0F;
    };
    struct TerrainCollision {
        ecs::Entity entity;
        const world::Terrain* terrain;
        core::Vec3 origin;
    };
    // The terrain that collides now, if any (world::colliding_terrain).
    [[nodiscard]] std::optional<TerrainCollision> terrain_collision();
    void reconcile_terrain();
    // Notes what the terrain's body was built from. Precondition: terrain_ holds the body.
    void record_terrain(const TerrainCollision& collision) noexcept;
    void destroy_terrain();
    void destroy_tree_trunks();

    ecs::Registry& registry_;
    physics::PhysicsBackend& backend_;
    std::unordered_map<ecs::Entity, BodyRecord, EntityHash> bodies_;
    std::optional<TerrainRecord> terrain_;
    std::vector<TreeTile> tree_tiles_;
};

} // namespace aurore::simulation
