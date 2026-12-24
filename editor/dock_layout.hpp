#pragma once

#include <imgui.h>

namespace aurore::editor {

// Builds the first-launch arrangement inside the editor's central dockspace: a
// left column (Hierarchy over Inspector over Scene), the Assets window as a bottom
// strip and the Viewport and Renderer tabs filling the rest, the Renderer one in
// front when `renderer_in_front` (scenarios, which render only that view). Call exactly once, right
// after DockSpaceOverViewport() returned `dockspace_id`, and only when dock_settings_are_fresh()
// was true at startup or no settings file is used, so a saved or customized layout is never
// replaced. Returns false (and changes nothing) while the host work area is not yet usable, e.g. a
// minimized window.
bool apply_fresh_dock_layout(ImGuiID dockspace_id, bool renderer_in_front = false);

} // namespace aurore::editor
