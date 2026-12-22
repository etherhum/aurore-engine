#pragma once

#include <functional>
#include <memory>
#include <string>

#include "command_registry.hpp"

namespace aurore::editor {

class AutomationTransport;

// One local client at a time, with one outstanding request. The worker never
// touches editor state. Only the frame thread calls drain and finish_frame.
class AutomationPipe {
public:
    using Run = std::function<CommandResult(std::string_view, const nlohmann::json&)>;
    AutomationPipe();
    explicit AutomationPipe(std::unique_ptr<AutomationTransport> transport);
    ~AutomationPipe();
    AutomationPipe(const AutomationPipe&) = delete;
    AutomationPipe& operator=(const AutomationPipe&) = delete;

    [[nodiscard]] const std::string& name() const;
    void drain(const Run& run);
    void finish_frame(bool submitted);

private:
    struct Server;
    std::unique_ptr<Server> server_;
    Run capture_;
};

} // namespace aurore::editor
