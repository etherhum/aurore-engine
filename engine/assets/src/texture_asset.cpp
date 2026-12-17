#include "aurore/assets/texture_asset.hpp"

#include <aurore/core/utf8.hpp>

#include <array>
#include <climits>
#include <cstring>
#include <fstream>
#include <memory>
#include <stb_image.h>
#include <string>

namespace aurore::assets {

namespace {

constexpr std::array<unsigned char, 8> kPngSignature = {0x89, 'P',  'N',  'G',
                                                        '\r', '\n', 0x1A, '\n'};
constexpr std::array<unsigned char, 3> kJpegSignature = {0xFF, 0xD8, 0xFF};

template <std::size_t N>
bool starts_with(std::span<const std::byte> bytes, const std::array<unsigned char, N>& signature) {
    return bytes.size() >= N && std::memcmp(bytes.data(), signature.data(), N) == 0;
}

std::string stb_reason() {
    const char* reason = stbi_failure_reason();
    return reason != nullptr ? reason : "unknown error";
}

struct StbFree {
    void operator()(stbi_uc* pixels) const noexcept {
        stbi_image_free(pixels);
    }
};

// Only the two approved formats reach stb: its other decoders (GIF, PSD, HDR, ...) are not part
// of the contract and the file extension proves nothing. `head` may be just the first bytes.
void require_known_format(std::span<const std::byte> head) {
    if (!starts_with(head, kPngSignature) && !starts_with(head, kJpegSignature)) {
        throw ImageDecodeError("not a PNG or JPEG image (unrecognised file signature)");
    }
}

// stb decodes a truncated JPEG without an error and fills the missing part with grey, which would
// silently become a corrupt texture. The end-of-image marker FF D9 cannot occur inside entropy
// coded data (a 0xFF there is always stuffed), so a complete file has one in its tail; the
// window tolerates trailing padding or metadata.
bool has_jpeg_end_marker(std::span<const std::byte> jpeg) {
    constexpr std::size_t kTailWindow = 4096;
    const std::size_t begin = jpeg.size() > kTailWindow ? jpeg.size() - kTailWindow : 0;
    for (std::size_t i = begin; i + 1 < jpeg.size(); ++i) {
        if (jpeg[i] == std::byte{0xFF} && jpeg[i + 1] == std::byte{0xD9}) {
            return true;
        }
    }
    return false;
}

} // namespace

DecodedImage decode_image(std::span<const std::byte> encoded) {
    if (encoded.empty()) {
        throw ImageDecodeError("the image file is empty");
    }
    require_known_format(encoded);
    if (starts_with(encoded, kJpegSignature) && !has_jpeg_end_marker(encoded)) {
        throw ImageDecodeError("the JPEG is truncated (no end-of-image marker near the end)");
    }
    if (encoded.size() > static_cast<std::size_t>(INT_MAX)) {
        throw ImageDecodeError("the encoded image is larger than 2 GiB");
    }

    const auto* data = reinterpret_cast<const stbi_uc*>(encoded.data());
    const int size = static_cast<int>(encoded.size());
    int width = 0;
    int height = 0;
    int components = 0;
    if (stbi_info_from_memory(data, size, &width, &height, &components) == 0) {
        throw ImageDecodeError("cannot read the image header: " + stb_reason());
    }
    const int limit = static_cast<int>(rhi::kMaxTextureExtent);
    if (width < 1 || height < 1 || width > limit || height > limit) {
        throw ImageDecodeError("image size " + std::to_string(width) + "x" +
                               std::to_string(height) + " is outside 1.." + std::to_string(limit) +
                               " pixels per side");
    }

    const std::unique_ptr<stbi_uc, StbFree> pixels(
        stbi_load_from_memory(data, size, &width, &height, &components, STBI_rgb_alpha));
    if (!pixels) {
        throw ImageDecodeError("cannot decode the image: " + stb_reason());
    }

    DecodedImage image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    const std::size_t byte_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    // assign() copies straight from stb's buffer: no zero-fill pass first.
    image.rgba8.assign(reinterpret_cast<const std::byte*>(pixels.get()),
                       reinterpret_cast<const std::byte*>(pixels.get()) + byte_count);
    return image;
}

DecodedImage decode_image_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw ImageDecodeError("cannot open " + core::to_utf8(path));
    }
    const std::streamoff length = file.tellg();
    if (length < 0) {
        throw ImageDecodeError("cannot determine the size of " + core::to_utf8(path));
    }
    if (length > static_cast<std::streamoff>(INT_MAX)) {
        throw ImageDecodeError(core::to_utf8(path) + " is larger than 2 GiB");
    }
    // The signature is checked on the first bytes before the whole file is allocated, so a huge
    // file that is not an image costs nothing.
    std::array<char, kPngSignature.size()> head{};
    file.seekg(0);
    file.read(head.data(), static_cast<std::streamsize>(head.size()));
    const auto head_size = static_cast<std::size_t>(file.gcount());
    if (head_size != 0) {
        require_known_format(
            std::span<const std::byte>(reinterpret_cast<const std::byte*>(head.data()), head_size));
    }
    file.clear();
    file.seekg(0);
    std::vector<std::byte> bytes(static_cast<std::size_t>(length));
    if (!bytes.empty() &&
        !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(length))) {
        throw ImageDecodeError("cannot read " + core::to_utf8(path));
    }
    return decode_image(bytes);
}

} // namespace aurore::assets
