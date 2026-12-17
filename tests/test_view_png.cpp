#include <aurore/assets/texture_asset.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/view_png.hpp"
#include "project_test_support.hpp"

namespace {

using aurore::editor::write_view_png;

constexpr std::array<std::uint8_t, 16> pixels{
    255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 0, 31, 62, 93, 255,
};

TEST_CASE("Viewport PNG preserves row order, channels and alpha", "[editor][view_png]") {
    const aurore::test::TempDir temp("aurore-png-");
    const auto path = temp.root / u8"vue \u00e9t\u00e9.PnG";
    write_view_png(path, 2, 2, pixels);
    const auto image = aurore::assets::decode_image_file(path);
    CHECK(image.width == 2);
    CHECK(image.height == 2);
    CHECK(std::ranges::equal(image.rgba8, std::as_bytes(std::span(pixels))));
}

TEST_CASE("Viewport PNG accepts wide panels within the readback budget", "[editor][view_png]") {
    const aurore::test::TempDir temp("aurore-png-");
    const auto path = temp.root / "wide.png";
    const std::vector<std::uint8_t> row(5120 * 4, 255);
    write_view_png(path, 5120, 1, row);
    const auto image = aurore::assets::decode_image_file(path);
    CHECK(image.width == 5120);
    CHECK(image.height == 1);
}

TEST_CASE("Viewport PNG rejects invalid inputs before creating a file", "[editor][view_png]") {
    const aurore::test::TempDir temp("aurore-png-");
    const auto path = temp.root / "view.png";
    CHECK_THROWS_AS(write_view_png(path, 0, 2, {}), std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(path, 2, -1, pixels), std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(path, std::numeric_limits<int>::max(), 2, pixels),
                    std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(path, 2, std::numeric_limits<int>::max(), pixels),
                    std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(path, 2, 2, std::span(pixels).first(15)), std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(path, 1, 1, pixels), std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(temp.root / "view.txt", 2, 2, pixels), std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(temp.root / std::string("view\0.png", 9), 2, 2, pixels),
                    std::invalid_argument);
    CHECK_THROWS_AS(write_view_png(temp.root / "missing" / "view.png", 2, 2, pixels),
                    std::runtime_error);
    CHECK(std::filesystem::is_empty(temp.root));
}

#ifdef _WIN32
TEST_CASE("Viewport PNG rejects Windows devices and alternate streams", "[editor][view_png]") {
    using aurore::editor::valid_view_png_path;
    CHECK_FALSE(valid_view_png_path("NUL.png"));
    CHECK_FALSE(valid_view_png_path("dir/nul .scene.png"));
    CHECK_FALSE(valid_view_png_path("Com1.png"));
    CHECK_FALSE(valid_view_png_path(L"lpt\u00b2.png"));
    CHECK_FALSE(valid_view_png_path("scene.json:stream.png"));
    CHECK(valid_view_png_path("Nulled.png"));
}
#endif

TEST_CASE("Viewport PNG never truncates an existing file", "[editor][view_png]") {
    const aurore::test::TempDir temp("aurore-png-");
    const auto path = temp.root / "view.png";
    aurore::test::write_text_file(path, "preserve");
    CHECK_THROWS_AS(write_view_png(path, 2, 2, pixels), std::runtime_error);
    CHECK(std::filesystem::file_size(path) == 8);
}

} // namespace
