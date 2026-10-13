#pragma once

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace aurore::physics {

namespace jolt_layers {
inline constexpr JPH::ObjectLayer non_moving = 0;
inline constexpr JPH::ObjectLayer moving = 1;
inline constexpr JPH::BroadPhaseLayer broad_phase_non_moving{0};
inline constexpr JPH::BroadPhaseLayer broad_phase_moving{1};
} // namespace jolt_layers

class JoltBroadPhaseLayerInterface final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override {
        return 2;
    }

    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return layer == jolt_layers::non_moving ? jolt_layers::broad_phase_non_moving
                                                : jolt_layers::broad_phase_moving;
    }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == jolt_layers::broad_phase_non_moving ? "NON_MOVING" : "MOVING";
    }
#endif
};

class JoltObjectVsBroadPhaseLayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer object_layer,
                       JPH::BroadPhaseLayer broad_phase_layer) const override {
        return object_layer == jolt_layers::moving ||
               broad_phase_layer == jolt_layers::broad_phase_moving;
    }
};

class JoltObjectLayerPairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override {
        return first == jolt_layers::moving || second == jolt_layers::moving;
    }
};

} // namespace aurore::physics
