#pragma once

// The widgets of the Inspector and the history: one interaction with a widget is one undo step, and
// the fields that `world` describes are drawn from that description (ADR-0054 Decision 6).

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/fields.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <span>
#include <string>
#include <type_traits>
#include <variant>

#include "edit_history.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

// The three numbers of a vector, for a widget that edits them.
[[nodiscard]] inline std::span<float, 3> xyz(core::Vec3& value) {
    return std::span<float, 3>(&value.x, 3);
}

struct WidgetEdit {
    bool begins = false;
    bool ends = false;
};

// What the last widget, drawn with `label`, means for the history this frame; `edited` is what it
// returned. Only the widget that began an interaction ends it: a neighbour that lets go in the same
// frame does not. The picker of a colour is a popup whose parts the widget does not report as its
// own: its first change begins the interaction, and take_abandoned_edit() ends it.
[[nodiscard]] WidgetEdit last_widget_edit(const char* label, bool edited);

// Whether an interaction is left although nothing is held any more: its widget was not drawn again,
// or it was the picker of a colour. The caller then ends what the history has open.
[[nodiscard]] bool take_abandoned_edit();

// "Mass (kg)".
[[nodiscard]] std::string field_label(const char* label, const char* unit);

// A large number that shows no decimals keeps them through a drag.
template <typename Owner>
[[nodiscard]] kit::NumberOptions number_options(const world::Field<Owner>& field,
                                                const Owner& owner, float value) {
    kit::NumberOptions options{.speed = std::max(field.step, value * field.relative_step),
                               .decimals = field.decimals,
                               .logarithmic = field.logarithmic,
                               .keep_precision = field.relative_step > 0.0F && field.decimals == 0};
    const float low = field.least != nullptr ? field.least(owner) : field.offered.low;
    const float high = field.most != nullptr ? field.most(owner) : field.offered.high;
    if (std::isfinite(low) && std::isfinite(high)) {
        options.limits = kit::Limits{low, high};
    }
    return options;
}

// Draws one field and returns whether `owner` changed.
template <typename Owner>
bool draw_field(const world::Field<Owner>& field, const char* label, Owner& owner) {
    if (const auto* flag = std::get_if<bool Owner::*>(&field.member)) {
        return kit::checkbox(label, owner.**flag);
    }
    if (const auto* rotation = std::get_if<glm::quat Owner::*>(&field.member)) {
        glm::vec3 degrees = glm::degrees(glm::eulerAngles(owner.**rotation));
        if (!kit::drag3(label, xyz(degrees), {.speed = field.step})) {
            return false;
        }
        owner.** rotation = glm::quat(glm::radians(degrees));
        return true;
    }
    if (const auto* choice = std::get_if<world::ChoiceMember<Owner>>(&field.member)) {
        const std::size_t current = choice->get(owner);
        const char* const name = choice->choices[current].label;
        if (choice->set == nullptr) {
            kit::text_muted(std::string(label) + ": " + name);
            return false;
        }
        bool changed = false;
        if (const kit::Scope list = kit::combo(label, name)) {
            for (std::size_t i = 0; i < choice->choices.size(); ++i) {
                if (kit::option(choice->choices[i].label, i == current) && i != current) {
                    choice->set(owner, i);
                    changed = true;
                }
            }
        }
        return changed;
    }
    const std::span<float> numbers = world::field_numbers(field, owner);
    if (std::holds_alternative<world::ColorMember<Owner>>(field.member)) {
        return kit::color_edit(
            label, numbers,
            field.offered.high <= 1.0F ? kit::ColorNumbers::Unit : kit::ColorNumbers::Hdr, true);
    }
    const kit::NumberOptions options = number_options(field, owner, numbers.front());
    if (numbers.size() == 3) {
        return kit::drag3(label, numbers.first<3>(), options);
    }
    return field.slider ? kit::slider(label, numbers.front(), options)
                        : kit::drag(label, numbers.front(), options);
}

// Draws every field that `world` describes for Owner. `target` reads and writes the owner, and
// begins and ends its interaction in the history. Returns whether a field changed.
template <typename Owner, typename Target> bool draw_fields(const Target& target) {
    bool changed = false;
    for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
        Owner owner = target.read();
        if (field.shown != nullptr && !field.shown(owner)) {
            continue;
        }
        const std::string label = field_label(field.label, field.unit);
        const bool edited = draw_field(field, label.c_str(), owner);
        // The choice from a list is an interaction of its own.
        const WidgetEdit edit = std::holds_alternative<world::ChoiceMember<Owner>>(field.member)
                                    ? WidgetEdit{.begins = edited, .ends = edited}
                                    : last_widget_edit(label.c_str(), edited);
        if (*field.help != '\0') {
            kit::tooltip(field.help);
        }
        if (edit.begins) {
            target.begin();
        }
        if (edited) {
            world::settle_field(field, owner);
            target.write(owner);
        }
        if (edit.ends) {
            target.end();
        }
        changed |= edited;
    }
    return changed;
}

// The described fields of an entity's component.
template <typename Component> struct ComponentTarget {
    // What the history records: the physics and Play components of an entity are one state.
    using State = std::conditional_t<std::is_same_v<Component, world::Transform> ||
                                         std::is_same_v<Component, world::Light>,
                                     Component, PhysicsState>;

    ecs::Registry& registry;
    ecs::Entity entity;
    EditHistory& history;

    [[nodiscard]] Component read() const {
        return registry.get<Component>(entity);
    }
    void begin() const {
        history.begin_edit<State>(registry, entity);
    }
    void write(const Component& value) const {
        registry.get<Component>(entity) = value;
    }
    void end() const {
        history.end_edit<State>(registry);
    }
};

template <typename Component>
bool draw_component_fields(ecs::Registry& registry, ecs::Entity entity, EditHistory& history) {
    return draw_fields<Component>(ComponentTarget<Component>{registry, entity, history});
}

// The described fields of a setting of the scene. `get` returns its value and `set` writes and
// records it.
template <typename Get, typename Set> struct SettingTarget {
    scene_io::Scene& scene;
    EditHistory& history;
    Get get;
    Set set;

    [[nodiscard]] auto read() const {
        return get();
    }
    void begin() const {
        history.begin_environment_edit(scene.registry());
    }
    template <typename Value> void write(const Value& value) const {
        set(scene, history, value);
    }
    void end() const {
        history.end_environment_edit();
    }
};

template <typename Value, typename Get, typename Set>
bool draw_setting_fields(scene_io::Scene& scene, EditHistory& history, Get get, Set set) {
    return draw_fields<Value>(SettingTarget<Get, Set>{scene, history, get, set});
}

} // namespace aurore::editor
