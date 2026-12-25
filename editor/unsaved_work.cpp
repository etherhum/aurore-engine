#include "unsaved_work.hpp"

#include <format>
#include <utility>

namespace aurore::editor {

std::string window_title(std::string_view scene, bool unsaved) {
    return std::format("{}{} - Aurore Editor", scene, unsaved ? "*" : "");
}

void answer_unsaved(const WaitingCommand& waiting, UnsavedAnswer answer,
                    const AnswerOperations& ops) {
    nlohmann::json arguments = waiting.arguments;
    switch (answer) {
    case UnsavedAnswer::Cancel:
        return;
    case UnsavedAnswer::Discard:
        arguments["discard"] = true;
        break;
    case UnsavedAnswer::Save: {
        const auto run = [&ops](MenuCommand command) {
            return ops.run(command_name(command), nlohmann::json::object()).ok();
        };
        if ((ops.playing && !run(MenuCommand::Stop)) ||
            !run(ops.has_file ? MenuCommand::SaveScene : MenuCommand::SaveSceneAs) ||
            ops.unsaved()) {
            return;
        }
        break;
    }
    }
    static_cast<void>(ops.run(command_name(waiting.command), arguments));
}

void UnsavedPrompt::ask(WaitingCommand waiting) {
    waiting_ = std::move(waiting);
}

} // namespace aurore::editor
