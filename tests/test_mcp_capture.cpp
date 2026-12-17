#ifdef _WIN32

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

#include "../tools/aurore_cli/mcp_capture.hpp"
#include "mcp_png.hpp"

namespace {

using aurore::cli::McpCapture;
namespace fs = std::filesystem;

fs::path capture_path(const McpCapture& capture) {
    const auto text = capture.path();
    return fs::path(std::u8string(text.begin(), text.end()));
}

void write_capture(const fs::path& path, std::string_view content) {
    std::ofstream out(path, std::ios::binary);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
    REQUIRE(out.good());
}

} // namespace

TEST_CASE("MCP image content comes from one owned PNG and preserves its bytes", "[editor][mcp]") {
    fs::path path;
    const McpCapture other;
    {
        const McpCapture capture;
        path = capture_path(capture);
        CHECK(path.is_absolute());
        CHECK(path.parent_path() != capture_path(other).parent_path());
        CHECK_FALSE(fs::exists(path));
        write_capture(path, mcp_test::kPngBytes);
        CHECK(capture.image() == nlohmann::json{{"type", "image"},
                                                {"mimeType", "image/png"},
                                                {"data", mcp_test::kPngBase64}});
    }
    CHECK_FALSE(fs::exists(path.parent_path()));
    CHECK(fs::is_directory(capture_path(other).parent_path()));
}

TEST_CASE("MCP rejects missing, truncated, oversized or linked captures", "[editor][mcp]") {
    const McpCapture capture;
    const auto path = capture_path(capture);
    CHECK_THROWS_AS(capture.image(), std::runtime_error);
    write_capture(path, mcp_test::kPngBytes.substr(0, 40));
    CHECK_THROWS_AS(capture.image(), std::runtime_error);
    std::string invalid(mcp_test::kPngBytes);
    invalid.front() = 'X';
    write_capture(path, invalid);
    CHECK_THROWS_AS(capture.image(), std::runtime_error);
    fs::resize_file(path, 32 * 1024 * 1024 + 1);
    CHECK_THROWS_AS(capture.image(), std::runtime_error);
    write_capture(path, mcp_test::kPngBytes);
    {
        const McpCapture linked;
        fs::create_hard_link(path, capture_path(linked));
        CHECK_THROWS_AS(linked.image(), std::runtime_error);
    }
    CHECK(capture.image().at("type") == "image");
}

#endif
