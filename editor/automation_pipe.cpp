#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "automation_pipe.hpp"
#include <windows.h>

#include <aclapi.h>
#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>
#include <vector>

#include "automation_rpc.hpp"

namespace aurore::editor {
namespace {

struct Close {
    void operator()(HANDLE handle) const {
        CloseHandle(handle);
    }
};
using Handle = std::unique_ptr<void, Close>;

[[noreturn]] void fail(const char* operation, DWORD code = GetLastError()) {
    throw std::system_error(static_cast<int>(code), std::system_category(), operation);
}

Handle event(bool manual) {
    Handle result(CreateEventW(nullptr, manual, FALSE, nullptr));
    if (!result) {
        fail("CreateEvent");
    }
    return result;
}

Handle listen(const std::string& path) {
    HANDLE raw = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw)) {
        fail("OpenProcessToken");
    }
    const Handle token(raw);
    DWORD size = 0;
    if (GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size) ||
        GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
        fail("TokenUser size");
    }
    std::vector<std::byte> user(size);
    if (!GetTokenInformation(token.get(), TokenUser, user.data(), size, &size)) {
        fail("TokenUser");
    }

    // One explicit allow ACE. Never fall back to the default pipe descriptor.
    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = GENERIC_READ | GENERIC_WRITE;
    access.grfAccessMode = SET_ACCESS;
    BuildTrusteeWithSidW(&access.Trustee, reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid);
    PACL acl = nullptr;
    const DWORD status = SetEntriesInAclW(1, &access, nullptr, &acl);
    if (status != ERROR_SUCCESS) {
        fail("SetEntriesInAcl", status);
    }
    const std::unique_ptr<void, decltype(&LocalFree)> owner(acl, LocalFree);
    SECURITY_DESCRIPTOR descriptor{};
    if (!InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE)) {
        fail("Pipe security descriptor");
    }
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), &descriptor, FALSE};
    constexpr DWORD buffer = 65536;
    const std::wstring name(path.begin(), path.end());
    HANDLE pipe = CreateNamedPipeW(
        name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, buffer,
        buffer, 0, &security);
    if (pipe == INVALID_HANDLE_VALUE) {
        fail("CreateNamedPipe");
    }
    return Handle(pipe);
}

} // namespace

struct AutomationPipe::Server {
    const std::string path = R"(\\.\pipe\aurore-editor-)" + std::to_string(GetCurrentProcessId());
    Handle pipe = listen(path);
    Handle stop = event(true);
    Handle io = event(true);
    Handle ready = event(false);
    std::atomic_uint64_t frame{0};

    // Backpressure: the worker waits for the response before posting another
    // request. No lock is held during command execution, JSON or pipe I/O.
    std::mutex mutex;
    std::optional<AutomationRequest> pending;
    std::optional<CommandResult> result;
    std::uint64_t executed = 0;
    std::thread worker{[this] { serve(); }};

    ~Server() {
        SetEvent(stop.get());
        worker.join();
    }

    // Always reap cancelled I/O before reusing its event or releasing buffers.
    bool complete(OVERLAPPED& op, DWORD& count, DWORD timeout) const {
        const std::array<HANDLE, 2> events{io.get(), stop.get()};
        if (WaitForMultipleObjects(2, events.data(), FALSE, timeout) != WAIT_OBJECT_0) {
            CancelIoEx(pipe.get(), &op);
            GetOverlappedResult(pipe.get(), &op, &count, TRUE);
            return false;
        }
        return GetOverlappedResult(pipe.get(), &op, &count, FALSE) != FALSE;
    }

    bool stopping() const {
        return WaitForSingleObject(stop.get(), 0) == WAIT_OBJECT_0;
    }

    bool connect() const {
        OVERLAPPED op{};
        op.hEvent = io.get();
        DWORD count = 0;
        if (ConnectNamedPipe(pipe.get(), &op)) {
            return true;
        }
        const DWORD error = GetLastError();
        return error == ERROR_PIPE_CONNECTED ||
               (error == ERROR_IO_PENDING && complete(op, count, INFINITE));
    }

    static constexpr DWORD timeout_ms = 10000;
    bool send(std::string line) const {
        if (line.empty()) {
            return true; // notification
        }
        line.push_back('\n');
        OVERLAPPED op{};
        op.hEvent = io.get();
        DWORD count = 0;
        const bool ok =
            WriteFile(pipe.get(), line.data(), static_cast<DWORD>(line.size()), &count, &op) ||
            (GetLastError() == ERROR_IO_PENDING && complete(op, count, timeout_ms));
        return ok && count == line.size();
    }

    bool dispatch(std::string_view line) {
        auto request = parse_automation(line, frame.load());
        if (!request) {
            return send(std::move(request.error()));
        }
        {
            const std::lock_guard lock(mutex);
            pending = std::move(*request);
        }
        const std::array<HANDLE, 2> events{ready.get(), stop.get()};
        if (WaitForMultipleObjects(2, events.data(), FALSE, INFINITE) != WAIT_OBJECT_0) {
            return false;
        }
        std::optional<CommandResult> response;
        std::uint64_t number = 0;
        {
            const std::lock_guard lock(mutex);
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
        while (!stopping()) {
            OVERLAPPED op{};
            op.hEvent = io.get();
            DWORD count = 0;
            if (!ReadFile(pipe.get(), chunk.data(), static_cast<DWORD>(chunk.size()), &count,
                          &op) &&
                (GetLastError() != ERROR_IO_PENDING || !complete(op, count, timeout_ms))) {
                return;
            }
            if (count == 0) {
                return;
            }
            for (char c : std::string_view(chunk.data(), count)) {
                if (c == '\n') {
                    if (stopping() || (!discard && !dispatch(line))) {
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
        while (!stopping()) {
            if (connect()) {
                session();
            }
            // Disconnect discards unread bytes. On shutdown just close our end
            // so the client can still collect the final file.quit response.
            if (!stopping()) {
                DisconnectNamedPipe(pipe.get());
            }
        }
    }

    void publish(CommandResult response) {
        {
            const std::lock_guard lock(mutex);
            result = std::move(response);
            executed = frame.load();
        }
        SetEvent(ready.get());
    }
};

AutomationPipe::AutomationPipe() : server_(std::make_unique<Server>()) {}
AutomationPipe::~AutomationPipe() = default;
const std::string& AutomationPipe::name() const {
    return server_->path;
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
    if (request.method == "capture_view") {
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
