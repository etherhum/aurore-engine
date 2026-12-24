#include "scene_io_panel.hpp"

#include <imgui.h>

#include "kit/icons.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

SceneIoAction draw_scene_io_panel(char* path_buffer, std::size_t path_buffer_size,
                                  std::size_t unresolved_mesh_count,
                                  std::size_t dirty_material_count, std::string_view light_status,
                                  std::string_view light_warning, std::string_view import_status,
                                  bool import_failed) {
    SceneIoAction action{};

    ImGui::Begin("Scene");

    ImGui::TextUnformatted("Scene file:");
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::InputText("##scene_path", path_buffer, path_buffer_size);

    if (kit::button("Save", {.icon = kit::icon::kSave})) {
        action.save_clicked = true;
    }
    ImGui::SameLine();
    if (kit::button("Load", {.icon = kit::icon::kOpen})) {
        action.load_clicked = true;
    }

    if (unresolved_mesh_count == 0) {
        ImGui::TextDisabled("All mesh references resolved");
    } else {
        ImGui::TextColored(ImVec4(1.0F, 0.75F, 0.2F, 1.0F), "%zu unresolved mesh reference(s)",
                           unresolved_mesh_count);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("These entities keep their reference and are not drawn;\n"
                              "saving preserves them. The log names each id and the cause.");
        }
    }

    if (dirty_material_count != 0) {
        ImGui::TextColored(ImVec4(1.0F, 0.75F, 0.2F, 1.0F), "%zu unsaved material(s)",
                           dirty_material_count);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Material edits are written by Save (with the scene).");
        }
    }

    // Verbatim text (never a format string): the strings come from the light feed.
    ImGui::TextUnformatted(light_status.data(), light_status.data() + light_status.size());
    if (!light_warning.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.75F, 0.2F, 1.0F));
        ImGui::TextWrapped("%.*s", static_cast<int>(light_warning.size()), light_warning.data());
        ImGui::PopStyleColor();
    }

    if (!import_status.empty()) {
        const int length = static_cast<int>(import_status.size());
        if (import_failed) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.35F, 0.3F, 1.0F));
            ImGui::TextWrapped("%.*s", length, import_status.data());
            ImGui::PopStyleColor();
        } else {
            ImGui::TextWrapped("%.*s", length, import_status.data());
        }
    }

    ImGui::End();

    return action;
}

} // namespace aurore::editor
