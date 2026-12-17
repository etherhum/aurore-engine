#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define _UNICODE
#include <windows.h>
#endif

#include <aurore/core/asset_id.hpp>
#include <aurore/core/fs.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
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

std::expected<void, Error> write_temporary(const std::filesystem::path& temporary,
                                           const std::filesystem::path& target,
                                           std::span<const std::uint8_t> bytes) {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return std::unexpected(io_error(target, "cannot create a temporary file"));
    }
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    out.flush();
    if (!out.good()) {
        return std::unexpected(io_error(target, "the write failed"));
    }
    return {};
}

// POSIX rename replaces atomically; the fsync of the file and directory arrives with the macOS
// port (M46).
std::expected<void, Error> replace_target(const std::filesystem::path& temporary,
                                          const std::filesystem::path& target) {
    std::error_code ec;
    std::filesystem::rename(temporary, target, ec);
    if (ec) {
        return std::unexpected(io_error(target, "cannot replace it: " + ec.message()));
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
