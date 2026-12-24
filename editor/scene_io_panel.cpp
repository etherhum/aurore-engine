#include "scene_io_panel.hpp"

#include <format>

#include "kit/icons.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

SceneIoAction draw_scene_io_panel(char* path_buffer, std::size_t path_buffer_size,
                                  std::size_t unresolved_mesh_count,
                                  std::size_t dirty_material_count, std::string_view light_status,
                                  std::string_view light_warning, std::string_view import_status,
                                  bool import_failed) {
    SceneIoAction action{};

    const kit::Scope window = kit::window("Scene");
    if (!window) {
        return action;
    }

    kit::text("Scene file:");
    kit::next_width(-1.0F);
    kit::text_field("##scene_path", {path_buffer, path_buffer_size});

    if (kit::button("Save", {.icon = kit::icon::kSave})) {
        action.save_clicked = true;
    }
    kit::same_line();
    if (kit::button("Load", {.icon = kit::icon::kOpen})) {
        action.load_clicked = true;
    }

    if (unresolved_mesh_count == 0) {
        kit::text_muted("All mesh references resolved");
    } else {
        kit::text(std::format("{} unresolved mesh reference(s)", unresolved_mesh_count),
                  kit::style().warning);
        kit::tooltip("These entities keep their reference and are not drawn;\n"
                     "saving preserves them. The log names each id and the cause.");
    }

    if (dirty_material_count != 0) {
        kit::text(std::format("{} unsaved material(s)", dirty_material_count),
                  kit::style().warning);
        kit::tooltip("Material edits are written by Save (with the scene).");
    }

    // Verbatim text (never a format string): the strings come from the light feed.
    kit::text(light_status);
    if (!light_warning.empty()) {
        kit::paragraph(light_warning, kit::style().warning);
    }

    if (!import_status.empty()) {
        kit::paragraph(import_status, import_failed ? kit::style().bad : kit::style().text);
    }
    return action;
}

} // namespace aurore::editor
