#pragma once

#include <aurore/core/math.hpp>
#include <aurore/physics/body_handle.hpp>
#include <aurore/physics/character.hpp>
#include <aurore/physics/physics_settings.hpp>
#include <aurore/physics/types.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace aurore::core::jobs {
class Pool;
}

namespace aurore::physics {

// A static height field (ADR-0035 section 3): a terrain's collision, private to the terrain like
// the character's capsule and not a `Shape` alternative. Sample (x, z) is the world point
// origin + (x * spacing, heights[z * sample_count + x] / 65535 * height_scale, z * spacing); each
// square of four samples is split into two triangles along its (x, z)-(x + 1, z + 1) diagonal. It
// is never rotated and never simulated.
struct HeightFieldDesc {
    // Sample (0, 0) at height 0 (finite).
    core::Vec3 origin{0.0F, 0.0F, 0.0F};
    // Samples per side, at least kMinHeightFieldSampleCount and at most
    // kMaxHeightFieldSampleCount.
    std::uint32_t sample_count = 0;
    // Meters between neighbouring samples (finite and positive).
    float spacing = 1.0F;
    // Meters for the full 16-bit range (finite and positive).
    float height_scale = 1.0F;
    // sample_count * sample_count samples, row-major by z. Read during the call only.
    std::span<const std::uint16_t> heights;
    float friction = 0.5F;
    float restitution = 0.0F;
};

inline constexpr std::uint32_t kMinHeightFieldSampleCount = 3;
inline constexpr std::uint32_t kMaxHeightFieldSampleCount = 2049;

// One shape of a static compound (ADR-0045 Decision 3), placed relative to the compound's origin.
struct CompoundPart {
    // Finite position, finite nonzero rotation (normalized).
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    // Finite positive dimensions in meters.
    Shape shape{BoxShape{}};
    // The shape's centre in the part's local frame, in meters (finite).
    core::Vec3 shape_offset{0.0F, 0.0F, 0.0F};
};

// Many shapes in one static, unrotated body: a tile of tree trunks, for example. Its parts are
// fixed once created.
struct StaticCompoundDesc {
    core::Vec3 origin{0.0F, 0.0F, 0.0F};
    // At least one. Read during the call only.
    std::span<const CompoundPart> parts;
    float friction = 0.5F;
    float restitution = 0.0F;
};

// A sphere swept along a straight line (ADR-0029 section 3), in world meters.
struct SphereCast {
    // The sphere's centre at the start (finite).
    core::Vec3 origin{0.0F, 0.0F, 0.0F};
    // The sweep direction (finite and nonzero); the call normalizes it.
    core::Vec3 direction{0.0F, 0.0F, -1.0F};
    // How far the centre travels (finite and nonnegative).
    float max_distance = 1.0F;
    // Finite and positive.
    float radius = 0.2F;
};

// The nearest body a sphere cast touches.
struct SphereCastHit {
    // How far the centre travelled along the normalized direction before touching, in [0,
    // max_distance]; 0 when the sphere already overlaps the body at the origin.
    float distance = 0.0F;
    // The touched surface's unit normal, facing back toward the sphere.
    core::Vec3 normal{0.0F, 1.0F, 0.0F};
    // The touched body.
    BodyHandle body{};
    // The index of the touched shape in StaticCompoundDesc::parts; 0 for every other body.
    std::uint32_t part = 0;
};

// Jolt-free body lifecycle and fixed-step simulation boundary (ADR-0013).
class PhysicsBackend {
public:
    virtual ~PhysicsBackend() = default;
    // Invalid settings throw std::invalid_argument.
    static std::unique_ptr<PhysicsBackend> create(const PhysicsSettings& settings = {});
    // An explicit pool (e.g. for deterministic replay tests) must outlive the world.
    static std::unique_ptr<PhysicsBackend> create(core::jobs::Pool& pool,
                                                  const PhysicsSettings& settings = {});

    // Invalid descriptors throw std::invalid_argument before body creation.
    // Finite, nonzero quaternions are normalized; static/kinematic mass is unused.
    virtual BodyHandle create_body(const BodyDesc& desc) = 0;
    // A static body that is the described height field (ADR-0035 section 3). It is a body like
    // the others for destroy_body, get_transform (the origin, no rotation), the characters and the
    // sphere cast; set_driven_transform moves its origin. Invalid descriptors throw
    // std::invalid_argument before creation.
    virtual BodyHandle create_height_field(const HeightFieldDesc& desc) = 0;
    // Replaces a height field body's samples, size, spacing, height scale, origin and material with
    // `desc` (after a sculpting stroke, for example), keeping its handle and waking the bodies that
    // touched its old or new surface. A handle that is not a height field, or an invalid
    // descriptor, throws std::invalid_argument without mutation.
    virtual void rebuild_height_field(BodyHandle body, const HeightFieldDesc& desc) = 0;
    // Creates one static body per description, in order, adds them to the world in one batch and
    // then optimises the broad phase, so call it while loading rather than per frame. They are
    // bodies like the others for destroy_body, get_transform (the origin, no rotation),
    // set_driven_transform, the characters and the sphere cast. All or nothing: an invalid
    // description throws std::invalid_argument and too little capacity std::runtime_error, and
    // neither leaves a body behind.
    [[nodiscard]] virtual std::vector<BodyHandle>
    create_static_compounds(std::span<const StaticCompoundDesc> descs) = 0;
    virtual void destroy_body(BodyHandle body) = 0;

    // Static poses apply immediately; kinematic targets move on the next tick.
    // Invalid poses and dynamic bodies reject with std::invalid_argument.
    virtual void set_driven_transform(BodyHandle body, const BodyTransform& target) = 0;

    // Advances exactly one kFixedTickSeconds tick. The caller owns the fixed-step clock
    // (ADR-0027 section 5, simulation::TickClock, the one accumulator since 0043:T001).
    virtual void step_one_tick() = 0;

    [[nodiscard]] virtual BodyTransform get_transform(BodyHandle body) const = 0;

    // Characters (ADR-0028): player capsules moved by collide-and-slide that are not bodies.
    // Every tick (step_one_tick()) first moves each character, in
    // creation order, by its velocity against the bodies as they were after the previous tick,
    // then simulates the bodies. A character stops against static, kinematic and dynamic bodies,
    // slides along them, climbs steps up to its step height, keeps the floor when stepping down,
    // cannot walk up ground steeper than its maximum slope and pushes the dynamic bodies it walks
    // into with at most its push strength. Bodies are not simulated against characters: an overlap
    // is resolved only by the character's own move, which pushes the body out with at most its
    // push strength (a light body can rest on it) and otherwise moves the character aside (a
    // heavier body sinks through it); a moving body never pushes a character on its own. Queries do
    // not see characters, and kinematic bodies do not carry them. Gravity is not applied: the
    // caller's velocity includes it.
    //
    // Invalid descriptors throw std::invalid_argument before creation. Unknown, stale or foreign
    // handles throw std::invalid_argument without mutation.
    virtual CharacterHandle create_character(const CharacterDesc& desc) = 0;
    virtual void destroy_character(CharacterHandle character) = 0;

    // The desired velocity in meters per second (finite) used by every following tick until it is
    // changed. Initially zero.
    virtual void set_character_velocity(CharacterHandle character, core::Vec3 velocity) = 0;

    // Teleports the feet (finite) without collision; the reported velocity becomes zero and the
    // ground state describes the new place at once.
    virtual void set_character_position(CharacterHandle character, core::Vec3 position) = 0;

    [[nodiscard]] virtual CharacterState get_character_state(CharacterHandle character) const = 0;

    // The nearest body hit by `cast`, or none (ADR-0029 section 3: the camera's obstruction test,
    // not a general query API). Every body is seen, static, kinematic and dynamic; characters are
    // not. It reads the bodies as they were after the last tick (or as created/driven since) and
    // changes nothing. Invalid casts throw std::invalid_argument.
    [[nodiscard]] virtual std::optional<SphereCastHit>
    cast_sphere(const SphereCast& cast) const = 0;
};

} // namespace aurore::physics
