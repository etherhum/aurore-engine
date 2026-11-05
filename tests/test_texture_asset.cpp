#include <aurore/assets/texture_asset.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

using aurore::assets::decode_image;
using aurore::assets::decode_image_file;
using aurore::assets::DecodedImage;
using aurore::assets::format_of;
using aurore::assets::ImageDecodeError;
using aurore::assets::TextureRole;
using Catch::Matchers::ContainsSubstring;

namespace {

std::filesystem::path fixture(const char* name) {
    return std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / name;
}

// The RGBA bytes of pixel (x, y).
std::vector<unsigned> pixel(const DecodedImage& image, std::uint32_t x, std::uint32_t y) {
    const std::size_t offset = (static_cast<std::size_t>(y) * image.width + x) * 4;
    std::vector<unsigned> rgba;
    rgba.reserve(4);
    for (std::size_t i = 0; i < 4; ++i) {
        rgba.push_back(static_cast<unsigned>(image.rgba8[offset + i]));
    }
    return rgba;
}

std::vector<std::byte> bytes_of(const std::string& text) {
    std::vector<std::byte> bytes;
    bytes.reserve(text.size());
    for (const char c : text) {
        bytes.push_back(static_cast<std::byte>(c));
    }
    return bytes;
}

} // namespace

TEST_CASE("a colour slot samples sRGB and a data slot samples linear", "[assets][texture][role]") {
    CHECK(format_of(TextureRole::Color) == aurore::rhi::Format::R8G8B8A8_SRGB);
    CHECK(format_of(TextureRole::Data) == aurore::rhi::Format::R8G8B8A8_UNORM);
}

TEST_CASE("an 8-bit RGBA PNG decodes to its exact pixels", "[assets][texture]") {
    const DecodedImage image = decode_image_file(fixture("rgba_4x2.png"));

    REQUIRE(image.width == 4);
    REQUIRE(image.height == 2);
    REQUIRE(image.rgba8.size() == 4 * 2 * 4);
    CHECK(pixel(image, 0, 0) == std::vector<unsigned>{255, 0, 0, 255});
    CHECK(pixel(image, 1, 0) == std::vector<unsigned>{0, 255, 0, 128});
    CHECK(pixel(image, 2, 0) == std::vector<unsigned>{0, 0, 255, 0});
    CHECK(pixel(image, 3, 0) == std::vector<unsigned>{10, 20, 30, 255});
    CHECK(pixel(image, 0, 1) == std::vector<unsigned>{200, 100, 50, 255});
    CHECK(pixel(image, 1, 1) == std::vector<unsigned>{1, 2, 3, 4});
    CHECK(pixel(image, 3, 1) == std::vector<unsigned>{255, 255, 255, 255});
}

TEST_CASE("a 16-bit grayscale PNG is reduced to 8 bits and expanded to opaque RGBA",
          "[assets][texture]") {
    const DecodedImage image = decode_image_file(fixture("gray16_2x2.png"));

    REQUIRE(image.width == 2);
    REQUIRE(image.height == 2);
    CHECK(pixel(image, 0, 0) == std::vector<unsigned>{0, 0, 0, 255});
    CHECK(pixel(image, 1, 0) == std::vector<unsigned>{128, 128, 128, 255});
    CHECK(pixel(image, 0, 1) == std::vector<unsigned>{255, 255, 255, 255});
    CHECK(pixel(image, 1, 1) == std::vector<unsigned>{64, 64, 64, 255});
}

TEST_CASE("a JPEG decodes with its colours in the right places", "[assets][texture]") {
    const DecodedImage image = decode_image_file(fixture("red_blue_16x16.jpg"));

    REQUIRE(image.width == 16);
    REQUIRE(image.height == 16);
    const std::vector<unsigned> red = pixel(image, 2, 3);
    const std::vector<unsigned> blue = pixel(image, 13, 3);
    CHECK(red[0] > 240);
    CHECK(red[1] < 15);
    CHECK(red[2] < 15);
    CHECK(red[3] == 255);
    CHECK(blue[0] < 15);
    CHECK(blue[1] < 15);
    CHECK(blue[2] > 240);
    CHECK(blue[3] == 255);
}

TEST_CASE("the per-side limit is inclusive: 8192 pixels decode, 8193 do not", "[assets][texture]") {
    const DecodedImage image = decode_image_file(fixture("wide_8192x1.png"));
    REQUIRE(image.width == 8192);
    REQUIRE(image.height == 1);
    // The row counts 0..255 repeatedly in its grey channel.
    CHECK(pixel(image, 0, 0) == std::vector<unsigned>{0, 0, 0, 255});
    CHECK(pixel(image, 255, 0) == std::vector<unsigned>{255, 255, 255, 255});
    CHECK(pixel(image, 8191, 0) == std::vector<unsigned>{255, 255, 255, 255});
    CHECK_THROWS_AS(decode_image_file(fixture("wide_8193x1.png")), ImageDecodeError);
}

TEST_CASE("an image that cannot be used is refused with a specific cause",
          "[assets][texture][invalid]") {
    SECTION("one pixel over the per-side limit is refused before its pixels are decoded") {
        CHECK_THROWS_WITH(decode_image_file(fixture("wide_8193x1.png")),
                          ContainsSubstring("8193x1") && ContainsSubstring("8192"));
    }
    SECTION("a header that declares width 0 is refused") {
        CHECK_THROWS_AS(decode_image_file(fixture("zero_width.png")), ImageDecodeError);
    }
    SECTION("a PNG missing half of its data is refused") {
        CHECK_THROWS_AS(decode_image_file(fixture("truncated.png")), ImageDecodeError);
    }
    SECTION("an empty file is refused") {
        CHECK_THROWS_WITH(decode_image({}), ContainsSubstring("empty"));
    }
    SECTION("bytes that are neither PNG nor JPEG are refused even when stb could read them") {
        CHECK_THROWS_WITH(decode_image(bytes_of("GIF89a not a png")),
                          ContainsSubstring("PNG or JPEG"));
    }
    SECTION("a missing file is refused") {
        CHECK_THROWS_WITH(decode_image_file(fixture("does_not_exist.png")),
                          ContainsSubstring("cannot open"));
    }
    SECTION("a JPEG missing half of its data is refused") {
        CHECK_THROWS_AS(decode_image_file(fixture("truncated.jpg")), ImageDecodeError);
    }
    SECTION("a file that is not an image is refused from its first bytes") {
        // Not a PNG/JPEG signature: refused before the rest of the file would be read.
        CHECK_THROWS_WITH(decode_image_file(fixture("README.md")),
                          ContainsSubstring("PNG or JPEG"));
    }
}
