// 0051:T003 (spec R11, ADR-0054): the panels draw with the editor's own widgets. Only the sources
// of the kit, the UI renderer and the platform bridges name ImGui or ImGuizmo.
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

namespace {

// ImGui by an include, a function or a type, comments left out. ImGuiPlatform is our bridge, and
// kit/backend.hpp and ui/shape.hpp show ImGui to the kit's sources.
bool names_imgui(const std::string& line) {
    static const std::regex kName(
        R"(#\s*include\s*[<"].*(imgui(_\w+)?|ImGuizmo|kit/backend|ui/shape|draw_translation)\.h(pp)?[>"])"
        R"(|\bImGui::|\bImGuizmo::|\bImGui(?!Platform\b)[A-Z]\w*|\bImVec[24]\b|\bIm(U32|Wchar|Color|Rect)\b)"
        R"(|\bIm(Draw|Font|Texture)\w*|\bIM_\w+|\bIMGUI_\w+)");
    const std::string code = line.substr(0, line.find("//"));
    // "imgui_platform.hpp" is the bridge's own header.
    return code.find("imgui_platform.hpp") == std::string::npos && std::regex_search(code, kName);
}

bool may_name_imgui(const std::filesystem::path& file) {
    const std::string directory = file.parent_path().filename().string();
    const std::string name = file.filename().string();
    if (directory == "kit") {
        return file.extension() == ".cpp" || name == "backend.hpp";
    }
    return directory == "ui" || name.starts_with("imgui_platform");
}

} // namespace

TEST_CASE("only the kit, the UI renderer and the platform bridges name ImGui", "[editor][ui]") {
    std::size_t checked = 0;
    std::size_t kit_headers = 0;
    const std::filesystem::path root = std::filesystem::path(AURORE_SOURCE_DIR) / "editor";
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        const std::filesystem::path& path = entry.path();
        if ((path.extension() != ".cpp" && path.extension() != ".hpp") || may_name_imgui(path)) {
            continue;
        }
        ++checked;
        kit_headers += path.parent_path().filename() == "kit" ? 1U : 0U;
        std::ifstream source(path);
        REQUIRE(source);
        std::string line;
        for (std::size_t number = 1; std::getline(source, line); ++number) {
            if (names_imgui(line)) {
                FAIL_CHECK(std::format("{}:{}: {}", path.generic_string(), number, line));
            }
        }
    }
    CHECK(checked > 50);
    CHECK(kit_headers > 5);
}

TEST_CASE("the check for ImGui sees includes, functions and types", "[editor][ui]") {
    for (const char* line :
         {"#include <imgui.h>", "#include <imgui_internal.h>", "#include <ImGuizmo.h>",
          "#include \"kit/backend.hpp\"", "#include \"ui/shape.hpp\"", "    ImGui::Text(\"a\");",
          "if (ImGuizmo::IsUsing()) {", "ImGuiIO& io = value;", "ImVec2 size;", "ImU32 color = 0;",
          "ImDrawList* list;", "IM_COL32(1, 2, 3, 4)", "ImTextureID id;"}) {
        CAPTURE(line);
        CHECK(names_imgui(line));
    }
    for (const char* line :
         {"#include \"imgui_platform.hpp\"", "std::unique_ptr<ImGuiPlatform> platform;",
          "kit::text(\"a\"); // as ImGui::Text", "ImportResult result;", "Image image;",
          "constexpr const char* kLayoutFile = \"imgui.ini\";"}) {
        CAPTURE(line);
        CHECK_FALSE(names_imgui(line));
    }
}
