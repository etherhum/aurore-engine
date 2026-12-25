#include "camera_authoring.hpp"

#include <aurore/world/camera_eligibility.hpp>

#include <cstdint>
#include <format>

#include "edit_history.hpp"

namespace aurore::editor {

namespace {

// Applies `after` to the entity's physics and Play components and records it as one entry.
bool apply_and_record(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                      const PhysicsState& before, const PhysicsState& after) {
    if (same_physics(before, after)) {
        return false;
    }
    apply_physics(registry, entity, after);
    history.record_physics(entity, before, after);
    return true;
}

} // namespace

bool add_camera(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || registry.has<world::Camera>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.camera = world::Camera{};
    return apply_and_record(registry, history, entity, before, after);
}

bool remove_camera(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::Camera>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.camera.reset();
    return apply_and_record(registry, history, entity, before, after);
}

std::optional<std::string> camera_status_message(const ecs::Registry& registry,
                                                 ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::Camera>(entity)) {
        return std::nullopt;
    }
    const auto classified = world::classify_camera(registry, entity);
    if (!classified.has_value()) {
        return std::string(world::camera_ineligibility_message(classified.error()));
    }
    // The camera Play uses is the eligible one with the lowest entity index; every index below a
    // live entity's is a created record, so generation_of is meaningful for it.
    for (std::uint32_t index = 0; index < entity.index; ++index) {
        const ecs::Entity other{.index = index, .generation = registry.generation_of(index)};
        if (registry.valid(other) && world::classify_camera(registry, other).has_value()) {
            return std::format("Play uses one camera, entity {}; this one is ignored.", index);
        }
    }
    return std::nullopt;
}

} // namespace aurore::editor
