#include "fonts.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <array>
#include <imgui.h>
#include <system_error>

#include "style.hpp"

namespace aurore::editor::kit {

namespace {

// Lucide's icons are in this private range, where Inter has other glyphs.
constexpr std::array<ImWchar, 3> kIconRange{0xE000, 0xF8FF, 0};
// Lucide draws on a square of the font's height, Inter's capitals stand on the baseline: this
// share of the height centres an icon on the capitals.
constexpr float kIconDrop = 0.17F;

bool found(const std::filesystem::path& file, const char* effect) {
    std::error_code ignored;
    if (std::filesystem::is_regular_file(file, ignored)) {
        return true;
    }
    AURORE_LOG_WARN("EditorUI", "Font {} is missing: {}.", core::to_utf8(file), effect);
    return false;
}

} // namespace

bool load_fonts(const std::filesystem::path& directory) {
    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    const float size = style().font_size;

    ImFontConfig text;
    text.GlyphExcludeRanges = kIconRange.data();
    const std::filesystem::path inter = directory / "Inter-Regular.ttf";
    bool complete = found(inter, "the interface uses the built-in font");
    if (!complete ||
        atlas.AddFontFromFileTTF(core::to_utf8(inter).c_str(), size, &text) == nullptr) {
        atlas.AddFontDefault();
        complete = false;
    }

    ImFontConfig icons;
    icons.MergeMode = true;
    icons.GlyphOffset.y = size * kIconDrop;
    const std::filesystem::path lucide = directory / "Lucide.ttf";
    if (!found(lucide, "icons are not shown") ||
        atlas.AddFontFromFileTTF(core::to_utf8(lucide).c_str(), size, &icons) == nullptr) {
        complete = false;
    }
    return complete;
}

} // namespace aurore::editor::kit
