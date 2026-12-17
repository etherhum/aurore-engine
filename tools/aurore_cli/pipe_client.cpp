#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "pipe_client.hpp"
#include <windows.h>

#include <array>
#include <stdexcept>
#include <tlhelp32.h>
#include <utility>

#include "../../editor/automation_rpc.hpp"

namespace aurore::cli {
namespace {

constexpr DWORD kConnectMs = 3000;
constexpr DWORD kExchangeMs = 15000;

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

// Use a single deadline across all chunks, even if a peer keeps sending bytes.
DWORD remaining(ULONGLONG deadline) {
    const auto now = GetTickCount64();
    return now >= deadline ? 0 : static_cast<DWORD>(deadline - now);
}

HANDLE connect_editor(DWORD pid) {
    const auto name = LR"(\\.\pipe\aurore-editor-)" + std::to_wstring(pid);
    const auto deadline = GetTickCount64() + kConnectMs;
    for (;;) {
        HANDLE pipe = CreateFileW(
            name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            return pipe;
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

DWORD complete(HANDLE pipe, OVERLAPPED& op, BOOL immediate, ULONGLONG deadline) {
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

std::string read_reply(HANDLE pipe, HANDLE event, ULONGLONG deadline) {
    std::string line;
    std::array<char, 8192> chunk{};
    for (;;) {
        if (remaining(deadline) == 0) {
            throw std::runtime_error("Editor response timed out");
        }
        OVERLAPPED op{};
        op.hEvent = event;
        const auto read =
            ReadFile(pipe, chunk.data(), static_cast<DWORD>(chunk.size()), nullptr, &op);
        const auto count = complete(pipe, op, read, deadline);
        if (count == 0) {
            throw std::runtime_error("Editor disconnected before sending a complete reply");
        }
        const std::string_view bytes(chunk.data(), count);
        const auto lf = bytes.find('\n');
        line.append(bytes.substr(0, lf));
        if (line.size() > editor::kAutomationLimit) {
            throw std::runtime_error("Editor reply exceeds the automation limit");
        }
        if (lf != std::string_view::npos) {
            if (lf + 1 != count) {
                throw std::runtime_error("Unexpected bytes after editor reply");
            }
            if (line.ends_with('\r')) {
                line.pop_back();
            }
            return line;
        }
    }
}

} // namespace

void PipeClient::Close::operator()(void* handle) const noexcept {
    CloseHandle(handle);
}

PipeClient::PipeClient(std::optional<std::uint32_t> pid) {
    const DWORD selected = pid ? *pid : sole_editor();
    pipe_.reset(connect_editor(selected));
    ULONG server = 0;
    if (!GetNamedPipeServerProcessId(pipe_.get(), &server)) {
        fail("Cannot identify the editor pipe server");
    }
    if (server != selected) {
        throw std::runtime_error("Editor pipe server does not match the selected PID");
    }
    pid_ = server;
}

std::string PipeClient::exchange(std::string_view request) {
    if (!pipe_) {
        throw std::runtime_error("Editor connection is closed");
    }
    if (request.size() > editor::kAutomationLimit || request.contains('\n')) {
        throw std::runtime_error("Expected one automation request of at most 1 MiB");
    }
    std::string line(request);
    line.push_back('\n');
    const std::unique_ptr<void, Close> event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!event) {
        fail("Cannot create editor I/O event");
    }
    // Keep the connection only on a complete exchange. A late reply after a
    // timeout must never be confused with the response to another command.
    auto active = std::move(pipe_);
    const auto deadline = GetTickCount64() + kExchangeMs;
    OVERLAPPED op{};
    op.hEvent = event.get();
    const auto sent =
        WriteFile(active.get(), line.data(), static_cast<DWORD>(line.size()), nullptr, &op);
    if (complete(active.get(), op, sent, deadline) != line.size()) {
        throw std::runtime_error("Incomplete write to editor pipe");
    }
    auto reply = read_reply(active.get(), event.get(), deadline);
    pipe_ = std::move(active);
    return reply;
}

} // namespace aurore::cli
