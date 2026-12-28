#pragma once

// The mannequin of the Sandbox project as the body of a character (0054:T008), for the generators
// of the committed scenes.

#include <aurore/core/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>

#include <array>
#include <cstdint>

#include "sandbox_entity.hpp"

namespace aurore::test {

// Its .meta.json id, in Assets/Characters/Mannequin.
[[nodiscard]] inline core::AssetId mannequin_id() {
    return core::AssetId::from_string("a3d0604d-4168-4978-acdc-d115899a5340");
}

[[nodiscard]] inline world::Animator mannequin_clips() {
    return {.idle = "Idle_Loop",
            .walk = "Walk_Loop",
            .run = "Jog_Fwd_Loop",
            .jump = "Jump_Start",
            .fall = "Jump_Loop",
            .land = "Jump_Land"};
}

// The clips walk at 0.98 m/s and run at 5.89 m/s, and speeds in the middle look worst: the feet
// sink there. 1.6 m/s gives 105 steps a minute.
[[nodiscard]] inline world::CharacterController mannequin_controller() {
    return {.walk_speed = 1.6F, .run_speed = 5.5F, .acceleration = 12.0F};
}

// `player` has a CharacterController. A character walks along -Z and the model looks along +Z.
inline void add_mannequin(scene_io::Scene& scene, ecs::Entity player, SandboxFamily family) {
    ecs::Registry& registry = scene.registry();
    registry.get<world::CharacterController>(player) = mannequin_controller();
    registry.emplace<world::Animator>(player, mannequin_clips());
    struct Part {
        const char* name;
        std::uint32_t first_index;
        const char* material; // its .meta.json id
    };
    constexpr std::array<Part, 2> kParts{{
        {.name = "Mannequin", .first_index = 0, .material = "7cca1678-f068-4c64-ab26-a258d9f25652"},
        {.name = "Mannequin Joints",
         .first_index = 17196,
         .material = "c376a886-af66-4cdb-8f31-ca4293798ff6"},
    }};
    for (const Part& part : kParts) {
        const ecs::Entity entity = add_sandbox_entity(registry, family);
        registry.emplace<world::Transform>(entity,
                                           world::Transform{.rotation = {0.0F, 0.0F, 1.0F, 0.0F}});
        registry.emplace<ecs::Name>(entity, ecs::Name{.value = part.name});
        registry.emplace<world::MeshRenderer>(
            entity, world::MeshRenderer{.mesh = mannequin_id(), .first_index = part.first_index});
        registry.emplace<world::MaterialRef>(
            entity, world::MaterialRef{.material = core::AssetId::from_string(part.material)});
        scene.set_parent(entity, player);
    }
}

} // namespace aurore::test
