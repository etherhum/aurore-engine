#pragma once

#include <Jolt/Jolt.h>

#include <aurore/physics/physics_backend.hpp>

#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <cstdint>
#include <map>
#include <span>
#include <unordered_map>
#include <vector>

#include "jolt_jobs.hpp"
#include "jolt_layers.hpp"
#include "jolt_runtime.hpp"

namespace aurore::physics {

class JoltPhysicsBackend final : public PhysicsBackend {
public:
    JoltPhysicsBackend(core::jobs::Pool& pool, const PhysicsSettings& settings);
    ~JoltPhysicsBackend() override;

    BodyHandle create_body(const BodyDesc& desc) override;
    BodyHandle create_height_field(const HeightFieldDesc& desc) override;
    void rebuild_height_field(BodyHandle body, const HeightFieldDesc& desc) override;
    [[nodiscard]] std::vector<BodyHandle>
    create_static_compounds(std::span<const StaticCompoundDesc> descs) override;
    void destroy_body(BodyHandle body) override;
    void set_driven_transform(BodyHandle body, const BodyTransform& target) override;
    void step_one_tick() override;
    [[nodiscard]] BodyTransform get_transform(BodyHandle body) const override;

    CharacterHandle create_character(const CharacterDesc& desc) override;
    void destroy_character(CharacterHandle character) override;
    void set_character_velocity(CharacterHandle character, core::Vec3 velocity) override;
    void set_character_position(CharacterHandle character, core::Vec3 position) override;
    [[nodiscard]] CharacterState get_character_state(CharacterHandle character) const override;

    [[nodiscard]] std::optional<SphereCastHit> cast_sphere(const SphereCast& cast) const override;

private:
    struct BodyRecord {
        JPH::BodyID id;
        MotionType motion_type;
        JPH::RVec3 target_position;
        JPH::Quat target_rotation;
        bool height_field = false;
        // Shapes of a static compound; 1 for every other body.
        std::uint32_t parts = 1;
    };

    struct CharacterRecord {
        JPH::Ref<JPH::CharacterVirtual> character;
        JPH::CharacterVirtual::ExtendedUpdateSettings update_settings;
        JPH::Vec3 desired_velocity = JPH::Vec3::sZero();
        JPH::Vec3 last_velocity = JPH::Vec3::sZero();
    };

    // Creates and adds the body, records it and returns its new handle; nothing remains on failure.
    BodyHandle add_body(const JPH::BodyCreationSettings& settings, MotionType motion_type,
                        bool height_field);
    // Creates and records the body without adding it to the world; nothing remains on failure.
    BodyHandle create_record(JPH::BodyCreationSettings settings, BodyRecord record);
    // Destroys the body, added to the world or not, and its record.
    void remove_record(BodyHandle body);
    // Which part of a body a query touched (SphereCastHit::part).
    [[nodiscard]] std::uint32_t touched_part(const BodyRecord& record,
                                             const JPH::SubShapeID& sub_shape) const;
    BodyRecord& body_record(BodyHandle body);
    const BodyRecord& body_record(BodyHandle body) const;
    JPH::AABox body_bounds(const JPH::BodyID& id) const;
    void wake_bodies_near(JPH::AABox bounds);
    CharacterRecord& character_record(CharacterHandle character);
    const CharacterRecord& character_record(CharacterHandle character) const;
    // Moves every character by one tick, in creation order, before the bodies are simulated.
    void update_characters();
    // One fixed tick of step_one_tick(); returns Jolt's error flags.
    [[nodiscard]] JPH::EPhysicsUpdateError run_tick();

    // Reverse destruction: drain queued wrappers, destroy solver/shapes, release workspace,
    // then filters and finally the process-global registration lease.
    JoltRuntime runtime_;
    JoltBroadPhaseLayerInterface broad_phase_layers_;
    JoltObjectVsBroadPhaseLayerFilter broad_phase_filter_;
    JoltObjectLayerPairFilter object_pair_filter_;
    JPH::TempAllocatorImplWithMallocFallback temp_allocator_;
    JPH::PhysicsSystem physics_system_;
    JoltJobs job_system_;
    std::unordered_map<std::uint64_t, BodyRecord> bodies_;
    // The kinematic records of bodies_, which every tick drives, in creation order.
    std::map<std::uint64_t, const BodyRecord*> kinematic_;
    // Ordered by handle, which is creation order: characters update deterministically. Declared
    // after physics_system_ so every character is released before the system it queries.
    std::map<std::uint64_t, CharacterRecord> characters_;
};

} // namespace aurore::physics
