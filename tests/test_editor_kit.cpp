// The editor's look (ADR-0054, 0051:T002): its fonts and icons, and what a missing file does.

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <imgui.h>

#include "../editor/kit/fonts.hpp"
#include "../editor/kit/icons.hpp"
#include "../editor/kit/style.hpp"
#include "../editor/kit/widgets.hpp"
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

TEST_CASE("one drag in the picker of a linear colour is one edit of the widget", "[editor][ui]") {
    const Context context;
    kit::apply_style();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0F, 600.0F);
    io.DeltaTime = 1.0F / 60.0F;

    std::array<float, 3> color{0.25F, 0.5F, 0.5F};
    const std::array<float, 3> start = color;
    ImVec2 swatch;
    int activated = 0;
    int deactivated = 0;
    bool active = false;
    const auto frame = [&](ImVec2 mouse, bool down) {
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(400.0F, 200.0F));
        ImGui::Begin("Panel");
        const float swatch_side = ImGui::GetFrameHeight();
        const ImVec2 from = ImGui::GetCursorScreenPos();
        const float width = ImGui::CalcItemWidth();
        const bool changed = kit::color_edit("##color", color, kit::ColorNumbers::Hdr, true);
        activated += ImGui::IsItemActivated() ? 1 : 0;
        deactivated += ImGui::IsItemDeactivated() ? 1 : 0;
        active = ImGui::IsItemActive();
        swatch = ImVec2(from.x + width - (swatch_side * 0.5F), from.y + (swatch_side * 0.5F));
        ImGui::End();
        ImGui::Render();
        return changed;
    };

    const ImVec2 away(700.0F, 500.0F);
    frame(away, false);
    frame(away, false);
    const ImVec2 button = swatch;
    // A click on the swatch opens the picker and changes nothing.
    frame(button, false);
    frame(button, true);
    frame(button, false);
    frame(button, false);
    frame(button, false);
    CHECK(color == start);
    activated = 0;
    deactivated = 0;

    // The picker opens at the mouse; its square of saturation and value starts after the padding.
    const float inside = kit::style().padding + 20.0F;
    const ImVec2 first(button.x + inside, button.y + inside);
    const ImVec2 second(first.x + 30.0F, first.y + 10.0F);
    frame(first, false);
    CHECK(frame(first, true));
    CHECK(active);
    CHECK(frame(second, true));
    CHECK(active);
    frame(second, false);
    frame(second, false);
    CHECK_FALSE(active);
    CHECK(activated == 1);
    CHECK(deactivated == 1);
    CHECK(color != start);
}
