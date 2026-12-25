#include "inspector_fields.hpp"

#include <cstdint>
#include <utility>

#include "kit/input.hpp"

namespace aurore::editor {

namespace {

std::uint32_t g_edited_widget = 0; // whose interaction is open, by kit::item_name; 0: none

} // namespace

WidgetEdit last_widget_edit(const char* label, bool edited) {
    const std::uint32_t widget = kit::item_name(label);
    WidgetEdit edit;
    const bool in_popup =
        edited && g_edited_widget != widget && !kit::item_active() && !kit::item_deactivated();
    if (kit::item_activated() || in_popup) {
        edit.begins = true;
        g_edited_widget = widget;
    }
    if (kit::item_deactivated() && g_edited_widget == widget) {
        edit.ends = true;
        g_edited_widget = 0;
    }
    return edit;
}

bool take_abandoned_edit() {
    return !kit::any_item_active() && std::exchange(g_edited_widget, 0U) != 0;
}

std::string mixed_help(const char* help) {
    const std::string note = "The selected entities have different values.";
    return *help == '\0' ? note : std::string(help) + "\n" + note;
}

std::string field_label(const char* label, const char* unit) {
    return *unit == '\0' ? label : std::string(label) + " (" + unit + ")";
}

} // namespace aurore::editor
