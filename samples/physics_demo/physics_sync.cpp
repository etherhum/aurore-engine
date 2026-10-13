#include "physics_sync.hpp"

#include <aurore/ecs/registry.hpp>
#include <aurore/scene/hierarchy_components.hpp>

#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <stdexcept>

namespace aurore::samples {
namespace {

bool is_finite(const core::Vec3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool valid_rotation(const glm::quat& rotation) noexcept {
    // Component checks avoid float-norm underflow/overflow. The backend normalizes
    // every finite nonzero quaternion using double intermediates.
    return std::isfinite(rotation.x) && std::isfinite(rotation.y) && std::isfinite(rotation.z) &&
           std::isfinite(rotation.w) &&
           (rotation.x != 0.0F || rotation.y != 0.0F || rotation.z != 0.0F || rotation.w != 0.0F);
}

} // namespace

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
    if (!registry_.has<ecs::Transform>(entity) || !registry_.has<ecs::RigidBody>(entity) ||
        (registry_.has<scene::Parent>(entity) &&
         registry_.get<scene::Parent>(entity).parent != ecs::kNullEntity)) {
        return std::nullopt;
    }

    const bool has_box = registry_.has<ecs::BoxCollider>(entity);
    const bool has_sphere = registry_.has<ecs::SphereCollider>(entity);
    if (has_box == has_sphere) {
        return std::nullopt;
    }

    const auto& transform = registry_.get<ecs::Transform>(entity);
    const auto& rigid_body = registry_.get<ecs::RigidBody>(entity);
    if (!is_finite(transform.position) || !valid_rotation(transform.rotation) ||
        !std::isfinite(rigid_body.friction) || rigid_body.friction < 0.0F ||
        !std::isfinite(rigid_body.restitution) || rigid_body.restitution < 0.0F ||
        rigid_body.restitution > 1.0F) {
        return std::nullopt;
    }
    switch (rigid_body.motion_type) {
    case physics::MotionType::Static:
    case physics::MotionType::Kinematic:
        break;
    case physics::MotionType::Dynamic:
        if (!std::isfinite(rigid_body.mass) || rigid_body.mass <= 0.0F) {
            return std::nullopt;
        }
        break;
    default:
        return std::nullopt;
    }

    const auto* box = has_box ? &registry_.get<ecs::BoxCollider>(entity) : nullptr;
    const auto* sphere = has_sphere ? &registry_.get<ecs::SphereCollider>(entity) : nullptr;
    if (box != nullptr) {
        const auto& extents = box->half_extents;
        if (!is_finite(extents) || extents.x <= 0.0F || extents.y <= 0.0F || extents.z <= 0.0F) {
            return std::nullopt;
        }
    } else if (!std::isfinite(sphere->radius) || sphere->radius <= 0.0F) {
        return std::nullopt;
    }
    return Components{&transform, &rigid_body, box, sphere};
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
    if (components.box != nullptr) {
        return record.box_half_extents.has_value() &&
               *record.box_half_extents == components.box->half_extents;
    }
    return record.sphere_radius.has_value() && *record.sphere_radius == components.sphere->radius;
}

PhysicsSync::BodyRecord PhysicsSync::create_body(const Components& components) {
    const auto& transform = *components.transform;
    const auto& rigid_body = *components.rigid_body;
    const physics::BodyDesc desc{
        .motion_type = rigid_body.motion_type,
        .position = transform.position,
        .rotation = transform.rotation,
        .mass = rigid_body.mass,
        .friction = rigid_body.friction,
        .restitution = rigid_body.restitution,
        .box_half_extents = components.box != nullptr
                                ? std::optional<core::Vec3>{components.box->half_extents}
                                : std::nullopt,
        .sphere_radius = components.sphere != nullptr
                             ? std::optional<float>{components.sphere->radius}
                             : std::nullopt,
    };
    return BodyRecord{.body = backend_.create_body(desc),
                      .rigid_body = rigid_body,
                      .box_half_extents = desc.box_half_extents,
                      .sphere_radius = desc.sphere_radius};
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

    backend_.step(frame_delta_seconds);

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

} // namespace aurore::samples
