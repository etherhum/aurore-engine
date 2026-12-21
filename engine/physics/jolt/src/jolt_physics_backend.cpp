#include "jolt_physics_backend.hpp"

#include <aurore/core/math.hpp>

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace aurore::physics {
namespace {

constexpr double fixed_step_seconds = kFixedTickSeconds;
constexpr float jolt_step_seconds = static_cast<float>(fixed_step_seconds);

// Jolt's finest height-field sample precision (its maximum), as fine as the terrain's own samples.
constexpr JPH::uint32 height_field_bits_per_sample = 16;

JPH::RVec3 jolt_position(const core::Vec3& position) {
    if (!core::is_finite(position)) {
        throw std::invalid_argument("Body position must be finite");
    }
    return {position.x, position.y, position.z};
}

JPH::Quat jolt_rotation(const glm::quat& rotation) {
    if (!core::is_finite(rotation)) {
        throw std::invalid_argument("Body rotation must be finite and nonzero");
    }
    // Every finite float component can be squared and summed safely in double,
    // including subnormal and near-FLT_MAX inputs.
    const double x = rotation.x;
    const double y = rotation.y;
    const double z = rotation.z;
    const double w = rotation.w;
    const double length = std::sqrt(x * x + y * y + z * z + w * w);
    if (length == 0.0) {
        throw std::invalid_argument("Body rotation must be finite and nonzero");
    }
    return {static_cast<float>(x / length), static_cast<float>(y / length),
            static_cast<float>(z / length), static_cast<float>(w / length)};
}

void validate_shape(const Shape& shape) {
    if (const auto* box = std::get_if<BoxShape>(&shape)) {
        const auto& extents = box->half_extents;
        if (!core::is_finite(extents) || extents.x <= 0.0F || extents.y <= 0.0F ||
            extents.z <= 0.0F) {
            throw std::invalid_argument("Box half extents must be finite and positive");
        }
    } else if (const auto& sphere = std::get<SphereShape>(shape);
               !std::isfinite(sphere.radius) || sphere.radius <= 0.0F) {
        throw std::invalid_argument("Sphere radius must be finite and positive");
    }
}

void validate_surface(float friction, float restitution) {
    if (!std::isfinite(friction) || friction < 0.0F) {
        throw std::invalid_argument("Body friction must be finite and nonnegative");
    }
    if (!std::isfinite(restitution) || restitution < 0.0F || restitution > 1.0F) {
        throw std::invalid_argument("Body restitution must be finite and in [0, 1]");
    }
}

JPH::EMotionType validate_desc(const BodyDesc& desc) {
    validate_shape(desc.shape);
    if (!core::is_finite(desc.shape_offset)) {
        throw std::invalid_argument("Body shape offset must be finite");
    }
    validate_surface(desc.friction, desc.restitution);
    switch (desc.motion_type) {
    case MotionType::Static:
        return JPH::EMotionType::Static;
    case MotionType::Kinematic:
        return JPH::EMotionType::Kinematic;
    case MotionType::Dynamic:
        if (!std::isfinite(desc.mass) || desc.mass <= 0.0F) {
            throw std::invalid_argument("Dynamic body mass must be finite and positive");
        }
        return JPH::EMotionType::Dynamic;
    }
    throw std::invalid_argument("Body motion type is invalid");
}

JPH::ShapeRefC create_primitive_shape(const Shape& shape) {
    if (const auto* box = std::get_if<BoxShape>(&shape)) {
        const auto& extents = box->half_extents;
        const JPH::Vec3 half_extents{extents.x, extents.y, extents.z};
        // Keep the requested outer dimensions, even below the default radius.
        const float convex_radius = std::min(JPH::cDefaultConvexRadius, half_extents.ReduceMin());
        JPH::BoxShapeSettings settings(half_extents, convex_radius);
        settings.SetEmbedded();
        const auto result = settings.Create();
        if (result.HasError()) {
            throw std::invalid_argument(result.GetError().c_str());
        }
        return result.Get();
    }
    JPH::SphereShapeSettings settings(std::get<SphereShape>(shape).radius);
    settings.SetEmbedded();
    const auto result = settings.Create();
    if (result.HasError()) {
        throw std::invalid_argument(result.GetError().c_str());
    }
    return result.Get();
}

JPH::ShapeRefC create_shape(const BodyDesc& desc) {
    JPH::ShapeRefC primitive = create_primitive_shape(desc.shape);
    const auto& offset = desc.shape_offset;
    if (offset == core::Vec3{0.0F, 0.0F, 0.0F}) {
        return primitive;
    }
    // The body keeps the pose of its origin (Jolt's body position and the kinematic target are
    // origin-relative); the wrapper places the primitive at the offset inside that frame.
    JPH::RotatedTranslatedShapeSettings settings(JPH::Vec3(offset.x, offset.y, offset.z),
                                                 JPH::Quat::sIdentity(), primitive.GetPtr());
    settings.SetEmbedded();
    const auto result = settings.Create();
    if (result.HasError()) {
        throw std::invalid_argument(result.GetError().c_str());
    }
    return result.Get();
}

// Each part's index is its sub-shape's user data, which touched_part reads back.
JPH::ShapeRefC create_compound_shape(std::span<const CompoundPart> parts) {
    if (parts.empty()) {
        throw std::invalid_argument("Static compound must have at least one part");
    }
    JPH::StaticCompoundShapeSettings settings;
    settings.SetEmbedded();
    settings.mSubShapes.reserve(parts.size());
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const CompoundPart& part = parts[i];
        validate_shape(part.shape);
        if (!core::is_finite(part.position) || !core::is_finite(part.shape_offset)) {
            throw std::invalid_argument("Static compound part position must be finite");
        }
        const auto rotation = jolt_rotation(part.rotation);
        const JPH::Vec3 position{part.position.x, part.position.y, part.position.z};
        const JPH::Vec3 offset{part.shape_offset.x, part.shape_offset.y, part.shape_offset.z};
        settings.AddShape(position + rotation * offset, rotation,
                          create_primitive_shape(part.shape).GetPtr(), static_cast<JPH::uint32>(i));
    }
    const auto result = settings.Create();
    if (result.HasError()) {
        throw std::invalid_argument(result.GetError().c_str());
    }
    return result.Get();
}

void validate_height_field_desc(const HeightFieldDesc& desc) {
    if (!core::is_finite(desc.origin)) {
        throw std::invalid_argument("Height field origin must be finite");
    }
    if (desc.sample_count < kMinHeightFieldSampleCount ||
        desc.sample_count > kMaxHeightFieldSampleCount) {
        throw std::invalid_argument("Height field sample count must be in [" +
                                    std::to_string(kMinHeightFieldSampleCount) + ", " +
                                    std::to_string(kMaxHeightFieldSampleCount) + "]");
    }
    if (desc.heights.size() != static_cast<std::size_t>(desc.sample_count) * desc.sample_count) {
        throw std::invalid_argument("Height field must have sample count squared heights");
    }
    if (!std::isfinite(desc.spacing) || desc.spacing <= 0.0F) {
        throw std::invalid_argument("Height field spacing must be finite and positive");
    }
    if (!std::isfinite(desc.height_scale) || desc.height_scale <= 0.0F) {
        throw std::invalid_argument("Height field height scale must be finite and positive");
    }
    validate_surface(desc.friction, desc.restitution);
}

// Jolt's height field (v5.6): samples in meters with a unit vertical scale, so its own 16-bit
// quantization of the range [min, max] errs by at most (max - min) / 65534 m, no more than one
// step of the terrain's own 16-bit heights. Jolt rounds an odd sample count up to its block size
// and pads the extra row and column with "no collision", so the 2^k + 1 terrain sizes need no
// padding of their own. Jolt's triangles split each square along (x, y)-(x + 1, y + 1), the
// documented diagonal of HeightFieldDesc.
JPH::ShapeRefC create_height_field_shape(const HeightFieldDesc& desc) {
    const float meters_per_step = desc.height_scale / 65535.0F;
    std::vector<float> samples(desc.heights.size());
    std::ranges::transform(desc.heights, samples.begin(), [meters_per_step](std::uint16_t height) {
        return static_cast<float>(height) * meters_per_step;
    });
    JPH::HeightFieldShapeSettings settings(samples.data(), JPH::Vec3::sZero(),
                                           JPH::Vec3(desc.spacing, 1.0F, desc.spacing),
                                           desc.sample_count);
    settings.mBitsPerSample = height_field_bits_per_sample;
    settings.SetEmbedded();
    const auto result = settings.Create();
    if (result.HasError()) {
        throw std::invalid_argument(result.GetError().c_str());
    }
    return result.Get();
}

BodyHandle next_body_handle() {
    // Process-wide, never-reused identities prevent foreign/stale handles from
    // aliasing Jolt's recycled body indices or its bounded sequence numbers.
    static std::atomic<std::uint64_t> next{1};
    auto value = next.load(std::memory_order_relaxed);
    for (;;) {
        if (value == 0) {
            throw std::overflow_error("Physics body handle identities exhausted");
        }
        const auto successor = value == std::numeric_limits<std::uint64_t>::max() ? 0 : value + 1;
        if (next.compare_exchange_weak(value, successor, std::memory_order_relaxed)) {
            return {value};
        }
    }
}

void validate_character_desc(const CharacterDesc& desc) {
    if (!core::is_finite(desc.position)) {
        throw std::invalid_argument("Character position must be finite");
    }
    if (!std::isfinite(desc.radius) || desc.radius <= 0.0F) {
        throw std::invalid_argument("Character radius must be finite and positive");
    }
    if (!std::isfinite(desc.height) || desc.height < 2.0F * desc.radius) {
        throw std::invalid_argument(
            "Character height must be finite and at least twice the radius");
    }
    if (!std::isfinite(desc.max_slope_degrees) || desc.max_slope_degrees <= 0.0F ||
        desc.max_slope_degrees >= 90.0F) {
        throw std::invalid_argument(
            "Character maximum slope must be finite and in (0, 90) degrees");
    }
    if (!std::isfinite(desc.step_height) || desc.step_height < 0.0F) {
        throw std::invalid_argument("Character step height must be finite and nonnegative");
    }
    if (!std::isfinite(desc.push_strength) || desc.push_strength < 0.0F) {
        throw std::invalid_argument("Character push strength must be finite and nonnegative");
    }
}

JPH::ShapeRefC create_character_shape(const CharacterDesc& desc) {
    const float half_cylinder = 0.5F * desc.height - desc.radius;
    if (half_cylinder <= 0.0F) {
        // A height of exactly twice the radius is a sphere; Jolt's capsule needs a cylinder part.
        JPH::SphereShapeSettings settings(desc.radius);
        settings.SetEmbedded();
        const auto result = settings.Create();
        if (result.HasError()) {
            throw std::invalid_argument(result.GetError().c_str());
        }
        return result.Get();
    }
    JPH::CapsuleShapeSettings settings(half_cylinder, desc.radius);
    settings.SetEmbedded();
    const auto result = settings.Create();
    if (result.HasError()) {
        throw std::invalid_argument(result.GetError().c_str());
    }
    return result.Get();
}

CharacterHandle next_character_handle() {
    // Never reused, like body handles, so a stale handle cannot name a later character.
    static std::atomic<std::uint64_t> next{1};
    auto value = next.load(std::memory_order_relaxed);
    for (;;) {
        if (value == 0) {
            throw std::overflow_error("Physics character handle identities exhausted");
        }
        const auto successor = value == std::numeric_limits<std::uint64_t>::max() ? 0 : value + 1;
        if (next.compare_exchange_weak(value, successor, std::memory_order_relaxed)) {
            return {value};
        }
    }
}

core::Vec3 to_vec3(JPH::Vec3Arg value) {
    return {value.GetX(), value.GetY(), value.GetZ()};
}

PhysicsSettings validated(PhysicsSettings settings) {
    static_assert(kMaxBodies <= JPH::PhysicsSystem::cMaxBodiesLimit);
    if (settings.max_bodies == 0 || settings.max_bodies > kMaxBodies) {
        throw std::invalid_argument("Physics body capacity must be in [1, " +
                                    std::to_string(kMaxBodies) + "]");
    }
    if (settings.max_body_pairs == 0 ||
        settings.max_body_pairs > JPH::PhysicsSystem::cMaxBodyPairsLimit ||
        settings.max_contact_constraints == 0 ||
        settings.max_contact_constraints > JPH::PhysicsSystem::cMaxContactConstraintsLimit ||
        settings.temp_allocator_bytes == 0) {
        throw std::invalid_argument("Physics pair, contact or workspace capacity is out of range");
    }
    return settings;
}

void throw_on_update_error(JPH::EPhysicsUpdateError error) {
    if (error != JPH::EPhysicsUpdateError::None) {
        throw std::runtime_error("Jolt physics update failed with error flags " +
                                 std::to_string(static_cast<JPH::uint32>(error)));
    }
}

} // namespace

std::unique_ptr<PhysicsBackend> PhysicsBackend::create(const PhysicsSettings& settings) {
    return create(core::jobs::engine_pool(), settings);
}

std::unique_ptr<PhysicsBackend> PhysicsBackend::create(core::jobs::Pool& pool,
                                                       const PhysicsSettings& settings) {
    return std::make_unique<JoltPhysicsBackend>(pool, validated(settings));
}

JoltPhysicsBackend::JoltPhysicsBackend(core::jobs::Pool& pool, const PhysicsSettings& settings)
    : temp_allocator_(settings.temp_allocator_bytes), job_system_(pool) {
    physics_system_.Init(settings.max_bodies, 0, settings.max_body_pairs,
                         settings.max_contact_constraints, broad_phase_layers_, broad_phase_filter_,
                         object_pair_filter_);
    physics_system_.SetGravity(JPH::Vec3(0.0F, -kGravityMetersPerSecondSquared, 0.0F));
}

JoltPhysicsBackend::~JoltPhysicsBackend() {
    auto& body_interface = physics_system_.GetBodyInterface();
    for (const auto& [handle, record] : bodies_) {
        body_interface.RemoveBody(record.id);
        body_interface.DestroyBody(record.id);
    }
}

BodyHandle JoltPhysicsBackend::create_body(const BodyDesc& desc) {
    const auto motion_type = validate_desc(desc);
    const auto position = jolt_position(desc.position);
    const auto rotation = jolt_rotation(desc.rotation);
    const auto shape = create_shape(desc);
    const auto layer =
        desc.motion_type == MotionType::Static ? jolt_layers::non_moving : jolt_layers::moving;
    JPH::BodyCreationSettings settings(shape.GetPtr(), position, rotation, motion_type, layer);
    settings.mFriction = desc.friction;
    settings.mRestitution = desc.restitution;
    if (desc.motion_type == MotionType::Dynamic) {
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = desc.mass;
    }
    return add_body(settings, desc.motion_type, false);
}

BodyHandle JoltPhysicsBackend::create_height_field(const HeightFieldDesc& desc) {
    validate_height_field_desc(desc);
    const auto shape = create_height_field_shape(desc);
    JPH::BodyCreationSettings settings(shape.GetPtr(), jolt_position(desc.origin),
                                       JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                       jolt_layers::non_moving);
    settings.mFriction = desc.friction;
    settings.mRestitution = desc.restitution;
    return add_body(settings, MotionType::Static, true);
}

void JoltPhysicsBackend::rebuild_height_field(BodyHandle body, const HeightFieldDesc& desc) {
    auto& record = body_record(body);
    if (!record.height_field) {
        throw std::invalid_argument("Physics body is not a height field");
    }
    validate_height_field_desc(desc);
    const auto shape = create_height_field_shape(desc);
    const auto position = jolt_position(desc.origin);
    // Jolt does not wake sleepers when a static body changes: wake those on the old surface and
    // those on the new one.
    wake_bodies_near(body_bounds(record.id));
    {
        const JPH::BodyLockWrite lock(physics_system_.GetBodyLockInterface(), record.id);
        if (!lock.Succeeded()) {
            throw std::logic_error("Jolt body resource is missing");
        }
        lock.GetBody().SetFriction(desc.friction);
        lock.GetBody().SetRestitution(desc.restitution);
    }
    auto& body_interface = physics_system_.GetBodyInterface();
    body_interface.SetShape(record.id, shape.GetPtr(), false, JPH::EActivation::DontActivate);
    body_interface.SetPositionAndRotation(record.id, position, JPH::Quat::sIdentity(),
                                          JPH::EActivation::DontActivate);
    record.target_position = position;
    record.target_rotation = JPH::Quat::sIdentity();
    wake_bodies_near(body_bounds(record.id));
}

BodyHandle JoltPhysicsBackend::add_body(const JPH::BodyCreationSettings& settings,
                                        MotionType motion_type, bool height_field) {
    const auto handle = create_record(settings, BodyRecord{.id = {},
                                                           .motion_type = motion_type,
                                                           .target_position = settings.mPosition,
                                                           .target_rotation = settings.mRotation,
                                                           .height_field = height_field});
    physics_system_.GetBodyInterface().AddBody(
        body_record(handle).id, motion_type == MotionType::Static ? JPH::EActivation::DontActivate
                                                                  : JPH::EActivation::Activate);
    return handle;
}

BodyHandle JoltPhysicsBackend::create_record(JPH::BodyCreationSettings settings,
                                             BodyRecord record) {
    const auto handle = next_body_handle();
    // Queries report Jolt bodies: the user data leads back to the handle.
    settings.mUserData = handle.value;
    // Recorded before the body exists, so failed bookkeeping cannot leave a ghost body or consume
    // a body slot. A scope guard rather than a catch-and-rethrow (TD-0005).
    struct Undo {
        JoltPhysicsBackend& backend;
        std::uint64_t handle;
        bool armed = true;
        ~Undo() {
            if (armed) {
                backend.kinematic_.erase(handle);
                backend.bodies_.erase(handle);
            }
        }
    } undo{.backend = *this, .handle = handle.value};
    auto& stored = bodies_.emplace(handle.value, record).first->second;
    if (stored.motion_type == MotionType::Kinematic) {
        kinematic_.emplace(handle.value, &stored); // unordered_map nodes never move
    }
    const auto* body = physics_system_.GetBodyInterface().CreateBody(settings);
    if (body == nullptr) {
        throw std::runtime_error("Jolt physics body capacity exhausted");
    }
    stored.id = body->GetID();
    undo.armed = false;
    return handle;
}

void JoltPhysicsBackend::remove_record(BodyHandle body) {
    const auto id = body_record(body).id;
    auto& body_interface = physics_system_.GetBodyInterface();
    if (body_interface.IsAdded(id)) {
        body_interface.RemoveBody(id);
    }
    body_interface.DestroyBody(id);
    kinematic_.erase(body.value);
    bodies_.erase(body.value);
}

std::vector<BodyHandle>
JoltPhysicsBackend::create_static_compounds(std::span<const StaticCompoundDesc> descs) {
    // Everything is validated and every shape built before the first body exists.
    std::vector<JPH::BodyCreationSettings> settings;
    settings.reserve(descs.size());
    for (const StaticCompoundDesc& desc : descs) {
        validate_surface(desc.friction, desc.restitution);
        const auto shape = create_compound_shape(desc.parts);
        auto& body = settings.emplace_back(shape.GetPtr(), jolt_position(desc.origin),
                                           JPH::Quat::sIdentity(), JPH::EMotionType::Static,
                                           jolt_layers::non_moving);
        body.mFriction = desc.friction;
        body.mRestitution = desc.restitution;
    }
    if (descs.empty()) {
        return {};
    }

    std::vector<BodyHandle> handles;
    std::vector<JPH::BodyID> ids;
    handles.reserve(descs.size());
    ids.reserve(descs.size());
    struct Undo {
        JoltPhysicsBackend& backend;
        std::vector<BodyHandle>& handles;
        bool armed = true;
        ~Undo() {
            if (armed) {
                for (const BodyHandle handle : handles) {
                    backend.remove_record(handle);
                }
            }
        }
    } undo{.backend = *this, .handles = handles};
    for (std::size_t i = 0; i < descs.size(); ++i) {
        handles.push_back(create_record(
            settings[i], BodyRecord{.id = {},
                                    .motion_type = MotionType::Static,
                                    .target_position = settings[i].mPosition,
                                    .target_rotation = settings[i].mRotation,
                                    .parts = static_cast<std::uint32_t>(descs[i].parts.size())}));
        ids.push_back(body_record(handles.back()).id);
    }
    auto& body_interface = physics_system_.GetBodyInterface();
    const auto count = static_cast<int>(ids.size());
    const auto batch = body_interface.AddBodiesPrepare(ids.data(), count);
    body_interface.AddBodiesFinalize(ids.data(), count, batch, JPH::EActivation::DontActivate);
    undo.armed = false;
    physics_system_.OptimizeBroadPhase();
    return handles;
}

std::uint32_t JoltPhysicsBackend::touched_part(const BodyRecord& record,
                                               const JPH::SubShapeID& sub_shape) const {
    // Jolt makes no compound of a single shape.
    if (record.parts == 1) {
        return 0;
    }
    const auto shape = physics_system_.GetBodyInterface().GetShape(record.id);
    const auto* compound = static_cast<const JPH::StaticCompoundShape*>(shape.GetPtr());
    JPH::SubShapeID remainder;
    return compound->GetCompoundUserData(compound->GetSubShapeIndexFromID(sub_shape, remainder));
}

JoltPhysicsBackend::BodyRecord& JoltPhysicsBackend::body_record(BodyHandle body) {
    const auto found = bodies_.find(body.value);
    if (found == bodies_.end()) {
        throw std::invalid_argument("Physics body handle is invalid, stale, or foreign");
    }
    return found->second;
}

const JoltPhysicsBackend::BodyRecord& JoltPhysicsBackend::body_record(BodyHandle body) const {
    const auto found = bodies_.find(body.value);
    if (found == bodies_.end()) {
        throw std::invalid_argument("Physics body handle is invalid, stale, or foreign");
    }
    return found->second;
}

JPH::AABox JoltPhysicsBackend::body_bounds(const JPH::BodyID& id) const {
    const JPH::BodyLockRead lock(physics_system_.GetBodyLockInterface(), id);
    if (!lock.Succeeded()) {
        throw std::logic_error("Jolt body resource is missing");
    }
    return lock.GetBody().GetWorldSpaceBounds();
}

void JoltPhysicsBackend::wake_bodies_near(JPH::AABox bounds) {
    // Resting bodies may have a small speculative-contact gap above support.
    bounds.ExpandBy(
        JPH::Vec3::sReplicate(physics_system_.GetPhysicsSettings().mSpeculativeContactDistance));
    physics_system_.GetBodyInterface().ActivateBodiesInAABox(
        bounds, physics_system_.GetDefaultBroadPhaseLayerFilter(jolt_layers::non_moving),
        physics_system_.GetDefaultLayerFilter(jolt_layers::non_moving));
}

void JoltPhysicsBackend::destroy_body(BodyHandle body) {
    wake_bodies_near(body_bounds(body_record(body).id));
    remove_record(body);
}

void JoltPhysicsBackend::set_driven_transform(BodyHandle body, const BodyTransform& target) {
    auto& record = body_record(body);
    if (record.motion_type == MotionType::Dynamic) {
        throw std::invalid_argument("Dynamic bodies cannot be driven");
    }
    const auto position = jolt_position(target.position);
    const auto rotation = jolt_rotation(target.rotation);
    if (record.motion_type == MotionType::Static) {
        if (record.target_position == position && record.target_rotation == rotation) {
            return;
        }
        // Jolt does not wake other bodies when a static pose changes. Wake
        // sleepers at both the removed support and the newly occupied pose.
        wake_bodies_near(body_bounds(record.id));
        physics_system_.GetBodyInterface().SetPositionAndRotation(record.id, position, rotation,
                                                                  JPH::EActivation::DontActivate);
        record.target_position = position;
        record.target_rotation = rotation;
        wake_bodies_near(body_bounds(record.id));
    } else {
        record.target_position = position;
        record.target_rotation = rotation;
    }
}

void JoltPhysicsBackend::step_one_tick() {
    throw_on_update_error(run_tick());
}

JPH::EPhysicsUpdateError JoltPhysicsBackend::run_tick() {
    update_characters();
    auto& body_interface = physics_system_.GetBodyInterface();
    for (const auto& [handle, record] : kinematic_) {
        // Re-submit every tick so a completed move holds the target
        // rather than retaining the previous tick's nonzero velocity.
        body_interface.MoveKinematic(record->id, record->target_position, record->target_rotation,
                                     jolt_step_seconds);
    }
    const auto result =
        physics_system_.Update(jolt_step_seconds, 1, &temp_allocator_, &job_system_);
    job_system_.drain();
    return result;
}

BodyTransform JoltPhysicsBackend::get_transform(BodyHandle body) const {
    const auto& record = body_record(body);
    JPH::RVec3 position;
    JPH::Quat rotation;
    physics_system_.GetBodyInterface().GetPositionAndRotation(record.id, position, rotation);
    return {{static_cast<float>(position.GetX()), static_cast<float>(position.GetY()),
             static_cast<float>(position.GetZ())},
            {rotation.GetW(), rotation.GetX(), rotation.GetY(), rotation.GetZ()}};
}

CharacterHandle JoltPhysicsBackend::create_character(const CharacterDesc& desc) {
    validate_character_desc(desc);
    JPH::CharacterVirtualSettings settings;
    settings.SetEmbedded();
    settings.mShape = create_character_shape(desc);
    // The character's position is its feet: the capsule's centre sits half its height above.
    settings.mShapeOffset = JPH::Vec3(0.0F, 0.5F * desc.height, 0.0F);
    settings.mMaxSlopeAngle = desc.max_slope_degrees * std::numbers::pi_v<float> / 180.0F;
    settings.mMaxStrength = desc.push_strength;
    // Only contacts on the lower hemisphere support the character, so a wall or a ceiling
    // touched by the cylinder or the top never counts as ground.
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -desc.radius);

    CharacterRecord record;
    record.character = new JPH::CharacterVirtual(&settings, jolt_position(desc.position),
                                                 JPH::Quat::sIdentity(), 0, &physics_system_);
    record.update_settings.mWalkStairsStepUp = JPH::Vec3(0.0F, desc.step_height, 0.0F);
    // Keep the floor over the step height, and at least over a small drop so that walking down a
    // walkable slope at speed does not hop when the step height is zero.
    constexpr float min_stick_to_floor = 0.1F;
    record.update_settings.mStickToFloorStepDown =
        JPH::Vec3(0.0F, -std::max(desc.step_height, min_stick_to_floor), 0.0F);

    const auto handle = next_character_handle();
    characters_.emplace(handle.value, std::move(record));
    return handle;
}

JoltPhysicsBackend::CharacterRecord&
JoltPhysicsBackend::character_record(CharacterHandle character) {
    const auto found = characters_.find(character.value);
    if (found == characters_.end()) {
        throw std::invalid_argument("Physics character handle is invalid, stale, or foreign");
    }
    return found->second;
}

const JoltPhysicsBackend::CharacterRecord&
JoltPhysicsBackend::character_record(CharacterHandle character) const {
    const auto found = characters_.find(character.value);
    if (found == characters_.end()) {
        throw std::invalid_argument("Physics character handle is invalid, stale, or foreign");
    }
    return found->second;
}

void JoltPhysicsBackend::destroy_character(CharacterHandle character) {
    static_cast<void>(character_record(character));
    characters_.erase(character.value);
}

void JoltPhysicsBackend::set_character_velocity(CharacterHandle character, core::Vec3 velocity) {
    auto& record = character_record(character);
    if (!core::is_finite(velocity)) {
        throw std::invalid_argument("Character velocity must be finite");
    }
    record.desired_velocity = JPH::Vec3(velocity.x, velocity.y, velocity.z);
}

void JoltPhysicsBackend::set_character_position(CharacterHandle character, core::Vec3 position) {
    auto& record = character_record(character);
    if (!core::is_finite(position)) {
        throw std::invalid_argument("Character position must be finite");
    }
    record.character->SetPosition(jolt_position(position));
    record.last_velocity = JPH::Vec3::sZero();
    // Jolt keeps the old contacts after a teleport: find the new ones so the ground state and
    // normal describe the new place at once.
    const auto broad_phase_filter =
        physics_system_.GetDefaultBroadPhaseLayerFilter(jolt_layers::moving);
    const auto layer_filter = physics_system_.GetDefaultLayerFilter(jolt_layers::moving);
    record.character->RefreshContacts(broad_phase_filter, layer_filter, JPH::BodyFilter{},
                                      JPH::ShapeFilter{}, temp_allocator_);
}

CharacterState JoltPhysicsBackend::get_character_state(CharacterHandle character) const {
    const auto& record = character_record(character);
    const auto& jolt = *record.character;
    CharacterState state;
    state.position = to_vec3(JPH::Vec3(jolt.GetPosition()));
    state.velocity = to_vec3(record.last_velocity);
    switch (jolt.GetGroundState()) {
    case JPH::CharacterBase::EGroundState::OnGround:
        state.ground = GroundState::OnGround;
        state.ground_normal = to_vec3(jolt.GetGroundNormal());
        break;
    case JPH::CharacterBase::EGroundState::OnSteepGround:
        state.ground = GroundState::OnSteepGround;
        state.ground_normal = to_vec3(jolt.GetGroundNormal());
        break;
    case JPH::CharacterBase::EGroundState::NotSupported:
    case JPH::CharacterBase::EGroundState::InAir:
        state.ground = GroundState::InAir;
        break;
    }
    return state;
}

std::optional<SphereCastHit> JoltPhysicsBackend::cast_sphere(const SphereCast& cast) const {
    if (!core::is_finite(cast.origin)) {
        throw std::invalid_argument("Sphere cast origin must be finite");
    }
    const float direction_length = glm::length(cast.direction);
    if (!core::is_finite(cast.direction) || !std::isfinite(direction_length) ||
        !(direction_length > 0.0F)) {
        throw std::invalid_argument("Sphere cast direction must be finite and nonzero");
    }
    if (!std::isfinite(cast.max_distance) || cast.max_distance < 0.0F) {
        throw std::invalid_argument("Sphere cast distance must be finite and nonnegative");
    }
    if (!std::isfinite(cast.radius) || !(cast.radius > 0.0F)) {
        throw std::invalid_argument("Sphere cast radius must be finite and positive");
    }

    const core::Vec3 direction = cast.direction / direction_length;
    // A stack shape: the cast holds a raw pointer and never takes a reference.
    JPH::SphereShape sphere(cast.radius);
    sphere.SetEmbedded();
    const auto start = JPH::RMat44::sTranslation(jolt_position(cast.origin));
    const JPH::RShapeCast shape_cast(&sphere, JPH::Vec3::sOne(), start,
                                     JPH::Vec3(direction.x, direction.y, direction.z) *
                                         cast.max_distance);
    JPH::ShapeCastSettings settings;
    // Every authored shape is convex (box, sphere). A convex hit is only "back facing" when the
    // sphere starts inside the body and moves out of it; colliding with it reports that start
    // overlap at distance 0 (ADR-0029 section 3) instead of seeing through the body.
    settings.mBackFaceModeConvex = JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    // Every layer is seen (as a moving object would); characters have no body, so no cast sees
    // them.
    const auto broad_phase_filter =
        physics_system_.GetDefaultBroadPhaseLayerFilter(jolt_layers::moving);
    const auto layer_filter = physics_system_.GetDefaultLayerFilter(jolt_layers::moving);
    physics_system_.GetNarrowPhaseQuery().CastShape(shape_cast, settings, JPH::RVec3::sZero(),
                                                    collector, broad_phase_filter, layer_filter);
    if (!collector.HadHit()) {
        return std::nullopt;
    }

    const JPH::ShapeCastResult& result = collector.mHit;
    SphereCastHit hit;
    hit.distance = std::clamp(result.mFraction * cast.max_distance, 0.0F, cast.max_distance);
    // The penetration axis points from the sphere into the body; the surface normal faces back.
    const JPH::Vec3 axis = result.mPenetrationAxis;
    const float axis_length = axis.Length();
    hit.normal = std::isfinite(axis_length) && axis_length > 1.0e-6F ? to_vec3(-axis / axis_length)
                                                                     : -direction;
    hit.body = BodyHandle{physics_system_.GetBodyInterface().GetUserData(result.mBodyID2)};
    hit.part = touched_part(body_record(hit.body), result.mSubShapeID2);
    return hit;
}

void JoltPhysicsBackend::update_characters() {
    if (characters_.empty()) {
        return;
    }
    // Characters see every layer (as a moving object would) and are updated on this thread,
    // outside PhysicsSystem::Update, with the backend's workspace.
    const auto broad_phase_filter =
        physics_system_.GetDefaultBroadPhaseLayerFilter(jolt_layers::moving);
    const auto layer_filter = physics_system_.GetDefaultLayerFilter(jolt_layers::moving);
    const JPH::BodyFilter body_filter;
    const JPH::ShapeFilter shape_filter;
    const auto gravity = physics_system_.GetGravity();
    for (auto& [handle, record] : characters_) {
        auto& character = *record.character;
        const auto before = character.GetPosition();
        character.SetLinearVelocity(record.desired_velocity);
        character.ExtendedUpdate(jolt_step_seconds, gravity, record.update_settings,
                                 broad_phase_filter, layer_filter, body_filter, shape_filter,
                                 temp_allocator_);
        // The tick's motion, but its vertical part is kept between zero and the requested vertical
        // velocity: a stair climbed or a floor kept moves the feet by up to the step height in one
        // tick, which is a position correction, not a speed the caller should carry on with.
        const auto motion = JPH::Vec3(character.GetPosition() - before) / jolt_step_seconds;
        const float requested_y = record.desired_velocity.GetY();
        const float vertical =
            std::clamp(motion.GetY(), std::min(requested_y, 0.0F), std::max(requested_y, 0.0F));
        record.last_velocity = JPH::Vec3(motion.GetX(), vertical, motion.GetZ());
    }
}

} // namespace aurore::physics
