#include "keys.hpp"

#include "hierarchy_panel.hpp"
#include "keymap.hpp"
#include "kit/gizmo.hpp"
#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "view_toolbar.hpp"

namespace aurore::editor {

std::optional<MenuCommand> pressed_command(bool playing) {
    if (kit::wants_text() || kit::any_item_active() || kit::gizmo_active() || kit::popup_open() ||
        kit::mouse().right_down) {
        return std::nullopt;
    }
    KeyContext focus = KeyContext::Anywhere;
    if (kit::window_focused(kViewWindow)) {
        focus = KeyContext::View;
    } else if (kit::window_focused(kHierarchyWindow)) {
        focus = KeyContext::Hierarchy;
    }
    const kit::Modifiers held = kit::modifiers();
    for (const KeyBinding& binding : keymap()) {
        if (binding_applies(binding, focus, playing) && binding.chord.modifiers == held &&
            kit::key_pressed(binding.chord.key)) {
            return binding.command;
        }
    }
    return std::nullopt;
}

} // namespace aurore::editor
