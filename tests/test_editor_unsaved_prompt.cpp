// 0051:T007: the question before unsaved work is lost, under a pointer and keys.

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <imgui.h>
#include <string>
#include <vector>

#include "../editor/keys.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/kit/menus.hpp"
#include "../editor/kit/widgets.hpp"
#include "../editor/unsaved_work.hpp"

namespace editor = aurore::editor;
namespace kit = editor::kit;
using editor::CommandResult;
using editor::MenuCommand;
using editor::UnsavedAnswer;

namespace {

constexpr float kWidth = 900.0F;
constexpr float kHeight = 600.0F;

// The question over a window that is one large button.
struct Screen {
    editor::UnsavedPrompt prompt;
    std::optional<editor::UnsavedPrompt::Answered> answered;
    std::optional<MenuCommand> key_command;
    bool unsaved = true;
    int behind = 0;
    int answers = 0;

    Screen() {
        kit::create_context(nullptr, AURORE_EDITOR_FONTS_DIR);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(kWidth, kHeight);
        io.DeltaTime = 1.0F / 60.0F;
        frame({1.0F, 1.0F});
        frame({1.0F, 1.0F});
    }
    ~Screen() {
        kit::destroy_context();
    }
    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;
    Screen(Screen&&) = delete;
    Screen& operator=(Screen&&) = delete;

    void frame(ImVec2 at, bool down = false) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(at.x, at.y);
        io.AddMouseButtonEvent(0, down);
        kit::begin_frame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(kWidth, kHeight));
        {
            const kit::Scope window = kit::window("Behind");
            behind += ImGui::Button("behind", ImVec2(kWidth, kHeight)) ? 1 : 0;
        }
        key_command = editor::pressed_command(false);
        answered = prompt.draw("scene.json", 2, unsaved);
        answers += answered ? 1 : 0;
        kit::end_frame();
    }
    void press(ImGuiKey key) {
        ImGui::GetIO().AddKeyEvent(key, true);
        frame({1.0F, 1.0F});
    }
    // The answers of the buttons from left to right, each for a question of its own.
    std::vector<UnsavedAnswer> buttons() {
        std::vector<UnsavedAnswer> found;
        for (int row = 0; row < 25 && found.empty(); ++row) {
            for (int column = 0; column < 63; ++column) {
                const ImVec2 at(200.0F + (static_cast<float>(column) * 8.0F),
                                200.0F + (static_cast<float>(row) * 8.0F));
                prompt.ask({.command = MenuCommand::Quit});
                frame(at);
                frame(at);
                frame(at, true);
                frame(at);
                if (answered && (found.empty() || found.back() != answered->answer)) {
                    found.push_back(answered->answer);
                }
            }
        }
        return found;
    }
};

} // namespace

TEST_CASE("the question has three answers and holds back what is behind it", "[editor][ui]") {
    Screen screen;
    CHECK(screen.buttons() ==
          std::vector{UnsavedAnswer::Save, UnsavedAnswer::Discard, UnsavedAnswer::Cancel});
    CHECK(screen.behind == 0);
}

TEST_CASE("Enter saves and Escape cancels, once per question", "[editor][ui]") {
    Screen screen;
    screen.prompt.ask({.command = MenuCommand::NewScene});
    // The close button while the question is open: the later command waits, one question stays.
    screen.prompt.ask({.command = MenuCommand::LoadScene, .arguments = {{"path", "a.json"}}});
    screen.frame({1.0F, 1.0F});
    CHECK(screen.prompt.asking());
    CHECK(kit::popup_open());
    screen.press(ImGuiKey_W);
    CHECK_FALSE(screen.key_command); // no shortcut acts meanwhile
    CHECK(screen.answers == 0);

    const bool save = GENERATE(true, false);
    screen.press(save ? ImGuiKey_Enter : ImGuiKey_Escape);
    REQUIRE(screen.answered);
    CHECK(screen.answered->answer == (save ? UnsavedAnswer::Save : UnsavedAnswer::Cancel));
    CHECK(screen.answered->waiting.command == MenuCommand::LoadScene);
    CHECK(screen.answered->waiting.arguments.at("path") == "a.json");
    for (int i = 0; i < 3; ++i) {
        screen.frame({1.0F, 1.0F});
    }
    CHECK(screen.answers == 1);
    CHECK_FALSE(screen.prompt.asking());
    CHECK_FALSE(kit::popup_open());
}

TEST_CASE("the question goes away when the work is saved in another way", "[editor][ui]") {
    Screen screen;
    screen.prompt.ask({.command = MenuCommand::Quit});
    screen.frame({1.0F, 1.0F});
    screen.unsaved = false;
    screen.frame({1.0F, 1.0F});
    REQUIRE(screen.answered);
    CHECK(screen.answered->answer == UnsavedAnswer::Cancel);
    screen.frame({1.0F, 1.0F});
    CHECK_FALSE(kit::popup_open());
}

TEST_CASE("an answer runs the waiting command only when nothing is lost", "[editor]") {
    std::vector<std::string> ran;
    std::string failing;
    bool unsaved = true;
    editor::AnswerOperations ops{.run =
                                     [&](std::string_view name, const nlohmann::json& arguments) {
                                         ran.push_back(std::string(name) + arguments.dump());
                                         if (name == failing) {
                                             return CommandResult::failed("no space left");
                                         }
                                         unsaved = unsaved && !name.starts_with("file.save");
                                         return CommandResult::success();
                                     },
                                 .unsaved = [&unsaved] { return unsaved; }};
    const editor::WaitingCommand load{.command = MenuCommand::LoadScene,
                                      .arguments = {{"path", "a.json"}}};
    using Names = std::vector<std::string>;

    SECTION("Cancel does nothing") {
        answer_unsaved(load, UnsavedAnswer::Cancel, ops);
        CHECK(ran.empty());
    }
    SECTION("Discard says so to the command") {
        answer_unsaved(load, UnsavedAnswer::Discard, ops);
        CHECK(ran == Names{R"(file.load_scene{"discard":true,"path":"a.json"})"});
    }
    SECTION("Save comes first") {
        answer_unsaved(load, UnsavedAnswer::Save, ops);
        CHECK(ran == Names{"file.save_scene{}", R"(file.load_scene{"path":"a.json"})"});
    }
    SECTION("Play stops before the save, and a scene without a file asks where to") {
        ops.playing = true;
        ops.has_file = false;
        answer_unsaved({.command = MenuCommand::Quit}, UnsavedAnswer::Save, ops);
        CHECK(ran == Names{"play.stop{}", "file.save_scene_as{}", "file.quit{}"});
    }
    SECTION("a failed save keeps the editor open") {
        failing = "file.save_scene";
        answer_unsaved({.command = MenuCommand::Quit}, UnsavedAnswer::Save, ops);
        CHECK(ran == Names{"file.save_scene{}"});
    }
    SECTION("so does a material that could not be written") {
        ops.unsaved = [] { return true; };
        answer_unsaved({.command = MenuCommand::Quit}, UnsavedAnswer::Save, ops);
        CHECK(ran == Names{"file.save_scene{}"});
    }
}

TEST_CASE("the title marks unsaved work", "[editor]") {
    CHECK(editor::window_title("a.json", false) == "a.json - Aurore Editor");
    CHECK(editor::window_title("a.json", true) == "a.json* - Aurore Editor");
}
