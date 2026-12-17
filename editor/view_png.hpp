#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

namespace aurore::editor {

// Lexical validation only. Creation checks availability without replacing an existing file.
[[nodiscard]] bool valid_view_png_path(const std::filesystem::path& path);

// Write tightly packed, top-row-first RGBA8 to a new PNG. The parent must exist.
// Throws invalid_argument for malformed input and runtime_error on encode or I/O failure.
void write_view_png(const std::filesystem::path& path, int width, int height,
                    std::span<const std::uint8_t> rgba);

} // namespace aurore::editor
