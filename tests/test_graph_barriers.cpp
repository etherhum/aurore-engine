// 0045:T005 (spec R3, ADR-0044 Decision 2): the render graph places every barrier of the renderer,
// the editor and the samples. This reads their sources for a barrier recorded by hand.
#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

namespace {

// "path:line" of each call of a CommandList barrier function under `directory`, comments left out.
std::vector<std::string> manual_barriers(const std::filesystem::path& directory,
                                         std::size_t& files) {
    static const std::regex kCall(
        R"((\.|->)\s*(transition_image|transition_swapchain_image|memory_barrier|barriers)\s*\()");
    std::vector<std::string> calls;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(directory)) {
        const std::filesystem::path& path = entry.path();
        if (path.extension() != ".cpp" && path.extension() != ".hpp") {
            continue;
        }
        ++files;
        std::ifstream source(path);
        REQUIRE(source);
        std::string line;
        for (std::size_t number = 1; std::getline(source, line); ++number) {
            if (std::regex_search(line.substr(0, line.find("//")), kCall)) {
                calls.push_back(std::format("{}:{}", path.generic_string(), number));
            }
        }
    }
    return calls;
}

} // namespace

TEST_CASE("the renderer, the editor and the samples record no barrier of their own",
          "[render_graph][scene_renderer]") {
    const std::filesystem::path root = AURORE_SOURCE_DIR;
    for (const char* directory : {"engine/scene_renderer", "editor", "samples"}) {
        CAPTURE(directory);
        std::size_t files = 0;
        for (const std::string& call : manual_barriers(root / directory, files)) {
            FAIL_CHECK(call);
        }
        CHECK(files > 0);
    }
}
