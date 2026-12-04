#pragma once

#include <Jolt/Jolt.h>

#include <aurore/physics/physics_backend.hpp>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <cstdint>
#include <unordered_map>

#include "jolt_layers.hpp"
#include "jolt_runtime.hpp"

namespace aurore::physics {

class JoltPhysicsBackend final : public PhysicsBackend {
public:
    JoltPhysicsBackend();
    ~JoltPhysicsBackend() override;

    BodyHandle create_body(const BodyDesc& desc) override;
    void destroy_body(BodyHandle body) override;
    void set_driven_transform(BodyHandle body, const BodyTransform& target) override;
    void step(float frame_delta_seconds) override;
    void step_one_tick() override;
    [[nodiscard]] BodyTransform get_transform(BodyHandle body) const override;

private:
    struct BodyRecord {
        JPH::BodyID id;
        MotionType motion_type;
        JPH::RVec3 target_position;
        JPH::Quat target_rotation;
    };

    BodyRecord& body_record(BodyHandle body);
    const BodyRecord& body_record(BodyHandle body) const;
    JPH::AABox body_bounds(const JPH::BodyID& id) const;
    void wake_bodies_near(JPH::AABox bounds);
    // One fixed tick shared by step() and step_one_tick(); returns Jolt's error flags.
    [[nodiscard]] JPH::EPhysicsUpdateError run_tick();

    // Reverse destruction: join workers, destroy solver/shapes, release workspace,
    // then filters and finally the process-global registration lease.
    JoltRuntime runtime_;
    JoltBroadPhaseLayerInterface broad_phase_layers_;
    JoltObjectVsBroadPhaseLayerFilter broad_phase_filter_;
    JoltObjectLayerPairFilter object_pair_filter_;
    JPH::TempAllocatorImpl temp_allocator_;
    JPH::PhysicsSystem physics_system_;
    JPH::JobSystemThreadPool job_system_;
    std::unordered_map<std::uint64_t, BodyRecord> bodies_;
    double accumulated_seconds_ = 0.0;
};

} // namespace aurore::physics
