#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/simulation/camera_system.hpp>
#include <aurore/world/components.hpp>

#include <cstddef>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <unordered_map>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// The placement of a moved root entity at one tick: its Transform's position and rotation (scale
// is never blended, ADR-0030 section 5).
struct BodyPose {
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // (w, x, y, z)
    friend bool operator==(const BodyPose&, const BodyPose&) = default;
};

// The blend of two tick poses at `alpha` in [0, 1]: the positions linearly, the rotations by a
// normalized quaternion blend along the shorter arc. Exactly `from` at alpha <= 0 and exactly
// `to` at alpha >= 1.
[[nodiscard]] BodyPose blend_pose(const BodyPose& from, const BodyPose& to, float alpha) noexcept;

// The blend of two follow-camera states at `alpha`: pivot, yaw, pitch and boom linearly (the yaw
// is unwrapped, so a linear blend turns the short way it turned). Exact at the ends like
// blend_pose.
[[nodiscard]] CameraPose blend_camera_pose(const CameraPose& from, const CameraPose& to,
                                           float alpha) noexcept;

// The display poses of Play (ADR-0030 section 5): runtime-only data, never written to the
// registry or saved, that lets a view show what moves in Play between its last two tick states.
// It reads the registry and the camera system; it never changes either, so the simulation, its
// determinism and the saved scene are unaffected.
//
// Moved roots are the entities Play moves: the character's entity and every dynamic physics body
// (world::classify_physics_body, MotionType::Dynamic); only roots move in Play, children follow
// through world-transform propagation. Per tick the owner calls before_tick(), runs the tick and
// calls after_tick() with the same arguments. An entity has a previous pose only when it was a
// moved root after the last tick and its Transform still holds that recorded pose before this one;
// otherwise (it appeared, was edited between the ticks or this is its first tick) it has none and
// snaps: transform() shows its live Transform until the next tick. Likewise the camera, whose pose
// has a previous state from its second tick on.
//
// The blend weight is the caller's: the tick clock's remainder fraction while running, and 1
// (the exact tick state) while paused or right after a Step. Single-threaded, like the systems.
class DisplayPoses final {
public:
    // Before a tick: notes which moved roots and camera state the tick blends from.
    void before_tick(ecs::Registry& registry, ecs::Entity character, const CameraSystem* cameras);
    // After the tick: records each moved root's and the camera's new state.
    void after_tick(ecs::Registry& registry, ecs::Entity character, const CameraSystem* cameras);

    // The Transform to draw `entity` with at `alpha`: its blended pose with `live`'s scale when it
    // has a previous pose and `live` still holds the recorded current one; `live` otherwise (not a
    // moved root, a snap, or edited since the tick).
    [[nodiscard]] world::Transform transform(ecs::Entity entity, const world::Transform& live,
                                             float alpha) const;

    // The follow camera's state to render with at `alpha`; nullopt while the camera was inactive
    // after the last tick (the caller then uses the camera system's own state, if any).
    [[nodiscard]] std::optional<CameraPose> camera(float alpha) const;

    // The moved roots recorded after the last tick.
    [[nodiscard]] std::size_t size() const noexcept {
        return records_.size();
    }

    // Forgets everything (Play start and Stop).
    void reset() noexcept;

private:
    struct EntityHash {
        std::size_t operator()(ecs::Entity entity) const noexcept;
    };
    struct Record {
        std::optional<BodyPose> previous;
        BodyPose current;
    };

    template <typename Visit>
    static void for_each_moved_root(ecs::Registry& registry, ecs::Entity character,
                                    const Visit& visit);

    std::unordered_map<ecs::Entity, Record, EntityHash> records_;
    std::unordered_map<ecs::Entity, BodyPose, EntityHash> pending_previous_;
    std::optional<CameraPose> camera_previous_;
    std::optional<CameraPose> camera_current_;
    std::optional<CameraPose> camera_pending_previous_;
};

} // namespace aurore::simulation
