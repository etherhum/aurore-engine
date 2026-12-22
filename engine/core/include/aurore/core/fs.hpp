#pragma once

#include <aurore/core/error.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace aurore::core::fs {

// Replaces `path` with `bytes` (ADR-0042 Decision 5): the bytes go to a temporary file in the same
// directory, which is flushed to disk and then moved over the target in one step (on Windows
// MoveFileExW with REPLACE_EXISTING | WRITE_THROUGH, retried briefly while another process holds
// the target open; elsewhere rename, then a flush of the directory). A failure at any point leaves
// the previous file untouched and removes the temporary file; a crash may leave a
// `<name>.<random>.tmp` file beside it, never a torn target.
[[nodiscard]] std::expected<void, Error> write_atomic(const std::filesystem::path& path,
                                                      std::span<const std::uint8_t> bytes);
[[nodiscard]] std::expected<void, Error> write_atomic(const std::filesystem::path& path,
                                                      std::string_view text);

// The whole content of `path`.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, Error>
read_file(const std::filesystem::path& path);

// Test seam (ADR-0042 Decision 5's fault injection): while a WriteFaultScope lives, the first
// `successful_writes` calls to write_atomic in this process succeed and every later one fails with
// ErrorCode::Io after writing its temporary file and before replacing the target, as a crash or a
// full disk would at that point. Scopes do not nest; tests only.
class WriteFaultScope {
public:
    explicit WriteFaultScope(std::size_t successful_writes) noexcept;
    ~WriteFaultScope();
    WriteFaultScope(const WriteFaultScope&) = delete;
    WriteFaultScope& operator=(const WriteFaultScope&) = delete;
    WriteFaultScope(WriteFaultScope&&) = delete;
    WriteFaultScope& operator=(WriteFaultScope&&) = delete;

    // How many write_atomic calls reached the fault point (their temporary file was written),
    // injected failures included.
    [[nodiscard]] std::size_t attempts() const noexcept;
};

} // namespace aurore::core::fs
