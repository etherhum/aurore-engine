#pragma once

// The same-user Unix sockets of macOS (ADR-0047 Decision 5), shared by the editor
// (automation_transport_mac.cpp) and the CLI (tools/aurore_cli/pipe_client_mac.cpp).

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <sys/types.h>
#include <system_error>
#include <unistd.h>

namespace aurore::editor {

class AutomationTransport;

using SocketClock = std::chrono::steady_clock;

class FileDescriptor {
public:
    FileDescriptor() = default;
    explicit FileDescriptor(int value) noexcept : value_(value) {}
    FileDescriptor(FileDescriptor&& other) noexcept;
    FileDescriptor& operator=(FileDescriptor&& other) noexcept;
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    ~FileDescriptor();

    [[nodiscard]] int get() const noexcept {
        return value_;
    }
    explicit operator bool() const noexcept {
        return value_ >= 0;
    }

private:
    int value_ = -1;
};

// One folder per user, the same for the editor and the CLI whatever their environment.
[[nodiscard]] std::filesystem::path automation_directory();

struct SocketOptions {
    std::filesystem::path directory = automation_directory();
    // The only user accepted at the other end.
    uid_t peer = geteuid();
    // The longest wait for a silent client, and for one that does not read.
    std::chrono::milliseconds timeout{10000};
};

// Throws unless `directory` is a real folder of this user that nobody else can enter.
void require_private_directory(const std::filesystem::path& directory);

[[nodiscard]] std::filesystem::path endpoint_path(const std::filesystem::path& directory,
                                                  std::uint32_t pid);
// The process an endpoint is named after; nothing for any other file.
[[nodiscard]] std::optional<std::uint32_t> endpoint_pid(const std::filesystem::path& path);

// Close-on-exec, non-blocking and without SIGPIPE. Throws std::system_error.
void configure_socket(int socket);
[[nodiscard]] FileDescriptor open_socket();

// Both return 0 or an errno. A path longer than a socket address gives ENAMETOOLONG.
[[nodiscard]] int bind_socket(int socket, const std::filesystem::path& path);
[[nodiscard]] int connect_socket(int socket, const std::filesystem::path& path);

// Whether `user` runs the process at the other end. Checked before any byte is read or sent.
[[nodiscard]] bool peer_is(int socket, uid_t user);

// Wait until `deadline`, or until `wake` is readable: timed_out and operation_canceled.
[[nodiscard]] std::expected<void, std::errc>
wait_socket(int socket, short events, SocketClock::time_point deadline, int wake = -1);
// At least one byte, or 0 once the other end has closed.
[[nodiscard]] std::expected<std::size_t, std::errc>
receive_some(int socket, std::span<char> buffer, SocketClock::time_point deadline, int wake = -1);
[[nodiscard]] std::expected<void, std::errc>
send_all(int socket, std::string_view bytes, SocketClock::time_point deadline, int wake = -1);

// The endpoint of this process in options.directory, which is created when missing.
[[nodiscard]] std::unique_ptr<AutomationTransport> open_socket_transport(SocketOptions options);

} // namespace aurore::editor
