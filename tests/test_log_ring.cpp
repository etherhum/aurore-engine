#include <aurore/core/log_ring.hpp>
#include <aurore/core/logging.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "project_test_support.hpp"

using aurore::core::Log;
using aurore::core::LogLine;
using aurore::core::LogRing;

namespace {

std::vector<std::uint64_t> sequences(const std::vector<LogLine>& lines) {
    std::vector<std::uint64_t> found;
    found.reserve(lines.size());
    for (const LogLine& line : lines) {
        found.push_back(line.sequence);
    }
    return found;
}

void push_lines(LogRing& ring, int count) {
    for (int i = 0; i < count; ++i) {
        static_cast<void>(ring.push("info", "Test", "line " + std::to_string(i), "formatted"));
    }
}

} // namespace

TEST_CASE("The log ring numbers lines from 1 and returns those after a sequence", "[core][log]") {
    LogRing ring(8);
    CHECK(ring.last_sequence() == 0);
    CHECK(ring.after(0).empty());

    CHECK(ring.push("warning", "Editor", "first", "[..] first") == 1);
    push_lines(ring, 4);
    CHECK(ring.last_sequence() == 5);

    const std::vector<LogLine> all = ring.after(0);
    CHECK(sequences(all) == std::vector<std::uint64_t>{1, 2, 3, 4, 5});
    CHECK(all[0].level == "warning");
    CHECK(all[0].category == "Editor");
    CHECK(all[0].message == "first");
    CHECK(all[0].formatted == "[..] first");
    CHECK(sequences(ring.after(3)) == std::vector<std::uint64_t>{4, 5});
    CHECK(ring.after(5).empty());
    CHECK(ring.after(99).empty());
}

TEST_CASE("The log ring drops its oldest lines and caps a reply", "[core][log]") {
    LogRing ring(4);
    push_lines(ring, 10);
    CHECK(ring.capacity() == 4);
    CHECK(ring.last_sequence() == 10);
    // Lines 1-6 are gone: a caller that saw line 2 gets 7-10 and can see the gap.
    CHECK(sequences(ring.after(2)) == std::vector<std::uint64_t>{7, 8, 9, 10});
    CHECK(sequences(ring.after(8)) == std::vector<std::uint64_t>{9, 10});
    // A capped reply keeps the oldest lines, so the caller continues from the last it got.
    CHECK(sequences(ring.after(0, 2)) == std::vector<std::uint64_t>{7, 8});
    CHECK(ring.after(0, 0).empty());
    CHECK(LogRing(0).capacity() == 1);
}

TEST_CASE("Every category's lines reach the ring with their level and category", "[core][log]") {
    const std::uint64_t before = Log::last_sequence();
    AURORE_LOG_INFO("RingTest", "hello {}", 42);
    AURORE_LOG_WARN("RingOther", "careful");

    const std::vector<LogLine> lines = Log::lines_after(before);
    REQUIRE(lines.size() >= 2);
    const LogLine& hello = lines[lines.size() - 2];
    const LogLine& careful = lines.back();
    CHECK(hello.sequence == before + lines.size() - 1);
    CHECK(hello.level == "info");
    CHECK(hello.category == "RingTest");
    CHECK(hello.message == "hello 42");
    CHECK(hello.formatted.ends_with("[info] [RingTest] hello 42"));
    CHECK(careful.level == "warning");
    CHECK(careful.category == "RingOther");
    CHECK(Log::last_sequence() == careful.sequence);
}

TEST_CASE("A log file receives every line after it is added, from every category", "[core][log]") {
    const aurore::test::TempDir dir("aurore_log_file_");
    const std::filesystem::path path = dir.root / "session.log";
    AURORE_LOG_INFO("FileTest", "before the file");
    Log::add_file_sink(path);
    AURORE_LOG_INFO("FileTest", "into the file");
    AURORE_LOG_ERROR("FileOther", "also into the file");
    Log::close_file_sinks();
    AURORE_LOG_INFO("FileTest", "after closing");

    std::ifstream input(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    CHECK_FALSE(text.contains("before the file"));
    CHECK(text.contains("[info] [FileTest] into the file"));
    CHECK(text.contains("[error] [FileOther] also into the file"));
    CHECK_FALSE(text.contains("after closing"));
}

TEST_CASE("A log file that cannot be opened is refused", "[core][log]") {
    const aurore::test::TempDir dir("aurore_log_file_");
    CHECK_THROWS_AS(Log::add_file_sink(dir.root / "missing" / "folder" / "x.log"),
                    std::runtime_error);
}
