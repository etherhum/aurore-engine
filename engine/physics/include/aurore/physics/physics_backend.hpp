#pragma once

#include <aurore/core/math.hpp>
#include <aurore/physics/body_handle.hpp>

#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>

namespace aurore::physics {

enum class MotionType { Static, Kinematic, Dynamic };

struct BodyTransform {
    core::Vec3 position;
    glm::quat rotation;
};

struct BodyDesc {
    MotionType motion_type = MotionType::Static;
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    float mass = 1.0F;
    float friction = 0.5F;
    float restitution = 0.0F;
    // Exactly one shape, with finite positive dimensions in meters.
    std::optional<core::Vec3> box_half_extents;
    std::optional<float> sphere_radius;
};

// Jolt-free body lifecycle and fixed-step simulation boundary (ADR-0013).
class PhysicsBackend {
public:
    virtual ~PhysicsBackend() = default;
    static std::unique_ptr<PhysicsBackend> create();

    // Invalid descriptors throw std::invalid_argument before body creation.
    // Finite, nonzero quaternions are normalized; static/kinematic mass is unused.
    virtual BodyHandle create_body(const BodyDesc& desc) = 0;
    virtual void destroy_body(BodyHandle body) = 0;

    // Static poses apply immediately; kinematic targets move on the next tick.
    // Invalid poses and dynamic bodies reject with std::invalid_argument.
    virtual void set_driven_transform(BodyHandle body, const BodyTransform& target) = 0;

    // Accumulate 1/60-second ticks; retain remainder, clamp delta to 0.25 seconds.
    // Negative/nonfinite delta rejects without mutation; discarded time is lost.
    virtual void step(float frame_delta_seconds) = 0;
    [[nodiscard]] virtual BodyTransform get_transform(BodyHandle body) const = 0;
};

} // namespace aurore::physics
