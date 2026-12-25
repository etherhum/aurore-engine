#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "../editor/log_view.hpp"

using aurore::core::LogLine;
using aurore::editor::LogSeverity;
using aurore::editor::LogView;

namespace {

LogLine line(std::uint64_t sequence, std::string level, std::string category, std::string message) {
    return {.sequence = sequence,
            .level = std::move(level),
            .category = std::move(category),
            .message = std::move(message),
            .formatted = {}};
}

std::vector<std::uint64_t> shown(const LogView& view) {
    std::vector<std::uint64_t> sequences;
    sequences.reserve(view.shown());
    for (std::size_t i = 0; i < view.shown(); ++i) {
        sequences.push_back(view.line(i).sequence);
    }
    return sequences;
}

using Sequences = std::vector<std::uint64_t>;

} // namespace

TEST_CASE("The Log tab shows the lines of a severity that contain the search", "[editor][log]") {
    LogView view;
    CHECK(view.cursor() == 0);
    view.add({line(1, "debug", "Jobs", "started"), line(2, "info", "Editor", "Scene loaded"),
              line(3, "warning", "Assets", "No scene thumbnail"), line(4, "error", "RHI", "lost"),
              line(5, "critical", "RHI", "gone")});
    CHECK(view.cursor() == 5);
    CHECK(shown(view) == Sequences{1, 2, 3, 4, 5});

    view.set_filter(LogSeverity::Warning, "");
    CHECK(shown(view) == Sequences{3, 4, 5});
    view.set_filter(LogSeverity::Error, "");
    CHECK(shown(view) == Sequences{4, 5});
    view.set_filter(LogSeverity::Detail, "SCENE");
    CHECK(shown(view) == Sequences{2, 3});
    view.set_filter(LogSeverity::Detail, "rhi"); // the category too
    CHECK(shown(view) == Sequences{4, 5});

    view.add({line(6, "info", "RHI", "back")}); // the filter holds for what comes next
    CHECK(shown(view) == Sequences{4, 5, 6});
    CHECK(view.total() == 6);
}

TEST_CASE("The Log tab forgets the oldest lines and the cleared ones", "[editor][log]") {
    LogView view(3);
    view.add({line(1, "info", "A", "one"), line(2, "info", "A", "two")});
    view.add({line(3, "info", "A", "three"), line(4, "info", "A", "four")});
    CHECK(shown(view) == Sequences{2, 3, 4});

    view.clear();
    CHECK(view.shown() == 0);
    CHECK(view.total() == 0);
    CHECK(view.cursor() == 4); // they do not come back
    view.add({line(7, "info", "A", "seven")});
    CHECK(shown(view) == Sequences{7});
}
