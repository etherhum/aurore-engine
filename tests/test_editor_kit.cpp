// The editor's look (ADR-0054, 0051:T002): its fonts and icons, and what a missing file does.

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <imgui.h>

#include "../editor/kit/fonts.hpp"
#include "../editor/kit/icons.hpp"
#include "../editor/kit/style.hpp"
#include "log_capture.hpp"

using namespace aurore;
namespace kit = editor::kit;

namespace {

class Context {
public:
    Context() : context_(ImGui::CreateContext()) {
        ImGui::GetIO().IniFilename = nullptr;
        // As the UI renderer says: glyphs are rasterized when they are used.
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ~Context() {
        ImGui::DestroyContext(context_);
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    Context(Context&&) = delete;
    Context& operator=(Context&&) = delete;

private:
    ImGuiContext* context_;
};

ImWchar first_character(const char* text) {
    const auto byte = [text](int i) {
        return static_cast<unsigned>(static_cast<unsigned char>(text[i]));
    };
    return static_cast<ImWchar>(((byte(0) & 0x0FU) << 12U) | ((byte(1) & 0x3FU) << 6U) |
                                (byte(2) & 0x3FU));
}

} // namespace

TEST_CASE("the interface's font has every icon and accented letters", "[editor][ui]") {
    const test::LogCapture log("EditorUI");
    const Context context;
    kit::apply_style();
    CHECK(kit::load_fonts(AURORE_EDITOR_FONTS_DIR));
    CHECK(log.count("[warning]") == 0);

    REQUIRE(ImGui::GetIO().Fonts->Fonts.Size == 1);
    ImFont& font = *ImGui::GetIO().Fonts->Fonts[0];
    // e acute, u diaeresis, l with stroke.
    for (const ImWchar letter : std::array<ImWchar, 4>{'A', 0xE9, 0xFC, 0x142}) {
        CAPTURE(letter);
        CHECK(font.IsGlyphInFont(letter));
    }
    for (const char* icon : kit::icon::kAll) {
        CAPTURE(first_character(icon));
        CHECK(font.IsGlyphInFont(first_character(icon)));
    }
}

TEST_CASE("a missing font file is logged and leaves the built-in font", "[editor][ui]") {
    const test::LogCapture log("EditorUI");
    const Context context;
    CHECK_FALSE(kit::load_fonts(std::filesystem::path(AURORE_EDITOR_FONTS_DIR) / "missing"));
    CHECK(log.count("[warning]") == 2);
    REQUIRE(ImGui::GetIO().Fonts->Fonts.Size == 1);
    CHECK(ImGui::GetIO().Fonts->Fonts[0]->IsGlyphInFont('A'));
}

TEST_CASE("a colour of the style clears an attachment to itself", "[editor][ui]") {
    const std::array<float, 4> color = kit::linear({.r = 255, .g = 0, .b = 128, .a = 51});
    CHECK(color[0] == 1.0F);
    CHECK(color[1] == 0.0F);
    CHECK(color[2] > 0.2155F);
    CHECK(color[2] < 0.2163F);
    CHECK(color[3] == 0.2F);
}
