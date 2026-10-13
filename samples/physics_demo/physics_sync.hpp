#pragma once

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/physics/physics_backend.hpp>

#include <cstddef>
#include <optional>
#include <unordered_map>

namespace aurore::ecs {
class Registry;
}

namespace aurore::samples {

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

    void step(float frame_delta_seconds);
    void reset();

private:
    struct EntityHash {
        [[nodiscard]] std::size_t operator()(ecs::Entity entity) const noexcept;
    };

    struct Components {
        const ecs::Transform* transform;
        const ecs::RigidBody* rigid_body;
        const ecs::BoxCollider* box;
        const ecs::SphereCollider* sphere;
    };

    struct BodyRecord {
        physics::BodyHandle body;
        ecs::RigidBody rigid_body;
        std::optional<core::Vec3> box_half_extents;
        std::optional<float> sphere_radius;
    };

    [[nodiscard]] std::optional<Components> eligible_components(ecs::Entity entity) const;
    [[nodiscard]] static bool same_configuration(const BodyRecord& record,
                                                 const Components& components) noexcept;
    [[nodiscard]] BodyRecord create_body(const Components& components);
    void add_body(ecs::Entity entity, const Components& components);
    void drive_body(const BodyRecord& record, const Components& components);

    ecs::Registry& registry_;
    physics::PhysicsBackend& backend_;
    std::unordered_map<ecs::Entity, BodyRecord, EntityHash> bodies_;
};

} // namespace aurore::samples
