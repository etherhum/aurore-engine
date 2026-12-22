#include "pipe_client_mac.hpp"

#include <cerrno>
#include <expected>
#include <filesystem>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <system_error>
#include <thread>
#include <utility>

namespace aurore::cli {
namespace {

using editor::FileDescriptor;

[[noreturn]] void fail(std::errc error) {
    if (error == std::errc::timed_out) {
        throw std::runtime_error("Editor response timed out");
    }
    throw std::runtime_error("Editor socket I/O failed: " + std::make_error_code(error).message());
}

class SocketConnection final : public Connection {
public:
    SocketConnection(FileDescriptor socket, std::uint32_t pid)
        : socket_(std::move(socket)), pid_(pid) {}

    std::uint32_t pid() const noexcept override {
        return pid_;
    }

    void write(std::string_view bytes, Clock::time_point deadline) override {
        if (const auto sent = editor::send_all(socket_.get(), bytes, deadline); !sent) {
            fail(sent.error());
        }
    }

    std::size_t read(std::span<char> buffer, Clock::time_point deadline) override {
        const auto count = editor::receive_some(socket_.get(), buffer, deadline);
        if (!count) {
            fail(count.error());
        }
        return *count;
    }

private:
    FileDescriptor socket_;
    std::uint32_t pid_;
};

// The errno of an endpoint that does not answer. Throws for one that must not be used.
std::expected<std::unique_ptr<Connection>, int> try_connect(const editor::SocketOptions& options,
                                                            std::uint32_t pid) {
    auto socket = editor::open_socket();
    const int error =
        editor::connect_socket(socket.get(), editor::endpoint_path(options.directory, pid));
    if (error != 0) {
        return std::unexpected(error);
    }
    if (!editor::peer_is(socket.get(), options.peer)) {
        throw std::runtime_error("The automation endpoint belongs to another user");
    }
    pid_t server = 0;
    socklen_t size = sizeof(server);
    if (getsockopt(socket.get(), SOL_LOCAL, LOCAL_PEERPID, &server, &size) != 0) {
        throw std::runtime_error("Cannot identify the editor process: " +
                                 std::generic_category().message(errno));
    }
    if (server != static_cast<pid_t>(pid)) {
        throw std::runtime_error("The automation endpoint does not match the selected PID");
    }
    return std::make_unique<SocketConnection>(std::move(socket), pid);
}

// A crashed editor leaves an endpoint that refuses connections. It is skipped here and
// never removed: the file belongs to the editor.
std::unique_ptr<Connection> sole_editor(const editor::SocketOptions& options) {
    std::unique_ptr<Connection> editor;
    for (const auto& entry : std::filesystem::directory_iterator(options.directory)) {
        const auto pid = editor::endpoint_pid(entry.path());
        auto found = pid ? try_connect(options, *pid) : std::unexpected(0);
        if (!found) {
            continue;
        }
        if (editor) {
            throw std::runtime_error("Multiple editors are running. Specify --pid.");
        }
        editor = std::move(*found);
    }
    if (!editor) {
        throw std::runtime_error("No running editor found");
    }
    return editor;
}

} // namespace

std::unique_ptr<Connection> connect_editor_socket(std::optional<std::uint32_t> pid,
                                                  const editor::SocketOptions& options,
                                                  std::chrono::milliseconds limit) {
    const auto deadline = Connection::Clock::now() + limit;
    // lstat: a link in place of the folder is refused below, not followed.
    const auto exists = [&options] {
        return std::filesystem::exists(std::filesystem::symlink_status(options.directory));
    };
    if (!pid) {
        if (!exists()) {
            throw std::runtime_error("No running editor found");
        }
        editor::require_private_directory(options.directory);
        return sole_editor(options);
    }
    for (;;) {
        // The editor may still be starting.
        int error = ENOENT;
        if (exists()) {
            editor::require_private_directory(options.directory);
            auto connection = try_connect(options, *pid);
            if (connection) {
                return std::move(*connection);
            }
            error = connection.error();
        }
        if (error != ENOENT && error != ECONNREFUSED) {
            throw std::runtime_error("Cannot open the editor endpoint: " +
                                     std::generic_category().message(error));
        }
        if (Connection::Clock::now() >= deadline) {
            throw std::runtime_error("Editor endpoint unavailable. Check --pid and --automation.");
        }
        constexpr std::chrono::milliseconds kStartupPoll{25};
        std::this_thread::sleep_for(kStartupPoll);
    }
}

std::unique_ptr<Connection> connect_editor(std::optional<std::uint32_t> pid) {
    return connect_editor_socket(pid, {});
}

} // namespace aurore::cli
