#include "status_line.hpp"

#include <format>

#include "kit/frame.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

void draw_status_line(const StatusLine& status) {
    const kit::Scope bar = kit::status_bar();
    if (!bar) {
        return;
    }
    kit::text(status.scene);
    kit::tooltip(status.scene_path);
    kit::separator();
    kit::text_muted(status.lights);
    if (!status.light_warning.empty()) {
        kit::separator();
        constexpr float kWarningWidth = 320.0F;
        kit::text_within(kWarningWidth, status.light_warning, kit::style().warning);
    }
    if (status.unresolved_meshes != 0) {
        kit::separator();
        kit::text(std::format("{} unresolved mesh reference(s)", status.unresolved_meshes),
                  kit::style().warning);
        kit::tooltip("These entities keep their reference and are not drawn;\n"
                     "saving preserves them. The log names each id and the cause.");
    }
    if (status.unsaved_materials != 0) {
        kit::separator();
        kit::text(std::format("{} unsaved material(s)", status.unsaved_materials),
                  kit::style().warning);
        kit::tooltip("Material edits are written by File > Save Scene.");
    }
    if (!status.message.empty()) {
        kit::separator();
        kit::text_within(kit::available().x, status.message,
                         status.failed ? kit::style().bad : kit::style().text);
    }
}

} // namespace aurore::editor
