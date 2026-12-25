// 0051:T009 (spec R6, ADR-0054 D5): clicks on the rows of the Hierarchy select one entity, several,
// or a range of the visible rows.

#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <map>
#include <string>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/hierarchy_panel.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/selection_state.hpp"

namespace editor = aurore::editor;
namespace kit = editor::kit;
using aurore::ecs::Entity;

namespace {

// ImGui swaps Ctrl and Cmd itself on a Mac: this is Cmd there.
#ifdef __APPLE__
constexpr ImGuiKey kCommand = ImGuiMod_Super;
#else
constexpr ImGuiKey kCommand = ImGuiMod_Ctrl;
#endif

// Roots A and B and D; B holds B1 and B2.
struct Panel {
    aurore::scene_io::Scene scene;
    editor::SelectionState selection;
    editor::EditHistory history;
    std::map<std::string, Entity> entities;
    std::map<std::string, float> rows; // where to click

    Panel() {
        kit::create_context(nullptr, AURORE_EDITOR_FONTS_DIR);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(400.0F, 600.0F);
        io.DeltaTime = 1.0F; // so that no two clicks are a double click
        for (const char* name : {"A", "B", "B1", "B2", "D"}) {
            const bool child = std::string(name).size() > 1;
            const Entity entity =
                editor::create_entity(scene, child ? entities.at("B") : aurore::ecs::kNullEntity);
            scene.registry().emplace<aurore::ecs::Name>(entity, aurore::ecs::Name{.value = name});
            entities[name] = entity;
        }
        frame({200.0F, 590.0F});
        find_rows();
    }
    ~Panel() {
        kit::destroy_context();
    }
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;
    Panel(Panel&&) = delete;
    Panel& operator=(Panel&&) = delete;

    void frame(ImVec2 pointer, bool down = false) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(pointer.x, pointer.y);
        io.AddMouseButtonEvent(0, down);
        kit::begin_frame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(400.0F, 600.0F));
        static_cast<void>(editor::draw_hierarchy_panel(scene, selection, history));
        kit::end_frame();
    }
    void click(float x, float y) {
        frame({x, y});
        frame({x, y}, true);
        frame({x, y});
    }
    // The first height at which a click selects each entity, below the buttons.
    void find_rows() {
        rows.clear();
        for (int step = 0; step < 58; ++step) {
            const float y = 70.0F + (4.0F * static_cast<float>(step));
            selection.clear();
            click(300.0F, y);
            for (const auto& [name, entity] : entities) {
                if (selection.selected(scene.registry()) == entity) {
                    rows.emplace(name, y + 2.0F);
                }
            }
        }
        selection.clear();
    }
    void click(const std::string& name, bool command = false, bool shift = false) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent(kCommand, command);
        io.AddKeyEvent(ImGuiMod_Shift, shift);
        click(300.0F, rows.at(name));
        io.AddKeyEvent(kCommand, false);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        frame({200.0F, 590.0F});
    }
    // The names in the order of the selection, the main one last.
    std::string selected() {
        std::string names;
        for (const Entity entity : selection.all(scene.registry())) {
            names += scene.registry().get<aurore::ecs::Name>(entity).value + " ";
        }
        return names;
    }
};

} // namespace

TEST_CASE("Cmd and Shift clicks in the Hierarchy select several entities", "[editor][ui]") {
    Panel panel;
    REQUIRE(panel.rows.size() == 5);

    panel.click("A");
    CHECK(panel.selected() == "A ");
    panel.click("D", true);
    panel.click("B1", true);
    CHECK(panel.selected() == "A D B1 ");
    panel.click("D", true);
    CHECK(panel.selected() == "A B1 ");

    panel.click("D");
    CHECK(panel.selected() == "D ");
    panel.click("B1", false, true);
    CHECK(panel.selected() == "D B2 B1 ");
    panel.click("A", false, true); // from the same row again
    CHECK(panel.selected() == "D B2 B1 B A ");
    panel.click("B2");
    panel.click("A", true);
    panel.click("B", true, true);
    CHECK(panel.selected() == "B2 A B ");
    CHECK(panel.history.undo_count() == 0);
}

TEST_CASE("A range of the Hierarchy leaves out the rows that are closed", "[editor][ui]") {
    Panel panel;
    REQUIRE(panel.rows.size() == 5);
    // The arrow of B, the only one: it closes the rows below it.
    const float arrow_row = panel.rows.at("B");
    for (int step = 0; step < 6 && panel.rows.size() == 5; ++step) {
        panel.click(4.0F + (6.0F * static_cast<float>(step)), arrow_row);
        panel.find_rows();
    }
    REQUIRE(panel.rows.size() == 3);

    panel.click("A");
    panel.click("D", false, true);
    CHECK(panel.selected() == "A B D ");
}

TEST_CASE("Dragging a row of a group reparents all of it", "[editor][ui][group]") {
    Panel panel;
    auto& registry = panel.scene.registry();
    const auto drag = [&](const std::string& from, const std::string& to) {
        const ImVec2 start(300.0F, panel.rows.at(from));
        const ImVec2 end(300.0F, panel.rows.at(to));
        panel.frame(start);
        panel.frame(start, true);
        panel.frame({start.x + 20.0F, start.y}, true);
        panel.frame(end, true);
        panel.frame(end, true);
        panel.frame(end);
        panel.frame({200.0F, 590.0F});
    };
    const auto parent = [&](const char* name) {
        const Entity entity = panel.entities.at(name);
        return registry.has<aurore::world::Parent>(entity)
                   ? registry.get<aurore::world::Parent>(entity).parent
                   : aurore::ecs::kNullEntity;
    };
    panel.click("A");
    panel.click("D", true);
    drag("A", "B");
    CHECK(parent("A") == panel.entities.at("B"));
    CHECK(parent("D") == panel.entities.at("B"));
    CHECK(panel.history.undo_count() == 1);
    REQUIRE(panel.history.undo(panel.scene, panel.selection));
    CHECK(parent("A") == aurore::ecs::kNullEntity);
    CHECK(parent("D") == aurore::ecs::kNullEntity);
    CHECK(panel.selected() == "D A "); // the pressed one is the main one

    // A row outside of the group goes alone.
    drag("B1", "A");
    CHECK(parent("B1") == panel.entities.at("A"));
    CHECK(parent("D") == aurore::ecs::kNullEntity);
    REQUIRE(panel.history.undo(panel.scene, panel.selection));

    // Without a drag, the press selects its row alone when it is let go.
    panel.click("A");
    panel.click("D", true);
    panel.frame({300.0F, panel.rows.at("A")}, true);
    CHECK(panel.selected() == "D A ");
    panel.frame({300.0F, panel.rows.at("A")});
    CHECK(panel.selected() == "A ");
    // Letting go of Cmd before the button keeps what the click made.
    ImGui::GetIO().AddKeyEvent(kCommand, true);
    panel.frame({300.0F, panel.rows.at("D")}, true);
    ImGui::GetIO().AddKeyEvent(kCommand, false);
    panel.frame({300.0F, panel.rows.at("D")});
    CHECK(panel.selected() == "A D ");
}

TEST_CASE("The search of the Hierarchy lists the entities that match", "[editor][ui]") {
    Panel panel;
    // The first height at which a click gives a text field the keyboard.
    float field = 0.0F;
    for (float y = 40.0F; y < 200.0F && field == 0.0F; y += 4.0F) {
        panel.click(150.0F, y);
        field = ImGui::GetIO().WantTextInput ? y : 0.0F;
    }
    REQUIRE(field > 0.0F);
    ImGuiIO& io = ImGui::GetIO();
    io.AddInputCharactersUTF8("b");
    panel.frame({200.0F, 590.0F});
    panel.find_rows();
    CHECK(panel.rows.size() == 3); // B, B1 and B2
    CHECK_FALSE(panel.rows.contains("A"));

    // A range goes over what shows.
    panel.click("B");
    panel.click("B2", false, true);
    CHECK(panel.selected() == "B B1 B2 ");

    // Emptied, it shows the tree again.
    panel.click(150.0F, field);
    for (int i = 0; i < 3; ++i) {
        io.AddKeyEvent(ImGuiKey_Backspace, true);
        panel.frame({200.0F, 590.0F});
        io.AddKeyEvent(ImGuiKey_Backspace, false);
        panel.frame({200.0F, 590.0F});
    }
    panel.find_rows();
    CHECK(panel.rows.size() == 5);
}
