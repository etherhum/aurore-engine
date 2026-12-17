#include <aurore/core/error.hpp>
#include <aurore/core/fs.hpp>
#include <aurore/core/hash.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "test_scratch.hpp"

namespace fs = aurore::core::fs;
using aurore::core::ErrorCode;

namespace {

std::filesystem::path scratch_dir(const std::string& name) {
    const std::filesystem::path dir = aurore::test::process_scratch_root() / ("core_fs_" + name);
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::string read_text(const std::filesystem::path& path) {
    const auto bytes = fs::read_file(path);
    REQUIRE(bytes);
    return {bytes->begin(), bytes->end()};
}

std::size_t file_count(const std::filesystem::path& dir) {
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        count += entry.is_regular_file() ? 1U : 0U;
    }
    return count;
}

} // namespace

TEST_CASE("write_atomic creates and replaces a file and leaves no temporary file", "[core][fs]") {
    const std::filesystem::path dir = scratch_dir("replace");
    const std::filesystem::path path = dir / "data.txt";

    REQUIRE(fs::write_atomic(path, std::string_view("first")));
    CHECK(read_text(path) == "first");
    REQUIRE(fs::write_atomic(path, std::string_view("second, longer")));
    CHECK(read_text(path) == "second, longer");
    REQUIRE(fs::write_atomic(path, std::string_view("")));
    CHECK(read_text(path).empty());

    const std::vector<std::uint8_t> binary = {0x00, 0xFF, 0x0A, 0x0D, 0x1A};
    REQUIRE(fs::write_atomic(path, binary));
    CHECK(fs::read_file(path).value() == binary); // no newline translation
    CHECK(file_count(dir) == 1);
}

TEST_CASE("a failed write_atomic leaves the previous file and no temporary file", "[core][fs]") {
    const std::filesystem::path dir = scratch_dir("fault");
    const std::filesystem::path path = dir / "data.txt";
    REQUIRE(fs::write_atomic(path, std::string_view("kept")));

    SECTION("an injected fault after the temporary file is written") {
        fs::WriteFaultScope fault(1);
        REQUIRE(fs::write_atomic(path, std::string_view("allowed")));
        const auto failed = fs::write_atomic(path, std::string_view("refused"));
        REQUIRE_FALSE(failed);
        CHECK(failed.error().code == ErrorCode::Io);
        CHECK(failed.error().message.find("data.txt") != std::string::npos);
        CHECK(fault.attempts() == 2);
        CHECK(read_text(path) == "allowed");
    }
    SECTION("a target directory that does not exist") {
        const auto failed = fs::write_atomic(dir / "missing" / "data.txt", std::string_view("x"));
        REQUIRE_FALSE(failed);
        CHECK(failed.error().code == ErrorCode::Io);
        CHECK(read_text(path) == "kept");
    }
    CHECK(file_count(dir) == 1);

    // Outside the scope nothing fails.
    REQUIRE(fs::write_atomic(path, std::string_view("after")));
    CHECK(read_text(path) == "after");
}

TEST_CASE("read_file reports a missing file as an Io error", "[core][fs]") {
    const auto missing = fs::read_file(scratch_dir("missing") / "nothing.bin");
    REQUIRE_FALSE(missing);
    CHECK(missing.error().code == ErrorCode::Io);
    CHECK(aurore::core::to_string(missing.error().code) == "io");
}

TEST_CASE("fnv1a64 and to_hex16 are stable and chain across chunks", "[core][hash]") {
    STATIC_REQUIRE(aurore::core::fnv1a64({}) == aurore::core::kFnv1a64Basis);
    CHECK(aurore::core::to_hex16(aurore::core::fnv1a64({})) == "cbf29ce484222325");
    // The published FNV-1a 64 test vector for "a".
    const std::vector<std::uint8_t> a = {'a'};
    CHECK(aurore::core::fnv1a64(a) == 0xaf63dc4c8601ec8cULL);
    const std::vector<std::uint8_t> whole = {1, 2, 3, 4, 5};
    const std::uint64_t chained = aurore::core::fnv1a64(
        std::span(whole).subspan(2), aurore::core::fnv1a64(std::span(whole).first(2)));
    CHECK(chained == aurore::core::fnv1a64(whole));
    CHECK(aurore::core::to_hex16(0x0123456789abcdefULL) == "0123456789abcdef");
}
