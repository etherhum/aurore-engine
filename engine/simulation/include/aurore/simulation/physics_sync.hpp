#pragma once

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene/physics_eligibility.hpp>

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
// It also owns the terrain's collision (ADR-0035 section 3): scene::colliding_terrain becomes one
// static height-field body. The height field sits at the entity's translation (rotation and scale
// are not applied, ADR-0035 section 1) and matches the terrain's samples. Reconciliation follows a
// changed entity, sample count, spacing or height scale (rebuilt) and a moved translation (moved);
// it does not compare the samples themselves: after editing heights call rebuild_terrain().
//
// And the tree trunks (ADR-0037 section 6): static bodies created once by create_tree_trunks().
class PhysicsSync final {
public:
    PhysicsSync(ecs::Registry& registry, physics::PhysicsBackend& backend);
    ~PhysicsSync();

    PhysicsSync(const PhysicsSync&) = delete;
    PhysicsSync& operator=(const PhysicsSync&) = delete;
    PhysicsSync(PhysicsSync&&) = delete;
    PhysicsSync& operator=(PhysicsSync&&) = delete;

    // Reconciles bodies with the registry, advances the backend by one frame's delta (its own
    // fixed step) and writes dynamic poses back. For callers without a tick clock.
    void step(float frame_delta_seconds);

    // With a tick clock (ADR-0027 section 5, TickClock): reconcile, exactly one backend tick
    // (PhysicsBackend::step_one_tick), write back. Use either step() or tick() on one backend.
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

    // Creates the static tree trunk bodies (ADR-0037 section 6, 0038:T004a) from the registry's
    // vegetation as it is now (scene::tree_trunk_bodies), replacing any created before, and returns
    // how many. Call it once at Play start: unlike the entities' bodies and the terrain, the trunks
    // are not reconciled afterwards, so later vegetation edits do not move them (vegetation data
    // edits are refused in Play); reset() removes them. Private to the simulation: no entity, no
    // component and nothing saved. A backend failure destroys the trunks created so far and
    // propagates.
    std::size_t create_tree_trunks();

    // The trunk bodies created by create_tree_trunks(), in instance order.
    [[nodiscard]] std::span<const physics::BodyHandle> tree_trunks() const noexcept;

    void reset();

private:
    struct EntityHash {
        [[nodiscard]] std::size_t operator()(ecs::Entity entity) const noexcept;
    };

    using Components = scene::PhysicsComponents;

    struct BodyRecord {
        physics::BodyHandle body;
        ecs::RigidBody rigid_body;
        ecs::Collider collider;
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
        const ecs::Terrain* terrain;
        core::Vec3 origin;
    };
    // The terrain that collides now, if any (scene::colliding_terrain).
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
    std::vector<physics::BodyHandle> tree_trunks_;
};

} // namespace aurore::simulation
