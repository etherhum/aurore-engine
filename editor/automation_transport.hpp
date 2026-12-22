#pragma once

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace aurore::editor {

// The bytes between the editor and one local client at a time: a named pipe on
// Windows, a Unix socket on macOS. Only processes of the current user are admitted.
// One worker thread uses it, and any thread may call interrupt().
class AutomationTransport {
public:
    AutomationTransport() = default;
    virtual ~AutomationTransport() = default;
    AutomationTransport(const AutomationTransport&) = delete;
    AutomationTransport& operator=(const AutomationTransport&) = delete;
    AutomationTransport(AutomationTransport&&) = delete;
    AutomationTransport& operator=(AutomationTransport&&) = delete;

    [[nodiscard]] virtual const std::string& name() const = 0;
    // Waits for the next client. False: refused, failed or interrupted.
    [[nodiscard]] virtual bool accept() = 0;
    // Waits a bounded time for some bytes. 0: closed, silent, failed or interrupted.
    [[nodiscard]] virtual std::size_t receive(std::span<char> buffer) = 0;
    // Sends everything in a bounded time.
    [[nodiscard]] virtual bool send(std::string_view bytes) = 0;
    // Drops the client with its unread bytes. Not called on shutdown, so that the
    // client can still collect the last response.
    virtual void disconnect() = 0;
    // Ends the current wait and every later one.
    virtual void interrupt() noexcept = 0;
};

// The endpoint of this process. Throws std::system_error or std::runtime_error.
[[nodiscard]] std::unique_ptr<AutomationTransport> open_automation_transport();

} // namespace aurore::editor
