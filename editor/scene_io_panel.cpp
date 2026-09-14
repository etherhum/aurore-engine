#include "scene_io_panel.hpp"

#include <imgui.h>

namespace aurore::editor {

SceneIoAction draw_scene_io_panel(char* path_buffer, std::size_t path_buffer_size) {
    SceneIoAction action{};

    ImGui::Begin("Scene");

    ImGui::TextUnformatted("Scene file:");
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::InputText("##scene_path", path_buffer, path_buffer_size);

    if (ImGui::Button("Save")) {
        action.save_clicked = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        action.load_clicked = true;
    }

    ImGui::End();

    return action;
}

} // namespace aurore::editor
