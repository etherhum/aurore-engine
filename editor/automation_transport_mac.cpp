#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <fcntl.h>
#include <optional>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <system_error>
#include <utility>

#include "automation_socket.hpp"
#include "automation_transport.hpp"

namespace aurore::editor {
namespace {

constexpr int kWaitingClients = 16;
constexpr std::chrono::milliseconds kAcceptRetry{100};

[[noreturn]] void fail(const std::string& operation, int error = errno) {
    throw std::system_error(error, std::generic_category(), operation);
}

// The file behind a path, to never remove one that replaced ours.
struct FileIdentity {
    dev_t device = 0;
    ino_t inode = 0;
    bool operator==(const FileIdentity&) const = default;
};

std::optional<FileIdentity> socket_identity(const std::string& path) {
    struct stat info{};
    if (lstat(path.c_str(), &info) != 0 || !S_ISSOCK(info.st_mode)) {
        return std::nullopt;
    }
    return FileIdentity{info.st_dev, info.st_ino};
}

class SocketTransport final : public AutomationTransport {
public:
    explicit SocketTransport(SocketOptions options) : options_(std::move(options)) {
        if (mkdir(options_.directory.c_str(), S_IRWXU) != 0 && errno != EEXIST) {
            fail("Cannot create the automation folder " + options_.directory.native());
        }
        require_private_directory(options_.directory);
        path_ = endpoint_path(options_.directory, static_cast<std::uint32_t>(getpid())).native();

        std::array<int, 2> wake{};
        if (pipe(wake.data()) != 0) {
            fail("Cannot create the automation stop signal");
        }
        wake_read_ = FileDescriptor(wake[0]);
        wake_write_ = FileDescriptor(wake[1]);
        for (const int end : wake) {
            if (fcntl(end, F_SETFD, FD_CLOEXEC) == -1) {
                fail("Cannot configure the automation stop signal");
            }
        }

        listener_ = open_socket();
        int error = bind_socket(listener_.get(), path_);
        if (error == EADDRINUSE && abandoned()) {
            unlink(path_.c_str());
            error = bind_socket(listener_.get(), path_);
        }
        if (error != 0) {
            fail("Cannot open the automation endpoint " + path_, error);
        }
        identity_ = socket_identity(path_);
        // Nobody can connect before listen. The folder is private in any case.
        if (chmod(path_.c_str(), S_IRUSR | S_IWUSR) != 0 ||
            listen(listener_.get(), kWaitingClients) != 0) {
            const int cause = errno;
            remove_endpoint();
            fail("Cannot listen on " + path_, cause);
        }
    }

    ~SocketTransport() override {
        remove_endpoint();
    }
    SocketTransport(const SocketTransport&) = delete;
    SocketTransport& operator=(const SocketTransport&) = delete;
    SocketTransport(SocketTransport&&) = delete;
    SocketTransport& operator=(SocketTransport&&) = delete;

    const std::string& name() const override {
        return path_;
    }

    bool accept() override {
        if (!wait_socket(listener_.get(), POLLIN, SocketClock::time_point::max(),
                         wake_read_.get())) {
            return false;
        }
        FileDescriptor client(::accept(listener_.get(), nullptr, nullptr));
        if (!client) {
            // For example no free descriptor: do not spin while the client waits.
            static_cast<void>(
                wait_socket(-1, 0, SocketClock::now() + kAcceptRetry, wake_read_.get()));
            return false;
        }
        if (!peer_is(client.get(), options_.peer) || gave_up(client.get())) {
            return false;
        }
        try {
            configure_socket(client.get());
        } catch (const std::system_error&) {
            return false; // the client closed meanwhile
        }
        client_ = std::move(client);
        return true;
    }

    std::size_t receive(std::span<char> buffer) override {
        return receive_some(client_.get(), buffer, SocketClock::now() + options_.timeout,
                            wake_read_.get())
            .value_or(0);
    }

    bool send(std::string_view bytes) override {
        return send_all(client_.get(), bytes, SocketClock::now() + options_.timeout,
                        wake_read_.get())
            .has_value();
    }

    void disconnect() override {
        client_ = {};
    }

    void interrupt() noexcept override {
        // Never read back, so every later wait ends too.
        const char stop = 0;
        while (write(wake_write_.get(), &stop, 1) < 0 && errno == EINTR) {
        }
    }

private:
    // The name holds our process number, so only a dead process can have left this
    // file. Another endpoint of this same process still answers, and is kept.
    bool abandoned() const {
        return socket_identity(path_) && connect_socket(open_socket().get(), path_) == ECONNREFUSED;
    }

    // Clients wait in the listen queue while another one is served. Do not run the
    // request of one that stopped waiting, since it reported a failure.
    static bool gave_up(int client) {
        pollfd entry{client, POLLIN, 0};
        return poll(&entry, 1, 0) > 0 && (entry.revents & POLLHUP) != 0;
    }

    void remove_endpoint() const {
        if (identity_ && socket_identity(path_) == identity_) {
            unlink(path_.c_str());
        }
    }

    SocketOptions options_;
    std::string path_;
    std::optional<FileIdentity> identity_;
    FileDescriptor wake_read_;
    FileDescriptor wake_write_;
    FileDescriptor listener_;
    FileDescriptor client_;
};

} // namespace

std::unique_ptr<AutomationTransport> open_socket_transport(SocketOptions options) {
    return std::make_unique<SocketTransport>(std::move(options));
}

std::unique_ptr<AutomationTransport> open_automation_transport() {
    return open_socket_transport({});
}

} // namespace aurore::editor
