#pragma once

#include <aurore/core/math.hpp>
#include <aurore/physics/body_handle.hpp>

#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <variant>

namespace aurore::physics {

enum class MotionType { Static, Kinematic, Dynamic };

// The fixed simulation tick (ADR-0013): every backend tick advances exactly this much time.
inline constexpr double kFixedTickSeconds = 1.0 / 60.0;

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

    // Advances exactly one kFixedTickSeconds tick, for a caller that owns the fixed-step clock
    // (ADR-0027 section 5, simulation::TickClock). The same tick as each tick of step(): N calls
    // match a step() that runs N ticks. It neither reads nor changes step()'s retained remainder;
    // a caller uses one of the two ways to advance a backend, not both.
    virtual void step_one_tick() = 0;

    [[nodiscard]] virtual BodyTransform get_transform(BodyHandle body) const = 0;
};

} // namespace aurore::physics
