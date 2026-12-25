#pragma once

// One field of several owners edited together (0051:T010): what differs among them, and how an edit
// of the one that shows reaches the others.

#include <aurore/core/math.hpp>
#include <aurore/world/fields.hpp>

#include <cmath>
#include <cstddef>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <span>
#include <variant>

namespace aurore::editor {

// An edit of one field: a bit for each number that changed; a switch, a choice and a colour change
// as a whole.
struct FieldEdit {
    unsigned changed = 0;
    core::Vec3 degrees{}; // of a rotation: its angles after the edit
};

[[nodiscard]] inline core::Vec3 degrees_of(const glm::quat& rotation) {
    return glm::degrees(glm::eulerAngles(rotation));
}

// A bit for each number that is not the same in both.
[[nodiscard]] inline unsigned differences(const core::Vec3& a, const core::Vec3& b,
                                          float tolerance = 0.0F) {
    unsigned found = 0;
    for (int i = 0; i < 3; ++i) {
        if (a[i] != b[i] && !(std::abs(a[i] - b[i]) <= tolerance)) {
            found |= 1U << static_cast<unsigned>(i);
        }
    }
    return found;
}

// Whether the editor shows `field` for this owner: the range of a directional light is none.
template <typename Owner>
[[nodiscard]] bool has_field(const world::Field<Owner>& field, const Owner& owner) {
    return field.shown == nullptr || field.shown(owner);
}

template <typename Owner>
[[nodiscard]] unsigned field_differences(const world::Field<Owner>& field, const Owner& a,
                                         const Owner& b) {
    if (const auto* flag = std::get_if<bool Owner::*>(&field.member)) {
        return a.**flag != b.**flag ? 1U : 0U;
    }
    if (const auto* rotation = std::get_if<glm::quat Owner::*>(&field.member)) {
        constexpr float kSameAngle = 0.001F; // degrees: less than the Inspector shows
        return a.**rotation == b.**rotation
                   ? 0U
                   : differences(degrees_of(a.**rotation), degrees_of(b.**rotation), kSameAngle);
    }
    if (const auto* choice = std::get_if<world::ChoiceMember<Owner>>(&field.member)) {
        return choice->get(a) != choice->get(b) ? 1U : 0U;
    }
    Owner first = a;
    Owner second = b;
    const std::span<const float> left = world::field_numbers(field, first);
    const std::span<const float> right = world::field_numbers(field, second);
    unsigned found = 0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        found |= left[i] != right[i] ? 1U << i : 0U;
    }
    return found;
}

// Gives `other` what `edit` changed of `field` in `edited`, and nothing else: its other numbers
// keep their values, except those that must stay above the changed one (world::settle_field).
template <typename Owner>
void share_field(const world::Field<Owner>& field, const FieldEdit& edit, const Owner& edited,
                 Owner& other) {
    if (const auto* flag = std::get_if<bool Owner::*>(&field.member)) {
        other.** flag = edited.**flag;
    } else if (const auto* rotation = std::get_if<glm::quat Owner::*>(&field.member)) {
        core::Vec3 degrees = degrees_of(other.**rotation);
        for (int i = 0; i < 3; ++i) {
            if (((edit.changed >> static_cast<unsigned>(i)) & 1U) != 0) {
                degrees[i] = edit.degrees[i];
            }
        }
        other.** rotation = glm::quat(glm::radians(degrees));
    } else if (const auto* choice = std::get_if<world::ChoiceMember<Owner>>(&field.member)) {
        choice->set(other, choice->get(edited));
    } else {
        Owner source = edited;
        const std::span<const float> from = world::field_numbers(field, source);
        const std::span<float> to = world::field_numbers(field, other);
        for (std::size_t i = 0; i < to.size(); ++i) {
            if (((edit.changed >> i) & 1U) != 0) {
                to[i] = from[i];
            }
        }
    }
    world::settle_field(field, other);
}

} // namespace aurore::editor
