#pragma once

#include <filesystem>

namespace aurore::editor {

// A genuinely fresh editor settings state is an ImGui ini that is missing or
// holds only whitespace. Anything else - even a floating-only layout from an
// older editor build or a file this process cannot read - is an existing user
// layout and is never replaced or normalized. Pure file inspection: no ImGui,
// no deletion/migration, and no state kept between launches.
[[nodiscard]] bool dock_settings_are_fresh(const std::filesystem::path& ini_path);

} // namespace aurore::editor
