#include "view_png.hpp"

#include <cstddef>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

// Keep the encoder and its global settings private. The vegetation test has its own encoder.
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

namespace aurore::editor {
namespace {

#ifdef _WIN32
// A successful write to NUL.png discards the capture. Windows also resolves
// device names before the first dot in multi-extension filenames.
bool invalid_windows_filename(std::wstring name) {
    if (name.contains(L':')) {
        return true; // Alternate data streams are not standalone PNG files.
    }
    name = name.substr(0, name.find(L'.'));
    while (!name.empty() && name.back() == L' ') {
        name.pop_back();
    }
    for (auto& ch : name) {
        if (ch >= L'a' && ch <= L'z') {
            ch = static_cast<wchar_t>(ch - L'a' + L'A');
        }
    }
    if (name == L"NUL" || name == L"CON" || name == L"PRN" || name == L"AUX" || name == L"CONIN$" ||
        name == L"CONOUT$") {
        return true;
    }
    return name.size() == 4 && (name.starts_with(L"COM") || name.starts_with(L"LPT")) &&
           std::wstring_view(L"0123456789\u00b9\u00b2\u00b3").contains(name.back());
}
#endif

void write_bytes(void* context, void* bytes, int size) {
    static_cast<std::ofstream*>(context)->write(static_cast<const char*>(bytes), size);
}

} // namespace

bool valid_view_png_path(const std::filesystem::path& path) {
    if (path.native().contains(std::filesystem::path::value_type{})) {
        return false;
    }
#ifdef _WIN32
    if (invalid_windows_filename(path.filename().native())) {
        return false;
    }
#endif
    const auto extension = path.extension().native();
    return extension.size() == 4 && (extension[1] == 'p' || extension[1] == 'P') &&
           (extension[2] == 'n' || extension[2] == 'N') &&
           (extension[3] == 'g' || extension[3] == 'G');
}

void write_view_png(const std::filesystem::path& path, int width, int height,
                    std::span<const std::uint8_t> rgba) {
    if (!valid_view_png_path(path)) {
        throw std::invalid_argument("Capture needs a .png output path");
    }
    constexpr int channels = 4;
    // Match the RHI readback budget even on wide interactive panels. stb's filter
    // heuristic sums up to 128 per row byte in a signed int.
    constexpr int max_pixels = 64 * 1024 * 1024 / channels;
    constexpr int max_width = std::numeric_limits<int>::max() / 128 / channels;
    if (width <= 0 || height <= 0 || width > max_width || width > max_pixels / height) {
        throw std::invalid_argument("Invalid viewport dimensions");
    }
    // stb processes the first pixel separately, so each row must hold at least one.
    const int stride = width * channels;
    if (stride < channels || rgba.size() != static_cast<std::size_t>(stride) * height) {
        throw std::invalid_argument("Invalid viewport RGBA8 byte count");
    }

    // Let the filesystem open the native path and surface delayed errors on close.
    std::ofstream file(path, std::ios::binary | std::ios::noreplace);
    if (!file) {
        throw std::runtime_error(
            "Cannot create capture PNG. Use a new file in an existing directory");
    }
    const int encoded =
        stbi_write_png_to_func(write_bytes, &file, width, height, channels, rgba.data(), stride);
    file.close();
    if (encoded == 0 || !file) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        throw std::runtime_error("Failed to encode or write the capture PNG");
    }
}

} // namespace aurore::editor
