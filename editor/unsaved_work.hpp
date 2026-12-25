#pragma once

// The question before unsaved work is lost (0051:T007, ADR-0054 Decision 3).

#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

#include "menu_bar.hpp"

namespace aurore::editor {

enum class UnsavedAnswer : std::uint8_t { Save, Discard, Cancel };

// The command that waits for the answer: Quit, New Scene or Load Scene.
struct WaitingCommand {
    MenuCommand command = MenuCommand::Quit;
    nlohmann::json arguments = nlohmann::json::object();
};

// "starter_scene.json* - Aurore Editor": the mark means unsaved work.
[[nodiscard]] std::string window_title(std::string_view scene, bool unsaved);

struct AnswerOperations {
    std::function<CommandResult(std::string_view name, const nlohmann::json& arguments)> run;
    std::function<bool()> unsaved;
    bool playing = false;
    // False for a scene that was never written: Save asks where to.
    bool has_file = true;
};

// Save stops Play, saves, and runs the waiting command only when nothing is left unsaved: a failed
// save, or a closed file dialog, keeps everything as it is. Discard runs it. Cancel does nothing.
void answer_unsaved(const WaitingCommand& waiting, UnsavedAnswer answer,
                    const AnswerOperations& ops);

// The window with the question, over everything else.
class UnsavedPrompt {
public:
    // A second command takes the place of the one that waits: there is one question at a time.
    void ask(WaitingCommand waiting);
    [[nodiscard]] bool asking() const noexcept {
        return waiting_.has_value();
    }

    struct Answered {
        WaitingCommand waiting;
        UnsavedAnswer answer = UnsavedAnswer::Cancel;
    };
    // Once a frame, outside every window. `unsaved` false withdraws the question: the work was
    // saved in another way meanwhile. Enter saves, Escape cancels.
    [[nodiscard]] std::optional<Answered> draw(std::string_view scene, std::size_t materials,
                                               bool unsaved);

private:
    std::optional<WaitingCommand> waiting_;
    bool shown_ = false;
};

} // namespace aurore::editor
