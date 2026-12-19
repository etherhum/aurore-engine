#include <aurore/assets/asset_manager.hpp>
#include <aurore/assets/environment_asset.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetKind;
using aurore::assets::AssetManager;
using aurore::assets::clamp_radiance_to_half_range;
using aurore::assets::decode_hdr_image;
using aurore::assets::decode_hdr_image_file;
using aurore::assets::environment_thumbnail_rgba8;
using aurore::assets::HdrDecodeError;
using aurore::assets::HdrImage;
using aurore::assets::kHalfFloatMax;
using aurore::assets::PreviewStatus;
using aurore::assets::ResolveStatus;
using aurore::core::AssetId;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using Catch::Matchers::ContainsSubstring;

namespace {

using Bytes = std::vector<std::byte>;

std::string header_text(long long width, long long height) {
    return "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " + std::to_string(height) + " +X " +
           std::to_string(width) + "\n";
}

Bytes to_bytes(const std::string& text) {
    Bytes bytes;
    for (const char c : text) {
        bytes.push_back(static_cast<std::byte>(c));
    }
    return bytes;
}

void append(Bytes& bytes, const std::vector<unsigned>& values) {
    for (const unsigned value : values) {
        bytes.push_back(static_cast<std::byte>(value));
    }
}

// One new-style RLE scanline of 8 pixels (the narrowest width that is RLE): red is a run of 8
// copies of 128, green a dump 0,16,..,112, blue a run of four 0 then a dump 1,2,3,4 and the
// exponent a run of 8 copies of 129. Pixel i is therefore (1, i / 8, {0,0,0,0,1,2,3,4}[i] / 128).
std::vector<unsigned> rle_scanline_8() {
    return {2,   2,   0,  8,                       // scanline header: width 8
            136, 128,                              // R: run of 8
            8,   0,   16, 32, 48, 64, 80, 96, 112, // G: dump of 8
            132, 0,   4,  1,  2,  3,  4,           // B: run of 4, dump of 4
            136, 129};                             // E: run of 8
}

// An 8 x 4 image of four identical scanlines.
Bytes rle_image_8x4() {
    Bytes bytes = to_bytes(header_text(8, 4));
    for (int row = 0; row < 4; ++row) {
        append(bytes, rle_scanline_8());
    }
    return bytes;
}

std::string cause_of(const Bytes& encoded) {
    try {
        static_cast<void>(decode_hdr_image(encoded));
    } catch (const HdrDecodeError& error) {
        return error.what();
    }
    return {};
}

std::filesystem::path sample_environment() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Environments" /
           "kloppenheim_06_puresky_1k.hdr";
}

} // namespace

TEST_CASE("flat RGBE pixels decode to hand-computed radiance, above 1.0 included",
          "[assets][environment][decode]") {
    // A 2 x 1 image is stored flat. (128, 64, 32, e=129) is (128, 64, 32) * 2^(129 - 136), i.e.
    // (1, 0.5, 0.25); mantissas of 255 with e=137 are 255 * 2 = 510 per channel (no 8-bit clamp);
    // the exponent 0 is the black pixel.
    Bytes bytes = to_bytes(header_text(2, 1));
    append(bytes, {128, 64, 32, 129, 255, 255, 255, 137});
    const HdrImage image = decode_hdr_image(bytes);
    REQUIRE(image.width == 2);
    REQUIRE(image.height == 1);
    REQUIRE(image.rgb.size() == 6);
    CHECK(image.rgb[0] == 1.0F);
    CHECK(image.rgb[1] == 0.5F);
    CHECK(image.rgb[2] == 0.25F);
    CHECK(image.rgb[3] == 510.0F);
    CHECK(image.rgb[4] == 510.0F);
    CHECK(image.rgb[5] == 510.0F);

    // Data past the pixels is ignored, a black pixel needs no exponent arithmetic.
    Bytes black = to_bytes(header_text(2, 1));
    append(black, {200, 100, 50, 0, 1, 2, 3, 128, 99, 99});
    const HdrImage dark = decode_hdr_image(black);
    CHECK(dark.rgb[0] == 0.0F);
    CHECK(dark.rgb[2] == 0.0F);
    // The second pixel (1, 2, 3, e=128) is (1, 2, 3) * 2^-8.
    CHECK(dark.rgb[3] == 0.00390625F);
    CHECK(dark.rgb[4] == 0.0078125F);
    CHECK(dark.rgb[5] == 0.01171875F);
}

TEST_CASE("run-length encoded scanlines decode runs and dumps per channel",
          "[assets][environment][decode]") {
    const HdrImage image = decode_hdr_image(rle_image_8x4());
    REQUIRE(image.width == 8);
    REQUIRE(image.height == 4);
    REQUIRE(image.rgb.size() == 8U * 4U * 3U);
    const float blue[8] = {0, 0, 0, 0, 1, 2, 3, 4};
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t x = 0; x < 8; ++x) {
            const std::size_t at = (row * 8 + x) * 3;
            INFO("row " << row << " x " << x);
            CHECK(image.rgb[at] == 1.0F);                               // 128 * 2^-7
            CHECK(image.rgb[at + 1] == static_cast<float>(x) * 0.125F); // 16 x * 2^-7
            CHECK(image.rgb[at + 2] == blue[x] * 0.0078125F);           // b * 2^-7
        }
    }
}

TEST_CASE("each unusable file is refused with its own cause", "[assets][environment][decode]") {
    const auto with_header = [](const std::string& header, const std::vector<unsigned>& body) {
        Bytes bytes = to_bytes(header);
        append(bytes, body);
        return bytes;
    };
    const std::string fmt = "FORMAT=32-bit_rle_rgbe\n\n";

    SECTION("not a Radiance file") {
        CHECK_THAT(cause_of(to_bytes("hello")), ContainsSubstring("not a Radiance HDR image"));
        CHECK_THAT(cause_of(with_header("\x89PNG\r\n\x1a\n", {0, 0, 0})),
                   ContainsSubstring("not a Radiance HDR image"));
        CHECK_THAT(cause_of(to_bytes("#?RADIANCEX\n")), ContainsSubstring("not a Radiance"));
        CHECK_THAT(cause_of({}), ContainsSubstring("empty"));
    }
    SECTION("the #?RGBE signature is accepted too") {
        Bytes bytes = to_bytes("#?RGBE\n" + fmt + "-Y 1 +X 2\n");
        append(bytes, {128, 128, 128, 129, 0, 0, 0, 0});
        CHECK(cause_of(bytes).empty());
    }
    SECTION("a header that stops early") {
        CHECK_THAT(cause_of(to_bytes("#?RADIANCE")), ContainsSubstring("truncated header"));
        CHECK_THAT(cause_of(to_bytes("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n")),
                   ContainsSubstring("truncated header"));
        CHECK_THAT(cause_of(to_bytes("#?RADIANCE\n" + fmt)), ContainsSubstring("truncated header"));
    }
    SECTION("the format line") {
        CHECK_THAT(cause_of(to_bytes("#?RADIANCE\nFORMAT=32-bit_rle_xyze\n\n-Y 1 +X 2\n")),
                   ContainsSubstring("unsupported FORMAT=32-bit_rle_xyze"));
        CHECK_THAT(cause_of(to_bytes("#?RADIANCE\n\n-Y 1 +X 2\n")),
                   ContainsSubstring("no FORMAT=32-bit_rle_rgbe"));
    }
    SECTION("only the -Y +X orientation") {
        for (const char* line : {"+Y 4 +X 8", "-Y 4 -X 8", "+X 8 +Y 4", "-Y 4"}) {
            INFO(line);
            CHECK_THAT(cause_of(to_bytes("#?RADIANCE\n" + fmt + line + "\n")),
                       ContainsSubstring("unsupported orientation"));
        }
        CHECK_THAT(cause_of(to_bytes("#?RADIANCE\n" + fmt + "-Y four +X 8\n")),
                   ContainsSubstring("malformed resolution"));
    }
    SECTION("sizes") {
        CHECK_THAT(cause_of(to_bytes(header_text(0, 0))), ContainsSubstring("non-positive"));
        CHECK_THAT(cause_of(to_bytes(header_text(-8, -4))), ContainsSubstring("non-positive"));
        CHECK_THAT(cause_of(to_bytes(header_text(8, 0))), ContainsSubstring("non-positive"));
        CHECK_THAT(cause_of(to_bytes(header_text(1024, 1024))), ContainsSubstring("2:1"));
        CHECK_THAT(cause_of(to_bytes(header_text(9, 4))), ContainsSubstring("2:1"));
        CHECK_THAT(cause_of(to_bytes(header_text(99999999999, 1))), ContainsSubstring("at most"));
        CHECK_THAT(cause_of(to_bytes(header_text(8192, 4096))),
                   ContainsSubstring("8192 pixels wide; at most 4096"));
        // The cap is inclusive: 4096 x 2048 passes the header checks and fails later on its data.
        CHECK_THAT(cause_of(to_bytes(header_text(4096, 2048))), ContainsSubstring("truncated"));
    }
    SECTION("flat data that stops early") {
        Bytes bytes = to_bytes(header_text(2, 1));
        append(bytes, {128, 128, 128, 129, 128, 128, 128});
        CHECK_THAT(cause_of(bytes), ContainsSubstring("truncated pixel data"));
        CHECK_THAT(cause_of(to_bytes(header_text(2, 1))),
                   ContainsSubstring("truncated pixel data"));
    }
    SECTION("RLE data that stops early, at a scanline boundary and inside one") {
        const Bytes whole = rle_image_8x4();
        const std::size_t header = header_text(8, 4).size();
        const std::size_t scanline = rle_scanline_8().size();
        // Without the check stb would fill the missing rows with zeros and report success.
        const Bytes after_two(whole.begin(),
                              whole.begin() + static_cast<std::ptrdiff_t>(header + 2 * scanline));
        CHECK_THAT(cause_of(after_two), ContainsSubstring("ends before scanline 2"));
        const Bytes inside(whole.begin(),
                           whole.begin() + static_cast<std::ptrdiff_t>(header + 3 * scanline + 10));
        CHECK_THAT(cause_of(inside), ContainsSubstring("ends inside scanline 3"));
        const Bytes no_data(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(header));
        CHECK_THAT(cause_of(no_data), ContainsSubstring("ends before scanline 0"));
        // The whole file is fine.
        CHECK(cause_of(whole).empty());
    }
    SECTION("pixel data of an unsupported or corrupt shape") {
        // Flat data for a width that must be RLE.
        Bytes flat = to_bytes(header_text(8, 4));
        for (int i = 0; i < 8 * 4; ++i) {
            append(flat, {10, 20, 30, 129});
        }
        CHECK_THAT(cause_of(flat), ContainsSubstring("not run-length encoded"));

        // A scanline that declares another width.
        Bytes wrong_length = to_bytes(header_text(8, 4));
        std::vector<unsigned> scanline = rle_scanline_8();
        scanline[3] = 9;
        append(wrong_length, scanline);
        CHECK_THAT(cause_of(wrong_length), ContainsSubstring("declares 9 pixels"));

        // A zero-length run and a run past the end of the scanline.
        Bytes zero_run = to_bytes(header_text(8, 4));
        scanline = rle_scanline_8();
        scanline[4] = 0;
        append(zero_run, scanline);
        CHECK_THAT(cause_of(zero_run), ContainsSubstring("bad run length"));
        Bytes long_run = to_bytes(header_text(8, 4));
        scanline = rle_scanline_8();
        scanline[4] = 128 + 9;
        append(long_run, scanline);
        CHECK_THAT(cause_of(long_run), ContainsSubstring("bad run length"));
    }
}

TEST_CASE("run lengths at the edge of the format decode like stb",
          "[assets][environment][decode]") {
    // A 128-wide scanline: a count of exactly 128 is a literal dump (not a run), 129..255 are runs
    // of 1..127. R is a dump of 128 bytes (i), G a run of 127 plus a dump of 1, B a dump of 128
    // zeros and E a run of 127 plus a dump of 1.
    std::vector<unsigned> scanline = {2, 2, 0, 128};
    scanline.push_back(128);
    for (unsigned i = 0; i < 128; ++i) {
        scanline.push_back(i);
    }
    scanline.insert(scanline.end(), {128 + 127, 64, 1, 64});
    scanline.push_back(128);
    scanline.insert(scanline.end(), 128, 0U);
    scanline.insert(scanline.end(), {128 + 127, 129, 1, 129});
    Bytes bytes = to_bytes(header_text(128, 64));
    for (int row = 0; row < 64; ++row) {
        append(bytes, scanline);
    }
    const HdrImage image = decode_hdr_image(bytes);
    REQUIRE(image.width == 128);
    REQUIRE(image.height == 64);
    for (const std::size_t row : {std::size_t{0}, std::size_t{63}}) {
        for (const std::size_t x :
             {std::size_t{0}, std::size_t{5}, std::size_t{126}, std::size_t{127}}) {
            const std::size_t at = (row * 128 + x) * 3;
            INFO("row " << row << " x " << x);
            CHECK(image.rgb[at] == static_cast<float>(x) / 128.0F);
            CHECK(image.rgb[at + 1] == 0.5F);
            CHECK(image.rgb[at + 2] == 0.0F);
        }
    }

    // The narrowest flat image the 2:1 rule allows is 6 x 3 (widths below 8 are stored flat).
    Bytes flat = to_bytes(header_text(6, 3));
    for (int pixel = 0; pixel < 18; ++pixel) {
        append(flat, {128, 128, 128, 129});
    }
    CHECK(decode_hdr_image(flat).rgb.size() == 6U * 3U * 3U);
    flat.pop_back();
    CHECK_THAT(cause_of(flat), ContainsSubstring("truncated pixel data"));
}

TEST_CASE("a header that stb would read differently is refused", "[assets][environment][decode]") {
    // stb ends the header at a line starting with NUL; reading on to the "real" blank line would
    // validate other bytes than the ones it decodes.
    Bytes bytes = to_bytes("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n");
    bytes.push_back(std::byte{0});
    for (const char c : std::string("\n-Y 4 +X 8\n\n-Y 4 +X 8\n")) {
        bytes.push_back(static_cast<std::byte>(c));
    }
    for (int row = 0; row < 4; ++row) {
        append(bytes, rle_scanline_8());
    }
    CHECK_THAT(cause_of(bytes), ContainsSubstring("contains a NUL byte"));

    // A scanline after the first that is not RLE (the first one is fine).
    Bytes mixed = rle_image_8x4();
    const std::size_t third = header_text(8, 4).size() + 2 * rle_scanline_8().size();
    mixed[third] = std::byte{7};
    CHECK_THAT(cause_of(mixed), ContainsSubstring("scanline 2 is not run-length encoded"));
}

TEST_CASE("a refused file reports through the file reader too", "[assets][environment][decode]") {
    const TempDir dir("aurore_hdr_file_");
    CHECK_THROWS_WITH(decode_hdr_image_file(dir.root / "missing.hdr"),
                      ContainsSubstring("cannot open"));
    {
        std::ofstream out(dir.root / "bad.hdr", std::ios::binary);
        out << "not an hdr";
    }
    CHECK_THROWS_WITH(decode_hdr_image_file(dir.root / "bad.hdr"),
                      ContainsSubstring("not a Radiance HDR image"));
    // A PNG-like file is refused from its first bytes.
    {
        std::ofstream out(dir.root / "png.hdr", std::ios::binary);
        out << "\x89PNG\r\n\x1a\n" << std::string(1000, 'x');
    }
    CHECK_THROWS_WITH(decode_hdr_image_file(dir.root / "png.hdr"),
                      ContainsSubstring("not a Radiance HDR image"));
    const Bytes good = rle_image_8x4();
    {
        std::ofstream out(dir.root / "good.hdr", std::ios::binary);
        out.write(reinterpret_cast<const char*>(good.data()),
                  static_cast<std::streamsize>(good.size()));
    }
    CHECK(decode_hdr_image_file(dir.root / "good.hdr").rgb.size() == 8U * 4U * 3U);
}

TEST_CASE("the committed sample sky decodes as float radiance beyond 1.0",
          "[assets][environment][content]") {
    const HdrImage image = decode_hdr_image_file(sample_environment());
    REQUIRE(image.width == 1024);
    REQUIRE(image.height == 512);
    REQUIRE(image.rgb.size() == 1024U * 512U * 3U);
    float largest = 0.0F;
    for (const float value : image.rgb) {
        REQUIRE(std::isfinite(value));
        REQUIRE(value >= 0.0F);
        largest = std::max(largest, value);
    }
    // An 8-bit pipeline could not hold this: the sky is unclipped radiance.
    CHECK(largest > 1.0F);
    // It is within the half-float range, so nothing needs the cap.
    CHECK(largest <= kHalfFloatMax);
}

TEST_CASE("radiance is capped to the half-float range and never goes negative or NaN",
          "[assets][environment][clamp]") {
    constexpr float kInf = std::numeric_limits<float>::infinity();
    constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
    std::vector<float> values = {0.0F,    1.0F, 510.0F, kHalfFloatMax, kHalfFloatMax + 32.0F,
                                 1.0e30F, kInf, -1.0F,  -kInf,         kNan};
    CHECK(clamp_radiance_to_half_range(values) == 6);
    CHECK(values[0] == 0.0F);
    CHECK(values[1] == 1.0F);
    CHECK(values[2] == 510.0F);
    CHECK(values[3] == kHalfFloatMax); // exactly the maximum is kept (and not counted)
    CHECK(values[4] == kHalfFloatMax);
    CHECK(values[5] == kHalfFloatMax);
    CHECK(values[6] == kHalfFloatMax);
    CHECK(values[7] == 0.0F);
    CHECK(values[8] == 0.0F);
    CHECK(values[9] == 0.0F);

    std::vector<float> fine = {0.0F, 2.5F, kHalfFloatMax};
    CHECK(clamp_radiance_to_half_range(fine) == 0);
    CHECK(clamp_radiance_to_half_range({}) == 0);
}

namespace {

HdrImage constant_image(std::uint32_t width, std::uint32_t height, float radiance) {
    HdrImage image{.width = width, .height = height, .rgb = {}};
    image.rgb.assign(static_cast<std::size_t>(width) * height * 3, radiance);
    return image;
}

unsigned channel(const Bytes& rgba, std::uint32_t edge, std::uint32_t x, std::uint32_t y, int c) {
    return std::to_integer<unsigned>(rgba[(static_cast<std::size_t>(y) * edge + x) * 4 + c]);
}

} // namespace

TEST_CASE("the thumbnail tone maps with the lit shader's ACES curve and sRGB",
          "[assets][environment][thumbnail]") {
    constexpr std::uint32_t kEdge = 8;
    // Radiance 1.0: ACES(1) = 2.54 / 3.16 = 0.8038, sRGB-encoded 0.9083 -> 232 of 255.
    const Bytes one = environment_thumbnail_rgba8(constant_image(16, 8, 1.0F), kEdge);
    REQUIRE(one.size() == kEdge * kEdge * 4);
    // A 2:1 image fills 4 of the 8 rows, centred: rows 2..5; the bars are opaque black.
    for (std::uint32_t x = 0; x < kEdge; ++x) {
        for (const std::uint32_t y : {0U, 1U, 6U, 7U}) {
            CHECK(channel(one, kEdge, x, y, 0) == 0);
            CHECK(channel(one, kEdge, x, y, 3) == 255);
        }
        for (std::uint32_t y = 2; y < 6; ++y) {
            for (int c = 0; c < 3; ++c) {
                CHECK(std::abs(static_cast<int>(channel(one, kEdge, x, y, c)) - 232) <= 1);
            }
            CHECK(channel(one, kEdge, x, y, 3) == 255);
        }
    }

    // Black stays black, an enormous radiance (beyond half range too) saturates to white.
    const Bytes black = environment_thumbnail_rgba8(constant_image(16, 8, 0.0F), kEdge);
    CHECK(channel(black, kEdge, 3, 3, 0) == 0);
    const Bytes bright = environment_thumbnail_rgba8(constant_image(16, 8, 1.0e9F), kEdge);
    CHECK(channel(bright, kEdge, 3, 3, 1) == 255);
}

TEST_CASE("the thumbnail averages radiance before tone mapping and keeps the aspect",
          "[assets][environment][thumbnail]") {
    // Two pixels, 0 and 2 W/sr/m2: their linear mean is 1.0 (232), not the mean of the tone-mapped
    // values (0 and ACES(2) = 0.9 -> ~ 243 / 2).
    HdrImage pair{.width = 2, .height = 1, .rgb = {0, 0, 0, 2, 2, 2}};
    const Bytes one = environment_thumbnail_rgba8(pair, 1);
    REQUIRE(one.size() == 4);
    CHECK(std::abs(static_cast<int>(channel(one, 1, 0, 0, 0)) - 232) <= 1);

    // Two source columns per output column: the left half dark, the right half bright.
    HdrImage halves{.width = 4, .height = 2, .rgb = {}};
    for (std::uint32_t y = 0; y < 2; ++y) {
        for (std::uint32_t x = 0; x < 4; ++x) {
            const float v = x < 2 ? 0.0F : 1.0e6F;
            halves.rgb.insert(halves.rgb.end(), {v, v, v});
        }
    }
    const Bytes thumb = environment_thumbnail_rgba8(halves, 2);
    // 4 x 2 at edge 2 is 2 x 1 content rows: row 0 is black bar? (2 * 2 / 4 = 1 row, top 0).
    CHECK(channel(thumb, 2, 0, 0, 0) == 0);
    CHECK(channel(thumb, 2, 1, 0, 0) == 255);
    CHECK(channel(thumb, 2, 0, 1, 3) == 255);

    CHECK_THROWS_AS(environment_thumbnail_rgba8(pair, 0), std::invalid_argument);
    CHECK_THROWS_AS(environment_thumbnail_rgba8(HdrImage{}, 8), std::invalid_argument);
}

namespace {

// A temporary project with environment files: each added file is a real 8 x 4 RLE image.
struct EnvironmentProject {
    TempDir dir{"aurore_environment_"};
    CountingDevice device;
    AssetManager manager{device};

    EnvironmentProject() {
        write_project(dir.root, "Env");
    }
    [[nodiscard]] std::filesystem::path assets() const {
        return dir.root / "Assets";
    }
    std::filesystem::path write_file(const std::string& relative, const Bytes& bytes) const {
        const std::filesystem::path path = assets() / relative;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        return path;
    }
    // A cataloged environment (sidecar written directly), valid when `bytes` is.
    AssetId add(const std::string& relative, const Bytes& bytes = rle_image_8x4()) {
        const std::filesystem::path path = write_file(relative, bytes);
        const AssetId id = AssetId::generate();
        write_sidecar(path, id, AssetKind::Environment);
        return id;
    }
    void open() {
        manager.open_project(aurore::assets::load_project(dir.root).value());
    }
};

} // namespace

TEST_CASE("an environment resolves to one resident float image and keeps it on a failed resolve",
          "[assets][environment][resolve]") {
    EnvironmentProject project;
    const AssetId first = project.add("Sky/first.hdr");
    const AssetId second = project.add("Sky/second.hdr");
    Bytes broken = rle_image_8x4();
    broken.resize(broken.size() - 5);
    const AssetId bad = project.add("Sky/bad.hdr", broken);
    const AssetId gone = project.add("Sky/gone.hdr");
    project.open();
    std::filesystem::remove(project.assets() / "Sky" / "gone.hdr");

    CHECK(project.manager.find_environment(first) == nullptr);
    CHECK(project.manager.resolve_environment(first).status == ResolveStatus::Loaded);
    const aurore::assets::ResidentEnvironment* resident = project.manager.find_environment(first);
    REQUIRE(resident != nullptr);
    CHECK(resident->image.width == 8);
    CHECK(resident->image.height == 4);
    CHECK(resident->image.rgb.size() == 8U * 4U * 3U);
    CHECK(project.manager.resolve_environment(first).status == ResolveStatus::AlreadyLoaded);

    // A failed resolve changes nothing: not a vanished file, not a malformed one.
    const auto missing = project.manager.resolve_environment(gone);
    CHECK(missing.status == ResolveStatus::SourceMissing);
    const auto refused = project.manager.resolve_environment(bad);
    CHECK(refused.status == ResolveStatus::ImportFailed);
    CHECK_THAT(refused.detail, ContainsSubstring("truncated pixel data"));
    CHECK_THAT(refused.detail, ContainsSubstring("bad.hdr"));
    CHECK(project.manager.find_environment(first) != nullptr);
    CHECK(project.manager.find_environment(bad) == nullptr);
    CHECK(project.manager.resolve_environment(AssetId::generate()).status ==
          ResolveStatus::NotInCatalog);

    // One environment is resident at a time: the next successful resolve replaces it.
    CHECK(project.manager.resolve_environment(second).status == ResolveStatus::Loaded);
    CHECK(project.manager.find_environment(second) != nullptr);
    CHECK(project.manager.find_environment(first) == nullptr);

    // Decoding creates no GPU resource: the processed images come later.
    CHECK(project.device.textures_created() == 0);
    CHECK(project.device.live_sampled_images() == 0);
}

TEST_CASE("an environment id used as a texture, material or mesh is WrongKind and vice versa",
          "[assets][environment][resolve]") {
    EnvironmentProject project;
    const AssetId environment = project.add("sky.hdr");
    const AssetId texture = AssetId::generate();
    project.write_file("t.png", to_bytes("x"));
    write_sidecar(project.assets() / "t.png", texture, AssetKind::Texture);
    project.open();

    const auto as_mesh = project.manager.resolve(environment);
    CHECK(as_mesh.status == ResolveStatus::WrongKind);
    CHECK_THAT(as_mesh.detail, ContainsSubstring("is an environment asset, not a mesh"));
    CHECK(project.manager.resolve_texture(environment, aurore::assets::TextureRole::Color).status ==
          ResolveStatus::WrongKind);
    CHECK(project.manager.resolve_material(environment).status == ResolveStatus::WrongKind);
    const auto as_environment = project.manager.resolve_environment(texture);
    CHECK(as_environment.status == ResolveStatus::WrongKind);
    CHECK_THAT(as_environment.detail, ContainsSubstring("is a texture asset, not an environment"));
    CHECK(project.device.textures_created() == 0);
    CHECK(project.manager.material_table().size() == 0);
    CHECK(project.manager.find_environment(texture) == nullptr);
}

TEST_CASE("an environment is registered by its decoded file and gets an environment sidecar",
          "[assets][environment][import]") {
    EnvironmentProject project;
    project.open();
    const std::filesystem::path good = project.write_file("Sky/good.hdr", rle_image_8x4());

    const AssetId id = project.manager.import_project_environment(good);
    CHECK_FALSE(id.is_null());
    CHECK(project.manager.catalog().find(id)->kind == AssetKind::Environment);
    const nlohmann::json sidecar = [&] {
        std::ifstream in(good.string() + ".meta.json");
        return nlohmann::json::parse(in);
    }();
    CHECK(sidecar.at("kind") == "environment");
    CHECK(sidecar.at("importer_name") == "environment_hdr");
    CHECK(sidecar.at("importer_version") == 1);
    // The same file again is the same asset.
    CHECK(project.manager.import_project_environment(good) == id);
    CHECK(project.manager.resolve_environment(id).status == ResolveStatus::Loaded);

    // A file decode_hdr_image refuses is not registered and leaves no sidecar.
    Bytes broken = rle_image_8x4();
    broken.resize(broken.size() - 5);
    const std::filesystem::path bad = project.write_file("Sky/bad.hdr", broken);
    CHECK_THROWS_WITH(project.manager.import_project_environment(bad),
                      ContainsSubstring("truncated pixel data"));
    CHECK_FALSE(std::filesystem::exists(bad.string() + ".meta.json"));
    CHECK(project.manager.catalog().size() == 1);

    // A texture's file is refused with its kind, leaving the texture's sidecar alone.
    const std::filesystem::path other = project.write_file("Sky/other.hdr", rle_image_8x4());
    write_sidecar(other, AssetId::generate(), AssetKind::Texture);
    CHECK_THROWS_WITH(project.manager.import_project_environment(other),
                      ContainsSubstring("texture asset, not an environment"));
}

TEST_CASE("an environment preview is one transient texture and never replaces the resident one",
          "[assets][environment][preview]") {
    EnvironmentProject project;
    const AssetId scene_sky = project.add("scene.hdr");
    const AssetId browsed = project.add("browsed.hdr");
    const AssetId other = project.add("other.hdr");
    Bytes broken = rle_image_8x4();
    broken.resize(broken.size() - 5);
    const AssetId bad = project.add("bad.hdr", broken);
    project.open();
    REQUIRE(project.manager.resolve_environment(scene_sky).ok());

    {
        project.manager.begin_preview_frame();
        aurore::assets::PreviewScope scope = project.manager.begin_preview();
        const aurore::assets::PreviewTexture preview = scope.environment(browsed);
        REQUIRE(preview.status == PreviewStatus::Ready);
        const auto* desc = project.device.texture_desc(preview.texture);
        REQUIRE(desc != nullptr);
        CHECK(desc->width == 128);
        CHECK(desc->height == 128);
        CHECK(desc->format == aurore::rhi::Format::R8G8B8A8_SRGB);
        CHECK_FALSE(desc->generate_mips);
        CHECK(project.device.live_textures() == 1);
        // The same asset again in the scope is reused; another one waits for the next frame.
        CHECK(scope.environment(browsed).texture.bindless_index == preview.texture.bindless_index);
        CHECK(scope.environment(other).status == PreviewStatus::Deferred);
        CHECK(project.device.live_textures() == 1);
        project.manager.begin_preview_frame();
        CHECK(scope.environment(other).status == PreviewStatus::Ready);
        CHECK(project.device.live_textures() == 2);
        // A refused file fails with its cause, and nothing is left behind.
        project.manager.begin_preview_frame();
        const auto failed = scope.environment(bad);
        CHECK(failed.status == PreviewStatus::Failed);
        CHECK_THAT(failed.detail, ContainsSubstring("truncated pixel data"));
        CHECK(project.device.live_textures() == 2);
    }
    // Ending the scope releases its textures; the scene's environment was never touched.
    CHECK(project.device.live_textures() == 0);
    REQUIRE(project.manager.find_environment(scene_sky) != nullptr);
    CHECK(project.manager.find_environment(browsed) == nullptr);
}

TEST_CASE("an environment preview keeps the texture reserve for the scene",
          "[assets][environment][preview]") {
    EnvironmentProject project;
    const AssetId sky = project.add("sky.hdr");
    project.open();
    const std::uint32_t reserve = AssetManager::kPreviewTextureReserve;

    project.device.set_texture_capacity(reserve); // no slot beyond the reserve
    {
        project.manager.begin_preview_frame();
        aurore::assets::PreviewScope scope = project.manager.begin_preview();
        const auto refused = scope.environment(sky);
        CHECK(refused.status == PreviewStatus::Failed);
        CHECK_THAT(refused.detail, ContainsSubstring("capacity leaves no spare slot"));
    }
    project.device.set_texture_capacity(reserve + 1); // exactly one spare slot
    {
        project.manager.begin_preview_frame();
        aurore::assets::PreviewScope scope = project.manager.begin_preview();
        CHECK(scope.environment(sky).status == PreviewStatus::Ready);
    }
    CHECK(project.device.live_textures() == 0);
}
