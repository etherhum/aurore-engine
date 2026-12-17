#include "aurore/assets/height_image.hpp"

#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <stb_image.h>

namespace aurore::assets {

namespace {

struct StbFree {
    void operator()(void* pixels) const noexcept {
        stbi_image_free(pixels);
    }
};

std::string lower_extension(const std::filesystem::path& path) {
    std::string extension = core::to_utf8(path.extension());
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

} // namespace

std::expected<core::HeightImage, std::string>
decode_png_height_image(std::span<const std::byte> encoded) {
    if (encoded.empty()) {
        return std::unexpected(std::string("the height image file is empty"));
    }
    if (encoded.size() > static_cast<std::size_t>(INT_MAX)) {
        return std::unexpected(std::string("the height image file is larger than 2 GiB"));
    }
    const auto* bytes = reinterpret_cast<const stbi_uc*>(encoded.data());
    const auto length = static_cast<int>(encoded.size());
    int width = 0;
    int height = 0;
    int channels = 0;
    // Size check before decoding, so an oversized image is never allocated.
    if (stbi_info_from_memory(bytes, length, &width, &height, &channels) == 0) {
        const char* reason = stbi_failure_reason();
        return std::unexpected(std::string("cannot read the height image: ") +
                               (reason != nullptr ? reason : "unknown error"));
    }
    if (width <= 0 || height <= 0 || static_cast<std::uint32_t>(width) > kMaxHeightImageSide ||
        static_cast<std::uint32_t>(height) > kMaxHeightImageSide) {
        return std::unexpected("the height image is " + std::to_string(width) + " x " +
                               std::to_string(height) + "; each side must be 1 to " +
                               std::to_string(kMaxHeightImageSide));
    }
    const std::unique_ptr<stbi_us, StbFree> pixels(
        stbi_load_16_from_memory(bytes, length, &width, &height, &channels, 1));
    if (!pixels) {
        const char* reason = stbi_failure_reason();
        return std::unexpected(std::string("cannot decode the height image: ") +
                               (reason != nullptr ? reason : "unknown error"));
    }
    core::HeightImage image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    const std::size_t count = static_cast<std::size_t>(image.width) * image.height;
    image.samples.assign(pixels.get(), pixels.get() + count);
    return image;
}

std::expected<core::HeightImage, std::string>
decode_r16_height_image(std::span<const std::byte> raw) {
    if (raw.empty() || raw.size() % 2 != 0) {
        return std::unexpected("a .r16 file needs an even, non-zero byte count (it has " +
                               std::to_string(raw.size()) + ")");
    }
    const std::size_t count = raw.size() / 2;
    const auto side = static_cast<std::size_t>(std::llround(std::sqrt(static_cast<double>(count))));
    if (side * side != count || side > kMaxHeightImageSide) {
        return std::unexpected("a .r16 file must hold a square of at most " +
                               std::to_string(kMaxHeightImageSide) + " samples per side (it has " +
                               std::to_string(count) + " samples)");
    }
    core::HeightImage image;
    image.width = static_cast<std::uint32_t>(side);
    image.height = static_cast<std::uint32_t>(side);
    image.samples.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto low = std::to_integer<std::uint16_t>(raw[2 * i]);
        const auto high = std::to_integer<std::uint16_t>(raw[(2 * i) + 1]);
        image.samples[i] = static_cast<std::uint16_t>(low | (high << 8U));
    }
    return image;
}

std::expected<core::HeightImage, std::string> load_height_image(const std::filesystem::path& path) {
    const std::string extension = lower_extension(path);
    if (extension != ".png" && extension != ".r16") {
        return std::unexpected("unsupported height image extension \"" + extension +
                               "\" (expected .png or .r16)");
    }
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected("cannot open " + core::to_utf8(path));
    }
    std::vector<char> data{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(data.data()),
                                           data.size());
    return extension == ".png" ? decode_png_height_image(bytes) : decode_r16_height_image(bytes);
}

} // namespace aurore::assets
