#include <format>
#include <utility>

#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "kit/widgets.hpp"
#include "unsaved_work.hpp"

namespace aurore::editor {

namespace {

constexpr const char* kQuestion = "unsaved_work";

const char* reason(MenuCommand command) {
    switch (command) {
    case MenuCommand::NewScene:
        return "before a new scene?";
    case MenuCommand::LoadScene:
        return "before another scene loads?";
    default:
        return "before the editor closes?";
    }
}

} // namespace

std::optional<UnsavedPrompt::Answered> UnsavedPrompt::draw(std::string_view scene,
                                                           std::size_t materials, bool unsaved) {
    if (!waiting_) {
        return std::nullopt;
    }
    if (!shown_) {
        kit::open_popup(kQuestion);
        shown_ = true;
    }
    std::optional<UnsavedAnswer> answer;
    if (const kit::Scope question = kit::modal(kQuestion)) {
        kit::text(std::format("Save the changes to {} {}", scene, reason(waiting_->command)));
        if (materials != 0) {
            kit::text_muted(std::format("{} edited material(s) are saved with it.", materials));
        }
        kit::space({.x = 0.0F, .y = kit::line_height() * 0.5F});
        if (kit::button("Save", {.active = true}) || kit::key_pressed(kit::Key::Enter)) {
            answer = UnsavedAnswer::Save;
        }
        kit::same_line();
        if (kit::button("Don't Save")) {
            answer = UnsavedAnswer::Discard;
        }
        kit::same_line();
        if (kit::button("Cancel")) {
            answer = UnsavedAnswer::Cancel;
        }
        if (!unsaved) {
            answer = UnsavedAnswer::Cancel;
        }
        if (answer) {
            kit::close_popup();
        }
    } else {
        answer = UnsavedAnswer::Cancel; // Escape closed it
    }
    if (!answer) {
        return std::nullopt;
    }
    shown_ = false;
    return Answered{.waiting = *std::exchange(waiting_, std::nullopt), .answer = *answer};
}

} // namespace aurore::editor
