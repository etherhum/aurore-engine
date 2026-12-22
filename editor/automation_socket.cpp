#include "automation_socket.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <climits>
#include <fcntl.h>
#include <limits>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <utility>

namespace aurore::editor {
namespace {

constexpr std::string_view kPrefix = "editor-";
constexpr std::string_view kSuffix = ".sock";

[[noreturn]] void fail(const char* operation) {
    throw std::system_error(errno, std::generic_category(), operation);
}

// 0 or an errno, for bind and connect alike.
template <typename Call> int with_address(const std::filesystem::path& path, const Call& call) {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto& name = path.native();
    if (name.size() >= sizeof(address.sun_path)) {
        return ENAMETOOLONG;
    }
    std::ranges::copy(name, address.sun_path);
    return call(reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 ? 0 : errno;
}

bool would_block(int error) {
    return error == EAGAIN || error == EWOULDBLOCK;
}

} // namespace

FileDescriptor::FileDescriptor(FileDescriptor&& other) noexcept
    : value_(std::exchange(other.value_, -1)) {}

FileDescriptor& FileDescriptor::operator=(FileDescriptor&& other) noexcept {
    FileDescriptor closed(std::exchange(value_, std::exchange(other.value_, -1)));
    return *this;
}

FileDescriptor::~FileDescriptor() {
    if (value_ >= 0) {
        close(value_);
    }
}

std::filesystem::path automation_directory() {
    // Not TMPDIR, which the environment changes and the system empties after three days.
    std::array<char, PATH_MAX> cache{};
    const auto size = confstr(_CS_DARWIN_USER_CACHE_DIR, cache.data(), cache.size());
    if (size == 0 || size > cache.size()) {
        throw std::runtime_error("Cannot locate the user's private folder");
    }
    return std::filesystem::path(cache.data()) / "aurore";
}

void require_private_directory(const std::filesystem::path& directory) {
    const FileDescriptor folder(
        open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (!folder) {
        throw std::system_error(errno, std::generic_category(),
                                "Cannot use the automation folder " + directory.native());
    }
    struct stat info{};
    if (fstat(folder.get(), &info) != 0) {
        fail("Cannot check the automation folder");
    }
    if (info.st_uid != geteuid() || (info.st_mode & (S_IRWXG | S_IRWXO)) != 0) {
        throw std::runtime_error("Unsafe automation folder " + directory.native() +
                                 ": it must belong to this user, with mode 0700");
    }
}

std::filesystem::path endpoint_path(const std::filesystem::path& directory, std::uint32_t pid) {
    return directory / (std::string(kPrefix) + std::to_string(pid) + std::string(kSuffix));
}

std::optional<std::uint32_t> endpoint_pid(const std::filesystem::path& path) {
    const std::string name = path.filename().native();
    std::string_view digits = name;
    if (!digits.starts_with(kPrefix) || !digits.ends_with(kSuffix)) {
        return std::nullopt;
    }
    digits.remove_prefix(kPrefix.size());
    digits.remove_suffix(std::min(kSuffix.size(), digits.size()));
    std::uint32_t pid = 0;
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), pid);
    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size()) {
        return std::nullopt;
    }
    return pid;
}

void configure_socket(int socket) {
    constexpr int kBuffer = 65536; // as the Windows pipe
    const int on = 1;
    const int flags = fcntl(socket, F_GETFL);
    if (flags == -1 || fcntl(socket, F_SETFL, flags | O_NONBLOCK) == -1 ||
        fcntl(socket, F_SETFD, FD_CLOEXEC) == -1 ||
        setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)) != 0 ||
        setsockopt(socket, SOL_SOCKET, SO_SNDBUF, &kBuffer, sizeof(kBuffer)) != 0) {
        fail("Cannot configure the automation socket");
    }
}

FileDescriptor open_socket() {
    FileDescriptor socket(::socket(AF_UNIX, SOCK_STREAM, 0));
    if (!socket) {
        fail("Cannot create the automation socket");
    }
    configure_socket(socket.get());
    return socket;
}

int bind_socket(int socket, const std::filesystem::path& path) {
    return with_address(path, [socket](const sockaddr* address, socklen_t size) {
        return bind(socket, address, size);
    });
}

int connect_socket(int socket, const std::filesystem::path& path) {
    return with_address(path, [socket](const sockaddr* address, socklen_t size) {
        return connect(socket, address, size);
    });
}

bool peer_is(int socket, uid_t user) {
    uid_t peer = 0;
    gid_t group = 0;
    return getpeereid(socket, &peer, &group) == 0 && peer == user;
}

std::expected<void, std::errc> wait_socket(int socket, short events,
                                           SocketClock::time_point deadline, int wake) {
    for (;;) {
        const auto left =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - SocketClock::now()).count();
        const int timeout =
            static_cast<int>(std::clamp<decltype(left)>(left, 0, std::numeric_limits<int>::max()));
        std::array<pollfd, 2> entries{pollfd{socket, events, 0}, pollfd{wake, POLLIN, 0}};
        const int count = poll(entries.data(), entries.size(), timeout);
        if (count < 0 && errno != EINTR) {
            return std::unexpected(static_cast<std::errc>(errno));
        }
        if (count > 0) {
            if (entries[1].revents != 0) {
                return std::unexpected(std::errc::operation_canceled);
            }
            return {}; // also closed or failed: the next read or write reports it
        }
        if (SocketClock::now() >= deadline) {
            return std::unexpected(std::errc::timed_out);
        }
    }
}

std::expected<std::size_t, std::errc> receive_some(int socket, std::span<char> buffer,
                                                   SocketClock::time_point deadline, int wake) {
    for (;;) {
        // Wait first: bytes that keep arriving must not defeat the deadline.
        if (const auto ready = wait_socket(socket, POLLIN, deadline, wake); !ready) {
            return std::unexpected(ready.error());
        }
        const auto count = read(socket, buffer.data(), buffer.size());
        if (count >= 0) {
            return static_cast<std::size_t>(count);
        }
        if (!would_block(errno) && errno != EINTR) {
            return std::unexpected(static_cast<std::errc>(errno));
        }
    }
}

std::expected<void, std::errc> send_all(int socket, std::string_view bytes,
                                        SocketClock::time_point deadline, int wake) {
    while (!bytes.empty()) {
        // Write first: a response that fits the buffer leaves even during a shutdown.
        const auto count = write(socket, bytes.data(), bytes.size());
        if (count >= 0) {
            bytes.remove_prefix(static_cast<std::size_t>(count));
        } else if (would_block(errno)) {
            if (const auto ready = wait_socket(socket, POLLOUT, deadline, wake); !ready) {
                return ready;
            }
        } else if (errno != EINTR) {
            return std::unexpected(static_cast<std::errc>(errno));
        }
    }
    return {};
}

} // namespace aurore::editor
