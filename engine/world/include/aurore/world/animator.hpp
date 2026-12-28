#pragma once

#include <array>
#include <cstddef>
#include <string>

namespace aurore::world {

// The clips of a skinned model that a character plays (ADR-0057 Decision 3), by their names in the
// file of the model. It moves the mesh of its own entity and of the children that a model with
// several materials has. An empty name is a role without a clip; a name that the model does not
// have is kept. Both play the role's fallback.
struct Animator {
    std::string idle{};
    std::string walk{};
    std::string run{};
    std::string jump{};
    std::string fall{};
    std::string land{};
    friend bool operator==(const Animator&, const Animator&) = default;
};

struct AnimatorRole {
    const char* name; // in the scene file
    const char* label;
    std::string Animator::* clip;
    std::size_t fallback; // in kAnimatorRoles; the idle's own: it has none
};
inline constexpr std::array<AnimatorRole, 6> kAnimatorRoles{{
    {.name = "idle", .label = "Idle", .clip = &Animator::idle, .fallback = 0},
    {.name = "walk", .label = "Walk", .clip = &Animator::walk, .fallback = 0},
    {.name = "run", .label = "Run", .clip = &Animator::run, .fallback = 1},
    {.name = "jump", .label = "Jump", .clip = &Animator::jump, .fallback = 4},
    {.name = "fall", .label = "Fall", .clip = &Animator::fall, .fallback = 0},
    {.name = "land", .label = "Land", .clip = &Animator::land, .fallback = 4},
}};

} // namespace aurore::world
