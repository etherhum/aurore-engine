#pragma once

#include <aurore/core/math.hpp>

#include <glm/gtc/quaternion.hpp>
#include <variant>

namespace aurore::physics {

enum class MotionType { Static, Kinematic, Dynamic };

// The fixed simulation tick (ADR-0013): every backend tick advances exactly this much time.
inline constexpr double kFixedTickSeconds = 1.0 / 60.0;

// The backend's gravity, along -Y (ADR-0028 section 5): bodies fall with it and character
// movement rules integrate it themselves.
inline constexpr float kGravityMetersPerSecondSquared = 9.81F;

struct BodyTransform {
    core::Vec3 position;
    glm::quat rotation;
};

// Collision shapes in meters (ADR-0025). A body has exactly one shape; a new shape is a new
// alternative of `Shape` plus its backend case.
struct BoxShape {
    core::Vec3 half_extents{0.5F, 0.5F, 0.5F};
    friend bool operator==(const BoxShape&, const BoxShape&) = default;
};

struct SphereShape {
    float radius = 0.5F;
    friend bool operator==(const SphereShape&, const SphereShape&) = default;
};

using Shape = std::variant<BoxShape, SphereShape>;

struct BodyDesc {
    MotionType motion_type = MotionType::Static;
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    float mass = 1.0F;
    float friction = 0.5F;
    float restitution = 0.0F;
    // Finite positive dimensions in meters.
    Shape shape{BoxShape{}};
    // The shape's centre in the body's local frame, in meters (finite). The body's pose stays
    // the pose of its origin: `position`, `get_transform` and `set_driven_transform` never
    // include the offset.
    core::Vec3 shape_offset{0.0F, 0.0F, 0.0F};
};

} // namespace aurore::physics
