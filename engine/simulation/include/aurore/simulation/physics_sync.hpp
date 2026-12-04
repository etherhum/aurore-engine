#pragma once

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene/physics_eligibility.hpp>

#include <cstddef>
#include <optional>
#include <unordered_map>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// The one owner of the entity-to-body rule (ADR-0025 eligibility, ADR-0026 section 1).
// Owns bodies for one single-threaded registry/backend pair. Reset before replacing
// either owner, and destroy this helper before the registry or backend.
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

    ecs::Registry& registry_;
    physics::PhysicsBackend& backend_;
    std::unordered_map<ecs::Entity, BodyRecord, EntityHash> bodies_;
};

} // namespace aurore::simulation
