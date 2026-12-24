// The editor's look and widgets (ADR-0054, 0051:T002 and T003): fonts and icons, what a missing
// file does, and what the pointer does to each kind of widget.

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <filesystem>
#include <functional>
#include <imgui.h>
#include <optional>
#include <string>

#include "../editor/kit/drag_drop.hpp"
#include "../editor/kit/fonts.hpp"
#include "../editor/kit/icons.hpp"
#include "../editor/kit/input.hpp"
#include "../editor/kit/menus.hpp"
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

// One window that shows `content`, driven by a pointer. It counts the edits of the last widget.
class Screen {
public:
    explicit Screen(std::function<void()> content) : content_(std::move(content)) {
        kit::apply_style();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(800.0F, 600.0F);
        io.DeltaTime = 1.0F / 60.0F;
        frame({700.0F, 500.0F}, false);
        frame({700.0F, 500.0F}, false);
    }

    void frame(ImVec2 pointer, bool down) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(pointer.x, pointer.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 40.0F)); // below a menu bar
        ImGui::SetNextWindowSize(ImVec2(400.0F, 400.0F));
        {
            const kit::Scope window = kit::window("Panel");
            content_();
        }
        ImGui::Render();
    }
    void click(ImVec2 at) {
        frame(at, false);
        frame(at, true);
        frame(at, false);
        frame(at, false);
    }
    void drag(ImVec2 from, ImVec2 to) {
        frame(from, false);
        frame(from, true);
        frame({(from.x + to.x) * 0.5F, (from.y + to.y) * 0.5F}, true);
        frame(to, true);
        frame(to, false);
        frame(to, false);
    }

private:
    Context context_;
    std::function<void()> content_;
};

struct Edits {
    int begun = 0;
    int ended = 0;
    int changed = 0;
    ImVec2 middle;

    // Right after the widget.
    void track(bool change) {
        begun += kit::item_activated() ? 1 : 0;
        ended += kit::item_deactivated() ? 1 : 0;
        changed += change ? 1 : 0;
        const kit::Rect rect = kit::item_rect();
        middle = {(rect.min_x + rect.max_x) * 0.5F, (rect.min_y + rect.max_y) * 0.5F};
    }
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

TEST_CASE("a dragged number and a slider are one edit each and keep their limits", "[editor][ui]") {
    float number = 1.0F;
    std::array<float, 3> three{1.0F, 2.0F, 3.0F};
    float share = 0.5F;
    std::uint32_t count = 2;
    std::array<Edits, 4> edits;
    Screen screen([&] {
        kit::next_width(200.0F);
        edits[0].track(kit::drag("##number", number, {.speed = 1.0F, .limits = {{0.0F, 20.0F}}}));
        kit::next_width(300.0F);
        edits[1].track(kit::drag3("##three", three, {.speed = 1.0F}));
        kit::next_width(200.0F);
        edits[2].track(kit::slider("##share", share, {.limits = {{0.0F, 1.0F}}}));
        kit::next_width(200.0F);
        edits[3].track(kit::slider("##count", count, 1, 8));
    });
    for (Edits& edit : edits) {
        CHECK(edit.begun == 0);
        CHECK(edit.changed == 0);
        screen.drag(edit.middle, {edit.middle.x + 60.0F, edit.middle.y});
        CHECK(edit.begun == 1);
        CHECK(edit.ended == 1);
        CHECK(edit.changed >= 1);
    }
    CHECK(number == 20.0F);
    CHECK(three[0] == 1.0F); // the second of the three was dragged
    CHECK(three[1] > 2.0F);
    CHECK(three[2] == 3.0F);
    CHECK(share > 0.7F);
    CHECK(share < 0.9F);
    CHECK(count > 4);
}

TEST_CASE("a checkbox is one edit, and nothing happens to a disabled widget", "[editor][ui]") {
    bool on = false;
    bool locked = false;
    int clicks = 0;
    Edits edit;
    ImVec2 locked_at;
    ImVec2 button_at;
    Screen screen([&] {
        edit.track(kit::checkbox("On", on));
        const kit::Scope off = kit::disabled(true);
        kit::checkbox("Locked", locked);
        locked_at = {kit::item_rect().min_x + 5.0F, kit::item_rect().min_y + 5.0F};
        clicks += kit::button("Locked button") ? 1 : 0;
        button_at = {kit::item_rect().min_x + 5.0F, kit::item_rect().min_y + 5.0F};
    });
    screen.click(edit.middle);
    CHECK(on);
    CHECK(edit.begun == 1);
    CHECK(edit.ended == 1);
    CHECK(edit.changed == 1);
    screen.click(locked_at);
    screen.click(button_at);
    CHECK_FALSE(locked);
    CHECK(clicks == 0);
}

TEST_CASE("a choice goes on the next line where the room ends", "[editor][ui]") {
    static constexpr std::array<const char*, 3> kNames = {"First", "Second", "Third"};
    std::size_t chosen = 0;
    int changes = 0;
    float width = 0.0F;
    kit::Rect last;
    kit::Vec2 start;
    Screen screen([&] {
        const kit::Scope part = kit::child("part", {.x = width, .y = 0.0F});
        start = kit::cursor();
        changes += kit::choice("which", kNames, chosen) ? 1 : 0;
        last = kit::item_rect();
    });
    CHECK(last.min_y == start.y);
    screen.click({last.min_x + 5.0F, last.min_y + 5.0F});
    CHECK(chosen == 2);
    CHECK(changes == 1);

    width = 120.0F;
    screen.frame({700.0F, 500.0F}, false);
    screen.frame({700.0F, 500.0F}, false);
    CHECK(last.min_y > start.y);
    CHECK(last.max_x <= start.x + width);
}

TEST_CASE("a combo opens under its field and shows any name as it is", "[editor][ui]") {
    // As a label, both names would be cut at "##" and be the same widget.
    const std::array<std::string, 2> names{"rock##one", "rock##two"};
    std::optional<std::size_t> chosen;
    kit::Rect field;
    std::array<kit::Rect, 2> lines;
    bool open = false;
    Screen screen([&] {
        const kit::Vec2 at = kit::cursor();
        field = {.min_x = at.x, .min_y = at.y, .max_x = at.x + 100.0F, .max_y = at.y + 20.0F};
        const kit::Scope list = kit::combo("Name", chosen ? names[*chosen] : "none");
        open = static_cast<bool>(list);
        for (std::size_t i = 0; open && i < names.size(); ++i) {
            if (kit::option(names[i], chosen == i)) {
                chosen = i;
            }
            lines[i] = kit::item_rect();
        }
    });
    CHECK_FALSE(open);
    screen.click({field.min_x + 5.0F, field.min_y + 5.0F});
    CHECK(open);
    CHECK(lines[0].min_y > field.min_y);
    // Wide enough for the whole name.
    CHECK(lines[1].max_x - lines[1].min_x > 20.0F);
    screen.click({lines[1].min_x + 5.0F, lines[1].min_y + 5.0F});
    CHECK(chosen == 1);
    CHECK_FALSE(open);
}

TEST_CASE("sections and rows open and close, and a leaf has nothing below it", "[editor][ui]") {
    bool section = false;
    bool row = false;
    bool leaf = false;
    int selected = 0;
    std::array<kit::Rect, 3> rects;
    Screen screen([&] {
        section = kit::section("Section");
        rects[0] = kit::item_rect();
        {
            const kit::Scope below = kit::tree_row("row", "parent##name");
            row = static_cast<bool>(below);
            selected += kit::item_clicked() ? 1 : 0;
            rects[1] = kit::item_rect();
        }
        const kit::Scope none = kit::tree_row("leaf", "leaf", {.leaf = true});
        leaf = static_cast<bool>(none);
        rects[2] = kit::item_rect();
    });
    CHECK(section);
    CHECK(row);
    CHECK_FALSE(leaf);
    // Rows are as high as their text, and a header as a field.
    CHECK(rects[2].max_y - rects[2].min_y == kit::style().font_size);
    CHECK(rects[0].max_y - rects[0].min_y > kit::style().font_size);

    screen.click({rects[0].min_x + 60.0F, rects[0].min_y + 5.0F});
    CHECK_FALSE(section);
    // The text of a row selects it; its arrow opens it.
    screen.click({rects[1].min_x + 80.0F, rects[1].min_y + 5.0F});
    CHECK(selected == 1);
    CHECK(row);
    screen.click({rects[1].min_x + 10.0F, rects[1].min_y + 5.0F});
    CHECK_FALSE(row);
}

TEST_CASE("a value is dragged from one widget to another as a copy", "[editor][ui]") {
    struct Thing {
        int number = 0;
    };
    Edits source;
    Edits target;
    int received = 0;
    int over = 0;
    Screen screen([&] {
        kit::button("From here");
        source.track(false);
        if (const kit::Scope drag = kit::drag_source("THING", Thing{.number = 7})) {
            kit::text("seven");
        }
        kit::button("To here");
        target.track(false);
        if (const kit::Scope drop = kit::drop_target()) {
            CHECK_FALSE(kit::dragged<Thing>("OTHER"));
            const kit::Drop state = kit::drop("THING");
            over += state == kit::Drop::Over ? 1 : 0;
            if (state == kit::Drop::Released) {
                received = kit::dragged<Thing>("THING").value_or(Thing{}).number;
            }
        }
    });
    screen.drag(source.middle, target.middle);
    CHECK(over > 0);
    CHECK(received == 7);
    CHECK_FALSE(kit::dragging());
}

TEST_CASE("a hovered button changes over a few frames, then rests", "[editor][ui]") {
    Edits edit;
    ImVector<ImU8> drawn;
    Screen screen([&] {
        edit.track(kit::button("Rest"));
        // What the window's list holds of our shapes.
        drawn = ImGui::GetWindowDrawList()->_CallbacksDataBuf;
    });
    const auto same = [](const ImVector<ImU8>& a, const ImVector<ImU8>& b) {
        return a.Size == b.Size &&
               std::memcmp(a.Data, b.Data, static_cast<std::size_t>(a.Size)) == 0;
    };
    const ImVector<ImU8> resting = drawn;
    REQUIRE(resting.Size > 0);
    screen.frame(edit.middle, false);
    screen.frame(edit.middle, false);
    const ImVector<ImU8> between = drawn;
    CHECK_FALSE(same(resting, between));
    const int frames = static_cast<int>(kit::style().transition * 60.0F) + 2;
    for (int i = 0; i < frames; ++i) {
        screen.frame(edit.middle, false);
    }
    const ImVector<ImU8> hovered = drawn;
    CHECK_FALSE(same(between, hovered));
    screen.frame(edit.middle, false);
    CHECK(same(hovered, drawn));
    for (int i = 0; i < frames; ++i) {
        screen.frame({700.0F, 500.0F}, false);
    }
    CHECK(same(resting, drawn));
}

TEST_CASE("a menu of the bar and a popup give the chosen item once and close", "[editor][ui]") {
    int saved = 0;
    int locked = 0;
    int deleted = 0;
    bool menu_open = false;
    bool popup_open = false;
    std::array<kit::Rect, 3> items;
    kit::Rect button;
    Screen screen([&] {
        if (const kit::Scope bar = kit::menu_bar()) {
            const kit::Scope file = kit::menu("File");
            menu_open = static_cast<bool>(file);
            if (file) {
                saved += kit::menu_item("Save", {.shortcut = "Ctrl+S"}) ? 1 : 0;
                items[0] = kit::item_rect();
                locked += kit::menu_item("Locked", {.enabled = false}) ? 1 : 0;
                items[1] = kit::item_rect();
            }
        }
        if (kit::button("More")) {
            kit::open_popup("more");
        }
        button = kit::item_rect();
        const kit::Scope more = kit::popup("more");
        popup_open = static_cast<bool>(more);
        if (more) {
            deleted += kit::menu_item("Delete") ? 1 : 0;
            items[2] = kit::item_rect();
        }
    });
    const auto middle = [](const kit::Rect& rect) {
        return ImVec2((rect.min_x + rect.max_x) * 0.5F, (rect.min_y + rect.max_y) * 0.5F);
    };
    CHECK_FALSE(kit::popup_open());
    screen.click({20.0F, 8.0F});
    REQUIRE(menu_open);
    CHECK(kit::popup_open());
    screen.click(middle(items[1]));
    CHECK(locked == 0);
    CHECK(menu_open);
    screen.click(middle(items[0]));
    CHECK(saved == 1);
    CHECK_FALSE(menu_open);

    screen.click(middle(button));
    REQUIRE(popup_open);
    screen.click(middle(items[2]));
    CHECK(deleted == 1);
    CHECK_FALSE(popup_open);
    CHECK_FALSE(kit::popup_open());
}
