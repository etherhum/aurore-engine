#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <stdexcept>
#include <tlhelp32.h>

#include "pipe_client.hpp"

namespace aurore::cli {
namespace {

using Clock = Connection::Clock;

[[noreturn]] void fail(const char* operation, DWORD error = GetLastError()) {
    throw std::runtime_error(std::string(operation) + " (Windows error " + std::to_string(error) +
                             ")");
}

DWORD sole_editor() {
    HANDLE raw = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (raw == INVALID_HANDLE_VALUE) {
        fail("Cannot list editor processes");
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> snapshot(raw, CloseHandle);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot.get(), &entry)) {
        fail("Cannot read process list");
    }
    std::optional<DWORD> editor;
    do {
        if (CompareStringOrdinal(entry.szExeFile, -1, L"aurore_editor.exe", -1, TRUE) ==
            CSTR_EQUAL) {
            if (editor) {
                throw std::runtime_error("Multiple editors are running. Specify --pid.");
            }
            editor = entry.th32ProcessID;
        }
    } while (Process32NextW(snapshot.get(), &entry));
    if (GetLastError() != ERROR_NO_MORE_FILES) {
        fail("Cannot finish reading process list");
    }
    if (!editor) {
        throw std::runtime_error("No running aurore_editor.exe found");
    }
    return *editor;
}

DWORD remaining(Clock::time_point deadline) {
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
    return left.count() <= 0 ? 0 : static_cast<DWORD>(left.count());
}

struct Close {
    void operator()(HANDLE handle) const noexcept {
        CloseHandle(handle);
    }
};
using Handle = std::unique_ptr<void, Close>;

Handle open_pipe(DWORD pid) {
    const auto name = LR"(\\.\pipe\aurore-editor-)" + std::to_wstring(pid);
    const auto deadline = Clock::now() + kConnectLimit;
    for (;;) {
        HANDLE pipe = CreateFileW(
            name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            return Handle(pipe);
        }
        const DWORD error = GetLastError();
        const DWORD left = remaining(deadline);
        if (left == 0) {
            throw std::runtime_error("Editor pipe unavailable. Check --pid and --automation.");
        }
        if (error == ERROR_PIPE_BUSY) {
            WaitNamedPipeW(name.c_str(), left);
        } else if (error == ERROR_FILE_NOT_FOUND) {
            // The editor may still be starting. WaitNamedPipe returns immediately
            // when the first server instance has not yet been created.
            constexpr DWORD kStartupPollMs = 25;
            Sleep(kStartupPollMs);
        } else {
            fail("Cannot open editor pipe", error);
        }
    }
}

DWORD complete(HANDLE pipe, OVERLAPPED& op, BOOL immediate, Clock::time_point deadline) {
    DWORD count = 0;
    if (!immediate) {
        const DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) {
            fail("Editor pipe I/O failed", error);
        }
        const auto status = WaitForSingleObject(op.hEvent, remaining(deadline));
        if (status != WAIT_OBJECT_0) {
            const auto wait_error = GetLastError();
            // Cancellation is asynchronous. Reap the operation before releasing
            // its buffer, event or stack-allocated OVERLAPPED.
            CancelIoEx(pipe, &op);
            GetOverlappedResult(pipe, &op, &count, TRUE);
            if (status == WAIT_TIMEOUT) {
                throw std::runtime_error("Editor response timed out");
            }
            fail("Cannot wait for editor response", wait_error);
        }
    }
    if (!GetOverlappedResult(pipe, &op, &count, FALSE)) {
        fail("Editor pipe I/O failed");
    }
    return count;
}

class PipeConnection final : public Connection {
public:
    explicit PipeConnection(DWORD selected)
        : pipe_(open_pipe(selected)), event_(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
        if (!event_) {
            fail("Cannot create editor I/O event");
        }
        if (!GetNamedPipeServerProcessId(pipe_.get(), &pid_)) {
            fail("Cannot identify the editor pipe server");
        }
        if (pid_ != selected) {
            throw std::runtime_error("Editor pipe server does not match the selected PID");
        }
    }

    std::uint32_t pid() const noexcept override {
        return pid_;
    }

    void write(std::string_view bytes, Clock::time_point deadline) override {
        OVERLAPPED op{};
        op.hEvent = event_.get();
        const auto sent =
            WriteFile(pipe_.get(), bytes.data(), static_cast<DWORD>(bytes.size()), nullptr, &op);
        if (complete(pipe_.get(), op, sent, deadline) != bytes.size()) {
            throw std::runtime_error("Incomplete write to editor pipe");
        }
    }

    std::size_t read(std::span<char> buffer, Clock::time_point deadline) override {
        if (remaining(deadline) == 0) {
            throw std::runtime_error("Editor response timed out");
        }
        OVERLAPPED op{};
        op.hEvent = event_.get();
        const auto started =
            ReadFile(pipe_.get(), buffer.data(), static_cast<DWORD>(buffer.size()), nullptr, &op);
        return complete(pipe_.get(), op, started, deadline);
    }

private:
    Handle pipe_;
    Handle event_;
    ULONG pid_ = 0;
};

} // namespace

std::unique_ptr<Connection> connect_editor(std::optional<std::uint32_t> pid) {
    return std::make_unique<PipeConnection>(pid ? *pid : sole_editor());
}

} // namespace aurore::cli
