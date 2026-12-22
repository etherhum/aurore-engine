// The UTF-8 path helpers and core::is_finite (ADR-0042 Decision 7, 0043:T006).

#include <aurore/core/math.hpp>
#include <aurore/core/utf8.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <limits>
#include <string>
#include <system_error>

using aurore::core::is_finite;
using aurore::core::path_from_utf8;
using aurore::core::to_generic_utf8;
using aurore::core::to_utf8;
using aurore::core::utf8_to_wide;
using aurore::core::wide_to_utf8;

namespace {

// "Assets/sc<U+00E8>ne-<U+754C>.json": outside cp1252 and outside every DBCS code page.
const std::string kUtf8 = "Assets/sc\xC3\xA8ne-\xE7\x95\x8C.json";
const std::wstring kWide = L"Assets/scène-界.json";

} // namespace

TEST_CASE("Paths and UTF-8 text round-trip without the code page", "[core][utf8]") {
    const std::filesystem::path path = path_from_utf8(kUtf8);
    CHECK(path.filename().wstring() == L"scène-界.json");
    CHECK(to_generic_utf8(path) == kUtf8);
    CHECK(to_utf8(path_from_utf8(to_utf8(path))) == to_utf8(path));
    CHECK(to_utf8(path.filename()) == "sc\xC3\xA8ne-\xE7\x95\x8C.json");
    CHECK(path_from_utf8("").empty());
    CHECK(to_utf8(std::filesystem::path{}).empty());
}

TEST_CASE("Wide and UTF-8 strings convert both ways", "[core][utf8]") {
    CHECK(utf8_to_wide(kUtf8) == kWide);
    CHECK(wide_to_utf8(kWide) == kUtf8);
    CHECK(utf8_to_wide("").empty());
    CHECK(wide_to_utf8(L"").empty());
    // A supplementary-plane character (U+1F600) is a surrogate pair in UTF-16 (Windows) and one
    // wchar_t in UTF-32 (macOS).
    const std::wstring supplementary = L"\U0001F600";
    CHECK(supplementary.size() == (sizeof(wchar_t) == 2 ? 2U : 1U));
    CHECK(utf8_to_wide("\xF0\x9F\x98\x80") == supplementary);
    CHECK(wide_to_utf8(supplementary) == "\xF0\x9F\x98\x80");
}

#ifdef _WIN32
TEST_CASE("Invalid text becomes U+FFFD for wide APIs and is refused as a path", "[core][utf8]") {
    CHECK(utf8_to_wide("a\xFFz") == std::wstring(L"a�z"));
    CHECK(wide_to_utf8(std::wstring(L"a\xD800z")) == "a\xEF\xBF\xBDz");
    CHECK_THROWS_AS(path_from_utf8("a\xFFz"), std::system_error);
}
#endif

TEST_CASE("is_finite rejects a NaN or an infinity in any component", "[core][math]") {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float inf = std::numeric_limits<float>::infinity();
    CHECK(is_finite(1.0F));
    CHECK_FALSE(is_finite(nan));
    CHECK_FALSE(is_finite(-inf));
    // A double is checked as a double: a finite value beyond FLT_MAX stays finite.
    CHECK(is_finite(1.0e300));
    CHECK_FALSE(is_finite(std::numeric_limits<double>::infinity()));

    CHECK(is_finite(glm::vec3(1.0F, 2.0F, 3.0F)));
    CHECK_FALSE(is_finite(glm::vec3(1.0F, nan, 3.0F)));
    CHECK_FALSE(is_finite(glm::vec4(1.0F, 2.0F, 3.0F, inf)));
    CHECK(is_finite(glm::quat(1.0F, 0.0F, 0.0F, 0.0F)));
    CHECK_FALSE(is_finite(glm::quat(1.0F, 0.0F, inf, 0.0F)));
    glm::mat4 matrix(1.0F);
    CHECK(is_finite(matrix));
    matrix[3][2] = nan;
    CHECK_FALSE(is_finite(matrix));
}
