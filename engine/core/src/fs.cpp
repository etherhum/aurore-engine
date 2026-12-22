#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <aurore/core/asset_id.hpp>
#include <aurore/core/fs.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>

namespace aurore::core::fs {
namespace {

// The fault-injection seam's state (WriteFaultScope); inactive outside tests.
std::atomic<bool> g_fault_active{false};
std::atomic<std::size_t> g_fault_successful_writes{0};
std::atomic<std::size_t> g_fault_attempts{0};

// Whether this write_atomic call is one the active WriteFaultScope makes fail.
bool injected_fault() noexcept {
    if (!g_fault_active.load()) {
        return false;
    }
    const std::size_t attempt = g_fault_attempts.fetch_add(1);
    return attempt >= g_fault_successful_writes.load();
}

Error io_error(const std::filesystem::path& path, const std::string& cause) {
    return Error{.code = ErrorCode::Io,
                 .message = "cannot write " + core::to_utf8(path) + ": " + cause};
}

// A name no user file has, beside the target: "<name>.<random>.tmp".
std::filesystem::path temporary_path_for(const std::filesystem::path& path) {
    std::filesystem::path temporary = path;
    temporary += "." + AssetId::generate().to_string() + ".tmp";
    return temporary;
}

void remove_quietly(const std::filesystem::path& path) noexcept {
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

#ifdef _WIN32

std::string last_error_text() {
    return std::system_category().message(static_cast<int>(::GetLastError()));
}

// Creates the temporary file, writes every byte and flushes it to the disk.
std::expected<void, Error> write_temporary(const std::filesystem::path& temporary,
                                           const std::filesystem::path& target,
                                           std::span<const std::uint8_t> bytes) {
    HANDLE file = ::CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return std::unexpected(
            io_error(target, "cannot create a temporary file: " + last_error_text()));
    }
    std::expected<void, Error> result;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        constexpr std::size_t kMaxChunk = 1U << 30U;
        const auto chunk = static_cast<DWORD>(std::min(bytes.size() - offset, kMaxChunk));
        DWORD written = 0;
        if (::WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) == 0) {
            result = std::unexpected(io_error(target, last_error_text()));
            break;
        }
        if (written != chunk) {
            result = std::unexpected(io_error(target, "short write"));
            break;
        }
        offset += chunk;
    }
    if (result && ::FlushFileBuffers(file) == 0) {
        result = std::unexpected(io_error(target, "cannot flush: " + last_error_text()));
    }
    if (::CloseHandle(file) == 0 && result) {
        result = std::unexpected(io_error(target, "cannot close: " + last_error_text()));
    }
    return result;
}

// Moves the temporary file over the target, retrying while another process (an antivirus, an
// indexer, an editor preview) briefly holds the target open.
std::expected<void, Error> replace_target(const std::filesystem::path& temporary,
                                          const std::filesystem::path& target) {
    constexpr int kAttempts = 20;
    constexpr std::chrono::milliseconds kRetryDelay{10};
    for (int attempt = 0;; ++attempt) {
        if (::MoveFileExW(temporary.c_str(), target.c_str(),
                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
            return {};
        }
        const DWORD error = ::GetLastError();
        const bool transient = error == ERROR_SHARING_VIOLATION || error == ERROR_ACCESS_DENIED ||
                               error == ERROR_LOCK_VIOLATION;
        if (!transient || attempt + 1 >= kAttempts) {
            return std::unexpected(
                io_error(target, "cannot replace it: " +
                                     std::system_category().message(static_cast<int>(error))));
        }
        std::this_thread::sleep_for(kRetryDelay);
    }
}

#else

std::string errno_text() {
    return std::generic_category().message(errno);
}

int open_retrying(const std::filesystem::path& path, int flags) {
    constexpr mode_t kMode = 0666; // the umask applies, as for any new file
    int file = -1;
    do {
        file = ::open(path.c_str(), flags | O_CLOEXEC, kMode);
    } while (file < 0 && errno == EINTR);
    return file;
}

// Flushes `file` to the disk. On macOS fsync leaves the data in the drive's cache; F_FULLFSYNC
// empties it, and fsync is the documented fallback for a volume without it (a network share).
bool flush_to_disk(int file) {
#ifdef F_FULLFSYNC
    if (::fcntl(file, F_FULLFSYNC) == 0) {
        return true;
    }
#endif
    int result = -1;
    do {
        result = ::fsync(file);
    } while (result != 0 && errno == EINTR);
    return result == 0;
}

// Creates the temporary file, writes every byte and flushes it to the disk.
std::expected<void, Error> write_temporary(const std::filesystem::path& temporary,
                                           const std::filesystem::path& target,
                                           std::span<const std::uint8_t> bytes) {
    const int file = open_retrying(temporary, O_WRONLY | O_CREAT | O_EXCL);
    if (file < 0) {
        return std::unexpected(io_error(target, "cannot create a temporary file: " + errno_text()));
    }
    std::expected<void, Error> result;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        constexpr std::size_t kMaxChunk = 1U << 30U; // macOS refuses more than INT_MAX bytes
        const ssize_t written =
            ::write(file, bytes.data() + offset, std::min(bytes.size() - offset, kMaxChunk));
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            result = std::unexpected(io_error(target, errno_text()));
            break;
        }
        offset += static_cast<std::size_t>(written);
    }
    if (result && !flush_to_disk(file)) {
        result = std::unexpected(io_error(target, "cannot flush: " + errno_text()));
    }
    // EINTR still closes the file, and its bytes are already on the disk.
    if (::close(file) != 0 && errno != EINTR && result) {
        result = std::unexpected(io_error(target, "cannot close: " + errno_text()));
    }
    return result;
}

// rename replaces the target in one step. Flushing the directory makes the new name survive a
// power loss; without it the previous file may come back, still whole, so a failure there is not
// an error: the new content is already in place.
std::expected<void, Error> replace_target(const std::filesystem::path& temporary,
                                          const std::filesystem::path& target) {
    if (::rename(temporary.c_str(), target.c_str()) != 0) {
        return std::unexpected(io_error(target, "cannot replace it: " + errno_text()));
    }
    const std::filesystem::path parent = target.parent_path();
    const int directory = open_retrying(parent.empty() ? "." : parent, O_RDONLY | O_DIRECTORY);
    if (directory >= 0) {
        flush_to_disk(directory);
        ::close(directory);
    }
    return {};
}

#endif

} // namespace

std::expected<void, Error> write_atomic(const std::filesystem::path& path,
                                        std::span<const std::uint8_t> bytes) {
    const std::filesystem::path temporary = temporary_path_for(path);
    std::expected<void, Error> result = write_temporary(temporary, path, bytes);
    if (result && injected_fault()) {
        result = std::unexpected(io_error(path, "injected fault"));
    }
    if (result) {
        result = replace_target(temporary, path);
    }
    if (!result) {
        remove_quietly(temporary);
    }
    return result;
}

std::expected<void, Error> write_atomic(const std::filesystem::path& path, std::string_view text) {
    return write_atomic(path, std::span<const std::uint8_t>(
                                  reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

std::expected<std::vector<std::uint8_t>, Error> read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected(
            Error{.code = ErrorCode::Io, .message = "cannot open " + core::to_utf8(path)});
    }
    std::vector<std::uint8_t> bytes;
    std::error_code ec;
    if (const auto size = std::filesystem::file_size(path, ec); !ec) {
        bytes.reserve(static_cast<std::size_t>(size));
    }
    std::vector<char> buffer(std::size_t{1} << 16U);
    while (file.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) ||
           file.gcount() > 0) {
        const auto* first = reinterpret_cast<const std::uint8_t*>(buffer.data());
        bytes.insert(bytes.end(), first, first + file.gcount());
    }
    if (file.bad()) {
        return std::unexpected(
            Error{.code = ErrorCode::Io, .message = "cannot read " + core::to_utf8(path)});
    }
    return bytes;
}

WriteFaultScope::WriteFaultScope(std::size_t successful_writes) noexcept {
    g_fault_successful_writes.store(successful_writes);
    g_fault_attempts.store(0);
    g_fault_active.store(true);
}

WriteFaultScope::~WriteFaultScope() {
    g_fault_active.store(false);
}

std::size_t WriteFaultScope::attempts() const noexcept {
    return g_fault_attempts.load();
}

} // namespace aurore::core::fs
