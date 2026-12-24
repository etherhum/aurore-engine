#pragma once

#include <filesystem>

namespace aurore::editor::kit {

// The interface's font for the current ImGui context: Inter-Regular.ttf with the icons of
// Lucide.ttf, rasterized when used and at the density of the display. A missing file is logged:
// without Inter the built-in font is used, without Lucide the icons show as its fallback glyph.
// Returns whether both were found.
bool load_fonts(const std::filesystem::path& directory);

} // namespace aurore::editor::kit
