#include "automation_pipe.hpp"

#include <array>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#include "automation_rpc.hpp"
#include "automation_transport.hpp"

namespace aurore::editor {

struct AutomationPipe::Server {
    std::unique_ptr<AutomationTransport> transport;
    std::atomic_uint64_t frame{0};
    std::atomic_bool stopping{false};

    // Backpressure: the worker waits for the response before posting another
    // request. No lock is held during command execution, JSON or transport I/O.
    std::mutex mutex;
    std::condition_variable ready;
    std::optional<AutomationRequest> pending;
    std::optional<CommandResult> result;
    std::uint64_t executed = 0;
    std::thread worker;

    explicit Server(std::unique_ptr<AutomationTransport> endpoint)
        : transport(std::move(endpoint)), worker([this] { serve(); }) {}
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    ~Server() {
        {
            const std::lock_guard lock(mutex);
            stopping = true;
        }
        ready.notify_all();
        transport->interrupt();
        worker.join();
    }

    bool send(std::string line) const {
        if (line.empty()) {
            return true; // notification
        }
        line.push_back('\n');
        return transport->send(line);
    }

    bool dispatch(std::string_view line) {
        auto request = parse_automation(line, frame.load());
        if (!request) {
            return send(std::move(request.error()));
        }
        std::optional<CommandResult> response;
        std::uint64_t number = 0;
        {
            std::unique_lock lock(mutex);
            pending = std::move(*request);
            ready.wait(lock, [this] { return result || stopping; });
            if (!result) {
                return false;
            }
            response.swap(result);
            number = executed;
            *request = std::move(*pending);
            pending.reset();
        }
        return send(automation_reply(*request, *response, number));
    }

    void session() {
        std::array<char, 8192> chunk{};
        std::string line;
        bool discard = false;
        while (!stopping) {
            const auto count = transport->receive(chunk);
            if (count == 0) {
                return;
            }
            for (char c : std::string_view(chunk.data(), count)) {
                if (c == '\n') {
                    if (stopping || (!discard && !dispatch(line))) {
                        return;
                    }
                    discard = false;
                    line.clear();
                } else if (!discard) {
                    if (line.size() == kAutomationLimit) {
                        discard = true;
                        if (!send(automation_error(-32000, "Request too large", frame.load()))) {
                            return;
                        }
                    } else {
                        line.push_back(c);
                    }
                }
            }
        }
    }

    void serve() {
        while (!stopping) {
            if (transport->accept()) {
                session();
            }
            // On shutdown just close our end so the client can still collect
            // the final file.quit response.
            if (!stopping) {
                transport->disconnect();
            }
        }
    }

    void publish(CommandResult response) {
        {
            const std::lock_guard lock(mutex);
            result = std::move(response);
            executed = frame.load();
        }
        ready.notify_all();
    }
};

AutomationPipe::AutomationPipe() : AutomationPipe(open_automation_transport()) {}
AutomationPipe::AutomationPipe(std::unique_ptr<AutomationTransport> transport)
    : server_(std::make_unique<Server>(std::move(transport))) {}
AutomationPipe::~AutomationPipe() = default;
const std::string& AutomationPipe::name() const {
    return server_->transport->name();
}

void AutomationPipe::drain(const Run& run) {
    auto& server = *server_;
    ++server.frame;
    {
        const std::lock_guard lock(server.mutex);
        if (!server.pending || server.result || capture_) {
            return;
        }
    }
    // The worker cannot take pending back until publish signals ready.
    const auto& request = *server.pending;
    if (is_capture_command(request.method)) {
        capture_ = run;
        return;
    }
    server.publish(run(request.method, request.params));
}

void AutomationPipe::finish_frame(bool submitted) {
    if (capture_) {
        const auto& request = *server_->pending;
        server_->publish(submitted ? capture_(request.method, request.params)
                                   : CommandResult::failed("Frame was not submitted"));
        capture_ = {};
    }
}

} // namespace aurore::editor
