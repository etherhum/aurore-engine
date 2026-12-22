#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <aclapi.h>
#include <array>
#include <cstddef>
#include <system_error>
#include <vector>

#include "automation_transport.hpp"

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

class PipeTransport final : public AutomationTransport {
public:
    const std::string& name() const override {
        return path_;
    }

    bool accept() override {
        OVERLAPPED op{};
        op.hEvent = io_.get();
        DWORD count = 0;
        if (ConnectNamedPipe(pipe_.get(), &op)) {
            return true;
        }
        const DWORD error = GetLastError();
        return error == ERROR_PIPE_CONNECTED ||
               (error == ERROR_IO_PENDING && complete(op, count, INFINITE));
    }

    std::size_t receive(std::span<char> buffer) override {
        OVERLAPPED op{};
        op.hEvent = io_.get();
        DWORD count = 0;
        if (!ReadFile(pipe_.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, &op) &&
            (GetLastError() != ERROR_IO_PENDING || !complete(op, count, kTimeoutMs))) {
            return 0;
        }
        return count;
    }

    bool send(std::string_view bytes) override {
        OVERLAPPED op{};
        op.hEvent = io_.get();
        DWORD count = 0;
        const bool ok =
            WriteFile(pipe_.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, &op) ||
            (GetLastError() == ERROR_IO_PENDING && complete(op, count, kTimeoutMs));
        return ok && count == bytes.size();
    }

    void disconnect() override {
        DisconnectNamedPipe(pipe_.get());
    }

    void interrupt() noexcept override {
        SetEvent(stop_.get());
    }

private:
    static constexpr DWORD kTimeoutMs = 10000;

    // Always reap cancelled I/O before reusing its event or releasing buffers.
    bool complete(OVERLAPPED& op, DWORD& count, DWORD timeout) const {
        const std::array<HANDLE, 2> events{io_.get(), stop_.get()};
        if (WaitForMultipleObjects(2, events.data(), FALSE, timeout) != WAIT_OBJECT_0) {
            CancelIoEx(pipe_.get(), &op);
            GetOverlappedResult(pipe_.get(), &op, &count, TRUE);
            return false;
        }
        return GetOverlappedResult(pipe_.get(), &op, &count, FALSE) != FALSE;
    }

    std::string path_ = R"(\\.\pipe\aurore-editor-)" + std::to_string(GetCurrentProcessId());
    Handle pipe_ = listen(path_);
    Handle stop_ = event(true);
    Handle io_ = event(true);
};

} // namespace

std::unique_ptr<AutomationTransport> open_automation_transport() {
    return std::make_unique<PipeTransport>();
}

} // namespace aurore::editor
