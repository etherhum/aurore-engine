#include <aurore/ecs/name.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

using aurore::ecs::kMaxNameBytes;
using aurore::ecs::normalize_name;

namespace {
constexpr std::string_view kEAcute = "\xC3\xA9";           // U+00E9, 2 bytes
constexpr std::string_view kEuro = "\xE2\x82\xAC";         // U+20AC, 3 bytes
constexpr std::string_view kGrinning = "\xF0\x9F\x98\x80"; // U+1F600, 4 bytes
} // namespace

TEST_CASE("normalize_name keeps ordinary text, including interior spaces and non-ASCII", "[name]") {
    CHECK(normalize_name("Cube") == "Cube");
    CHECK(normalize_name("a  b c") == "a  b c");
    const std::string mixed = std::string("Caf") + std::string(kEAcute) + " " + std::string(kEuro);
    CHECK(normalize_name(mixed) == mixed);
}

TEST_CASE("normalize_name treats empty and whitespace-only input as unnamed", "[name]") {
    CHECK(normalize_name("").empty());
    CHECK(normalize_name("     ").empty());
    CHECK(normalize_name(" \t \n \r ").empty());
}

TEST_CASE("normalize_name drops control characters and trims surrounding spaces", "[name]") {
    CHECK(normalize_name("  Cube  ") == "Cube");
    CHECK(normalize_name(std::string_view("a\0b", 3)) == "ab");
    CHECK(normalize_name("a\tb\x7F\n") == "ab");
    CHECK(normalize_name(" \t Cube\n ") == "Cube");
}

TEST_CASE("normalize_name truncates at the 63-byte limit", "[name]") {
    static_assert(kMaxNameBytes == 63);
    CHECK(normalize_name(std::string(63, 'a')) == std::string(63, 'a'));
    CHECK(normalize_name(std::string(64, 'a')) == std::string(63, 'a'));
    CHECK(normalize_name(std::string(500, 'a')) == std::string(63, 'a'));
    // Leading spaces do not consume the budget.
    CHECK(normalize_name(std::string(10, ' ') + std::string(63, 'a')) == std::string(63, 'a'));
}

TEST_CASE("normalize_name never cuts inside a multi-byte code point", "[name]") {
    // 61 + 2 bytes = 63: fits exactly.
    const std::string fits = std::string(61, 'a') + std::string(kEAcute);
    CHECK(normalize_name(fits) == fits);
    // 62 + 2 bytes = 64: the whole code point is dropped, not split.
    CHECK(normalize_name(std::string(62, 'a') + std::string(kEAcute)) == std::string(62, 'a'));
    // 3- and 4-byte sequences straddling the limit.
    CHECK(normalize_name(std::string(61, 'a') + std::string(kEuro)) == std::string(61, 'a'));
    CHECK(normalize_name(std::string(60, 'a') + std::string(kGrinning)) == std::string(60, 'a'));
    CHECK(normalize_name(std::string(59, 'a') + std::string(kGrinning)) ==
          std::string(59, 'a') + std::string(kGrinning));
    // Once a code point does not fit, later shorter ones are not squeezed in.
    CHECK(normalize_name(std::string(62, 'a') + std::string(kEAcute) + "b") ==
          std::string(62, 'a'));
}

TEST_CASE("normalize_name re-trims spaces exposed by truncation", "[name]") {
    CHECK(normalize_name(std::string(62, 'a') + " b") == std::string(62, 'a'));
}

TEST_CASE("normalize_name rejects ill-formed UTF-8 as unnamed", "[name]") {
    CHECK(normalize_name("\xC3").empty()); // truncated sequence
    CHECK(normalize_name("a\xC3").empty());
    CHECK(normalize_name("\x80").empty());             // stray continuation
    CHECK(normalize_name("\xC0\xAF").empty());         // overlong '/'
    CHECK(normalize_name("\xE0\x80\xAF").empty());     // overlong 3-byte
    CHECK(normalize_name("\xED\xA0\x80").empty());     // surrogate U+D800
    CHECK(normalize_name("\xF4\x90\x80\x80").empty()); // above U+10FFFF
    CHECK(normalize_name("\xFF").empty());             // invalid lead byte
    CHECK(normalize_name("\xE2\x82").empty());         // truncated 3-byte
    // Ill-formed bytes past the truncation point still reject the whole name.
    CHECK(normalize_name(std::string(200, 'a') + "\xFF").empty());
}

TEST_CASE("normalize_name is idempotent", "[name]") {
    const std::array<std::string, 7> samples{
        "",
        "  x  ",
        std::string(100, 'q'),
        std::string(62, 'a') + " b",
        std::string(62, 'a') + std::string(kEAcute),
        " \t a\x7F b ",
        std::string("Caf") + std::string(kEAcute),
    };
    for (const std::string& sample : samples) {
        const std::string once = normalize_name(sample);
        CHECK(normalize_name(once) == once);
    }
}
