#include "aurore/simulation/physics_sync.hpp"

#include <aurore/ecs/registry.hpp>
#include <aurore/scene/physics_eligibility.hpp>

#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <stdexcept>

namespace aurore::simulation {
PhysicsSync::PhysicsSync(ecs::Registry& registry, physics::PhysicsBackend& backend)
    : registry_(registry), backend_(backend) {}

PhysicsSync::~PhysicsSync() {
    reset();
}

std::size_t PhysicsSync::EntityHash::operator()(ecs::Entity entity) const noexcept {
    const auto identity = (static_cast<std::uint64_t>(entity.generation) << 32) | entity.index;
    return std::hash<std::uint64_t>{}(identity);
}

std::optional<PhysicsSync::Components> PhysicsSync::eligible_components(ecs::Entity entity) const {
    const auto classified = scene::classify_physics_body(registry_, entity);
    if (!classified) {
        return std::nullopt;
    }
    return *classified;
}

bool PhysicsSync::same_configuration(const BodyRecord& record,
                                     const Components& components) noexcept {
    const auto& current = *components.rigid_body;
    const auto& previous = record.rigid_body;
    // Static/kinematic mass is unused and may be NaN. Compare its representation
    // so unchanged settings do not cause repeated recreation.
    if (previous.motion_type != current.motion_type ||
        std::bit_cast<std::uint32_t>(previous.mass) != std::bit_cast<std::uint32_t>(current.mass) ||
        previous.friction != current.friction || previous.restitution != current.restitution) {
        return false;
    }
    return record.collider == *components.collider;
}

PhysicsSync::BodyRecord PhysicsSync::create_body(const Components& components) {
    const auto& transform = *components.transform;
    const auto& rigid_body = *components.rigid_body;
    const auto& collider = *components.collider;
    const physics::BodyDesc desc{
        .motion_type = rigid_body.motion_type,
        .position = transform.position,
        .rotation = transform.rotation,
        .mass = rigid_body.mass,
        .friction = rigid_body.friction,
        .restitution = rigid_body.restitution,
        .shape = collider.shape,
        .shape_offset = collider.center,
    };
    return BodyRecord{
        .body = backend_.create_body(desc), .rigid_body = rigid_body, .collider = collider};
}

void PhysicsSync::add_body(ecs::Entity entity, const Components& components) {
    const auto record = create_body(components);
    try {
        bodies_.emplace(entity, record);
    } catch (...) {
        // Successful backend creation must not escape this owner's bookkeeping.
        backend_.destroy_body(record.body);
        throw;
    }
    drive_body(record, components);
}

void PhysicsSync::drive_body(const BodyRecord& record, const Components& components) {
    if (record.rigid_body.motion_type != physics::MotionType::Dynamic) {
        backend_.set_driven_transform(
            record.body, {components.transform->position, components.transform->rotation});
    }
}

void PhysicsSync::step(float frame_delta_seconds) {
    // Backend rejection alone would happen too late: reconciliation changes bodies.
    if (!std::isfinite(frame_delta_seconds) || frame_delta_seconds < 0.0F) {
        throw std::invalid_argument("Physics frame delta must be finite and nonnegative");
    }
    reconcile();
    backend_.step(frame_delta_seconds);
    write_back();
}

void PhysicsSync::tick() {
    reconcile();
    backend_.step_one_tick();
    write_back();
}

void PhysicsSync::reconcile() {
    for (auto it = bodies_.begin(); it != bodies_.end();) {
        const auto components = eligible_components(it->first);
        if (!components) {
            backend_.destroy_body(it->second.body);
            it = bodies_.erase(it);
            continue;
        }
        if (!same_configuration(it->second, *components)) {
            backend_.destroy_body(it->second.body);
            try {
                it->second = create_body(*components);
            } catch (...) {
                // The old body is gone; never retain its stale handle on failure.
                bodies_.erase(it);
                throw;
            }
        }
        drive_body(it->second, *components);
        ++it;
    }

    // View snapshots allocate candidates each frame. Iterate the smaller existing
    // sparse pool directly; this helper never mutates registry component storage.
    const auto& transforms = registry_.pool_for<ecs::Transform>();
    const auto& rigid_bodies = registry_.pool_for<ecs::RigidBody>();
    const auto& candidates =
        transforms.size() < rigid_bodies.size() ? transforms.entities() : rigid_bodies.entities();
    for (const std::uint32_t index : candidates) {
        const ecs::Entity entity{index, registry_.generation_of(index)};
        if (bodies_.contains(entity)) {
            continue;
        }
        if (const auto components = eligible_components(entity)) {
            add_body(entity, *components);
        }
    }
}

void PhysicsSync::write_back() {
    // Eligibility cannot change during a single-threaded backend step: physics
    // knows nothing about ECS. Keep a generation/component guard at the write site.
    for (const auto& [entity, record] : bodies_) {
        if (record.rigid_body.motion_type != physics::MotionType::Dynamic ||
            !registry_.has<ecs::Transform>(entity)) {
            continue;
        }
        const auto simulated = backend_.get_transform(record.body);
        auto& transform = registry_.get<ecs::Transform>(entity);
        transform.position = simulated.position;
        transform.rotation = simulated.rotation;
    }
}

void PhysicsSync::reset() {
    while (!bodies_.empty()) {
        const auto it = bodies_.begin();
        backend_.destroy_body(it->second.body);
        bodies_.erase(it);
    }
}

} // namespace aurore::simulation
