#include "drag_drop.hpp"

#include "backend.hpp"

namespace aurore::editor::kit {

bool dragging() {
    return ImGui::GetDragDropPayload() != nullptr;
}

Scope drag_source(const char* type, std::span<const std::byte> value) {
    const bool open = ImGui::BeginDragDropSource();
    if (open) {
        ImGui::SetDragDropPayload(type, value.data(), value.size());
        popup_background();
    }
    return {open, open ? &ImGui::EndDragDropSource : nullptr};
}

Scope drop_target() {
    const bool open = ImGui::BeginDragDropTarget();
    return {open, open ? &ImGui::EndDragDropTarget : nullptr};
}

Drop drop(const char* type, bool outline) {
    const ImGuiPayload* const payload =
        ImGui::AcceptDragDropPayload(type, outline ? ImGuiDragDropFlags_AcceptBeforeDelivery
                                                   : ImGuiDragDropFlags_AcceptPeekOnly);
    if (payload == nullptr) {
        return Drop::None;
    }
    return payload->IsDelivery() ? Drop::Released : Drop::Over;
}

std::span<const std::byte> dragged_bytes(const char* type) {
    const ImGuiPayload* const payload = ImGui::GetDragDropPayload();
    if (payload == nullptr || !payload->IsDataType(type)) {
        return {};
    }
    return {static_cast<const std::byte*>(payload->Data),
            static_cast<std::size_t>(payload->DataSize)};
}

} // namespace aurore::editor::kit
