#include "aurore/assets/environment_asset.hpp"

#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cmath>
#include <fstream>
#include <memory>
#include <stb_image.h>
#include <string>
#include <string_view>

namespace aurore::assets {

namespace {

constexpr std::size_t kMaxHeaderLine = 1023; // stb's own line buffer holds 1024 bytes
constexpr const char* kNotRadiance =
    "not a Radiance HDR image (the first line is neither #?RADIANCE nor #?RGBE)";
constexpr std::string_view kFormatKey = "FORMAT=";
constexpr std::string_view kSupportedFormat = "32-bit_rle_rgbe";
// Below this width Radiance stores flat RGBE pixels, from it on new-style RLE scanlines (and stb
// switches on the same two bounds; 32768 is far above the 4096 cap).
constexpr std::uint32_t kMinRleWidth = 8;
// A channel byte above this is a run of (byte - 128) copies of the next byte; at most it is a
// literal dump of that many bytes.
constexpr unsigned kRunFlag = 128;
constexpr unsigned kRleLengthHighBit = 0x80;

struct StbFree {
    void operator()(float* pixels) const noexcept {
        stbi_image_free(pixels);
    }
};

struct RadianceHeader {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // Offset of the first pixel byte.
    std::size_t data_offset = 0;
};

// One header line without its '\n'. Throws for a line longer than stb accepts or a missing '\n'.
std::string_view read_line(std::string_view text, std::size_t& pos, const char* what) {
    const std::size_t end = std::min(text.size(), pos + kMaxHeaderLine + 1);
    const std::size_t newline = text.substr(0, end).find('\n', pos);
    if (newline == std::string_view::npos) {
        throw HdrDecodeError(text.size() - pos > kMaxHeaderLine
                                 ? std::string("the ") + what + " is longer than " +
                                       std::to_string(kMaxHeaderLine) + " characters"
                                 : std::string("the file ends inside the ") + what +
                                       " (truncated header)");
    }
    const std::string_view line = text.substr(pos, newline - pos);
    // stb ends the header at a line whose first byte is NUL; this parser would read on to the real
    // blank line and validate other pixel data than the one stb decodes.
    if (line.find('\0') != std::string_view::npos) {
        throw HdrDecodeError(std::string("the ") + what + " contains a NUL byte");
    }
    pos = newline + 1;
    return line;
}

// `text` is exactly one non-negative or negative decimal integer; returns false when it is not.
bool parse_integer(std::string_view text, long long& value) {
    if (text.empty()) {
        return false;
    }
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

// Parses "-Y <height> +X <width>", the only orientation accepted.
void parse_resolution(std::string_view line, RadianceHeader& header) {
    constexpr std::string_view kYPrefix = "-Y ";
    constexpr std::string_view kXMarker = " +X ";
    if (!line.starts_with(kYPrefix)) {
        throw HdrDecodeError("unsupported orientation '" + std::string(line) +
                             "' (only '-Y <height> +X <width>' is supported)");
    }
    const std::size_t marker = line.find(kXMarker);
    if (marker == std::string_view::npos) {
        throw HdrDecodeError("unsupported orientation '" + std::string(line) +
                             "' (only '-Y <height> +X <width>' is supported)");
    }
    long long height = 0;
    long long width = 0;
    if (!parse_integer(line.substr(kYPrefix.size(), marker - kYPrefix.size()), height) ||
        !parse_integer(line.substr(marker + kXMarker.size()), width)) {
        throw HdrDecodeError("malformed resolution line '" + std::string(line) + "'");
    }
    if (height <= 0 || width <= 0) {
        throw HdrDecodeError("non-positive image size " + std::to_string(width) + " x " +
                             std::to_string(height));
    }
    if (width > static_cast<long long>(kMaxEnvironmentWidth)) {
        throw HdrDecodeError("the image is " + std::to_string(width) + " pixels wide; at most " +
                             std::to_string(kMaxEnvironmentWidth) + " are accepted");
    }
    if (width != 2 * height) {
        throw HdrDecodeError("the image is " + std::to_string(width) + " x " +
                             std::to_string(height) +
                             "; an equirectangular environment must be 2:1");
    }
    header.width = static_cast<std::uint32_t>(width);
    header.height = static_cast<std::uint32_t>(height);
}

RadianceHeader parse_header(std::span<const std::byte> encoded) {
    const std::string_view text(reinterpret_cast<const char*>(encoded.data()), encoded.size());
    RadianceHeader header;
    std::size_t pos = 0;

    // A binary file of another format has no newline in its first bytes: say what it is not,
    // rather than "truncated header".
    if (!text.starts_with("#?RADIANCE") && !text.starts_with("#?RGBE")) {
        throw HdrDecodeError(kNotRadiance);
    }
    const std::string_view magic = read_line(text, pos, "first header line");
    if (magic != "#?RADIANCE" && magic != "#?RGBE") {
        throw HdrDecodeError(kNotRadiance);
    }

    // Header variables up to the blank line; the FORMAT line must name the one supported layout.
    bool format_seen = false;
    for (;;) {
        const std::string_view line = read_line(text, pos, "header");
        if (line.empty()) {
            break;
        }
        if (line.starts_with(kFormatKey)) {
            const std::string_view value = line.substr(kFormatKey.size());
            if (value != kSupportedFormat) {
                throw HdrDecodeError("unsupported " + std::string(line) + " (only " +
                                     std::string(kFormatKey) + std::string(kSupportedFormat) +
                                     " is supported)");
            }
            format_seen = true;
        }
    }
    if (!format_seen) {
        throw HdrDecodeError(std::string("the header has no ") + std::string(kFormatKey) +
                             std::string(kSupportedFormat) + " line");
    }

    parse_resolution(read_line(text, pos, "resolution line"), header);
    header.data_offset = pos;
    return header;
}

// The bytes of one RLE channel of a scanline (runs and literal dumps filling `width` pixels).
// Throws for a truncated or malformed channel.
std::size_t rle_channel_bytes(std::span<const std::byte> data, std::uint32_t width,
                              const std::string& where) {
    std::size_t pos = 0;
    std::uint32_t filled = 0;
    while (filled < width) {
        if (pos >= data.size()) {
            throw HdrDecodeError("truncated pixel data (the file ends inside " + where + ")");
        }
        const auto count = std::to_integer<unsigned>(data[pos]);
        const bool run = count > kRunFlag;
        const unsigned span = run ? count - kRunFlag : count;
        if (span == 0 || span > width - filled) {
            throw HdrDecodeError("corrupt pixel data (a bad run length in " + where + ")");
        }
        const std::size_t consumed = run ? 2 : 1 + static_cast<std::size_t>(span);
        if (data.size() - pos < consumed) {
            throw HdrDecodeError("truncated pixel data (the file ends inside " + where + ")");
        }
        pos += consumed;
        filled += span;
    }
    return pos;
}

// Walks the pixel data the way stb will decode it and proves every byte it will read exists and
// is well formed, so that stb never meets the end of the file (where it reads zeros silently).
void validate_pixel_data(std::span<const std::byte> data, const RadianceHeader& header) {
    const auto byte_at = [&](std::size_t index) { return std::to_integer<unsigned>(data[index]); };
    if (header.width < kMinRleWidth) {
        const std::size_t needed = static_cast<std::size_t>(header.width) * header.height * 4;
        if (data.size() < needed) {
            throw HdrDecodeError("truncated pixel data (" + std::to_string(data.size()) +
                                 " bytes after the header, " + std::to_string(needed) + " needed)");
        }
        return;
    }

    std::size_t pos = 0;
    for (std::uint32_t row = 0; row < header.height; ++row) {
        const std::string where = "scanline " + std::to_string(row);
        if (data.size() - pos < 4) {
            throw HdrDecodeError("truncated pixel data (the file ends before " + where + ")");
        }
        if (byte_at(pos) != 2 || byte_at(pos + 1) != 2 ||
            (byte_at(pos + 2) & kRleLengthHighBit) != 0) {
            throw HdrDecodeError("unsupported pixel data: " + where +
                                 " is not run-length encoded (only new-style RLE is supported "
                                 "for widths of 8 and more)");
        }
        const unsigned length = (byte_at(pos + 2) << 8U) | byte_at(pos + 3);
        if (length != header.width) {
            throw HdrDecodeError("corrupt pixel data (" + where + " declares " +
                                 std::to_string(length) + " pixels, the image is " +
                                 std::to_string(header.width) + " wide)");
        }
        pos += 4;
        for (int channel = 0; channel < 4; ++channel) {
            pos += rle_channel_bytes(data.subspan(pos), header.width, where);
        }
    }
}

float aces(float x) noexcept {
    // Narkowicz's approximation, the same constants as aces_approx in shaders/tone_mapping.slang.
    const float mapped = (x * (2.51F * x + 0.03F)) / (x * (2.43F * x + 0.59F) + 0.14F);
    return std::clamp(mapped, 0.0F, 1.0F);
}

float srgb_encode(float linear) noexcept {
    return linear <= 0.0031308F ? 12.92F * linear : 1.055F * std::pow(linear, 1.0F / 2.4F) - 0.055F;
}

std::byte to_byte(float unit) noexcept {
    return static_cast<std::byte>(
        static_cast<unsigned>(std::lround(std::clamp(unit, 0.0F, 1.0F) * 255.0F)));
}

} // namespace

HdrImage decode_hdr_image(std::span<const std::byte> encoded) {
    if (encoded.empty()) {
        throw HdrDecodeError("the image file is empty");
    }
    if (encoded.size() > static_cast<std::size_t>(INT_MAX)) {
        throw HdrDecodeError("the encoded image is larger than 2 GiB");
    }
    const RadianceHeader header = parse_header(encoded);
    validate_pixel_data(encoded.subspan(header.data_offset), header);

    int width = 0;
    int height = 0;
    int components = 0;
    const std::unique_ptr<float, StbFree> pixels(
        stbi_loadf_from_memory(reinterpret_cast<const stbi_uc*>(encoded.data()),
                               static_cast<int>(encoded.size()), &width, &height, &components, 3));
    if (!pixels) {
        const char* reason = stbi_failure_reason();
        throw HdrDecodeError(std::string("cannot decode the image: ") +
                             (reason != nullptr ? reason : "unknown error"));
    }
    if (static_cast<std::uint32_t>(width) != header.width ||
        static_cast<std::uint32_t>(height) != header.height) {
        throw HdrDecodeError("the decoder disagrees with the header about the image size");
    }

    HdrImage image;
    image.width = header.width;
    image.height = header.height;
    const std::size_t count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3;
    // assign() copies straight from stb's buffer: no zero-fill pass first.
    image.rgb.assign(pixels.get(), pixels.get() + count);
    return image;
}

HdrImage decode_hdr_image_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw HdrDecodeError("cannot open " + core::to_utf8(path));
    }
    const std::streamoff length = file.tellg();
    if (length < 0) {
        throw HdrDecodeError("cannot determine the size of " + core::to_utf8(path));
    }
    if (length > static_cast<std::streamoff>(INT_MAX)) {
        throw HdrDecodeError(core::to_utf8(path) + " is larger than 2 GiB");
    }
    // The signature is checked on the first bytes before the whole file is allocated, so a huge
    // file that is not an environment image costs nothing.
    file.seekg(0);
    std::array<char, 10> head{};
    file.read(head.data(), static_cast<std::streamsize>(head.size()));
    const std::string_view start(head.data(), static_cast<std::size_t>(file.gcount()));
    if (length > 0 && !start.starts_with("#?RADIANCE") && !start.starts_with("#?RGBE")) {
        throw HdrDecodeError(kNotRadiance);
    }
    file.clear();
    file.seekg(0);
    std::vector<std::byte> bytes(static_cast<std::size_t>(length));
    if (!bytes.empty() &&
        !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(length))) {
        throw HdrDecodeError("cannot read " + core::to_utf8(path));
    }
    return decode_hdr_image(bytes);
}

std::size_t clamp_radiance_to_half_range(std::span<float> values) noexcept {
    std::size_t changed = 0;
    for (float& value : values) {
        float clamped = value;
        if (std::isnan(value) || value < 0.0F) {
            clamped = 0.0F;
        } else if (value > kHalfFloatMax) {
            clamped = kHalfFloatMax;
        }
        if (clamped != value) { // also true for a NaN, which compares unequal to everything
            value = clamped;
            ++changed;
        }
    }
    return changed;
}

std::vector<std::byte> environment_thumbnail_rgba8(const HdrImage& image, std::uint32_t edge) {
    if (edge == 0 || image.width == 0 || image.height == 0 ||
        image.rgb.size() != static_cast<std::size_t>(image.width) * image.height * 3) {
        throw std::invalid_argument(
            "environment_thumbnail_rgba8: a zero edge or an image without matching pixels");
    }
    // Opaque black everywhere, then the picture over the middle rows.
    std::vector<std::byte> out(static_cast<std::size_t>(edge) * edge * 4, std::byte{0});
    for (std::size_t i = 3; i < out.size(); i += 4) {
        out[i] = std::byte{255};
    }
    const std::uint64_t content_height = std::min<std::uint64_t>(
        edge, std::max<std::uint64_t>(1, std::uint64_t{edge} * image.height / image.width));
    const std::uint64_t top = (edge - content_height) / 2;

    for (std::uint64_t y = 0; y < content_height; ++y) {
        const std::uint64_t source_y0 = y * image.height / content_height;
        const std::uint64_t source_y1 =
            std::max(source_y0 + 1, (y + 1) * image.height / content_height);
        for (std::uint64_t x = 0; x < edge; ++x) {
            const std::uint64_t source_x0 = x * image.width / edge;
            const std::uint64_t source_x1 = std::max(source_x0 + 1, (x + 1) * image.width / edge);
            double sum[3] = {0.0, 0.0, 0.0};
            for (std::uint64_t sy = source_y0; sy < source_y1; ++sy) {
                for (std::uint64_t sx = source_x0; sx < source_x1; ++sx) {
                    const std::size_t at = static_cast<std::size_t>(sy * image.width + sx) * 3;
                    for (std::size_t c = 0; c < 3; ++c) {
                        // The radiance the GPU would see: capped to the half-float range.
                        sum[c] += std::clamp(image.rgb[at + c], 0.0F, kHalfFloatMax);
                    }
                }
            }
            const double samples =
                static_cast<double>((source_y1 - source_y0) * (source_x1 - source_x0));
            const std::size_t out_at = static_cast<std::size_t>((top + y) * edge + x) * 4;
            for (std::size_t c = 0; c < 3; ++c) {
                const float mean = static_cast<float>(sum[c] / samples);
                out[out_at + c] = to_byte(srgb_encode(aces(mean)));
            }
        }
    }
    return out;
}

} // namespace aurore::assets
