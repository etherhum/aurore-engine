#include <aurore/assets/asset_id.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <string>

#include "../editor/dock_settings.hpp"

using aurore::editor::dock_settings_are_fresh;

namespace {
struct ScopedIni {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("aurore_dock_settings_" + aurore::assets::AssetId::generate().to_string() + ".ini");

    ScopedIni() = default;
    ~ScopedIni() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    ScopedIni(const ScopedIni&) = delete;
    ScopedIni& operator=(const ScopedIni&) = delete;
    ScopedIni(ScopedIni&&) = delete;
    ScopedIni& operator=(ScopedIni&&) = delete;

    void write(const std::string& text) const {
        std::ofstream output(path, std::ios::binary);
        output << text;
    }
};
} // namespace

TEST_CASE("A missing, empty or whitespace-only settings file is a fresh layout state",
          "[editor][dock_settings]") {
    ScopedIni ini;

    SECTION("missing file") {
        CHECK(dock_settings_are_fresh(ini.path));
    }
    SECTION("empty file") {
        ini.write("");
        CHECK(dock_settings_are_fresh(ini.path));
    }
    SECTION("whitespace only") {
        ini.write(" \r\n\t\n  ");
        CHECK(dock_settings_are_fresh(ini.path));
    }
}

TEST_CASE("Any saved content is an existing layout that must not be replaced",
          "[editor][dock_settings]") {
    ScopedIni ini;

    SECTION("saved docking layout") {
        ini.write("[Window][Viewport]\nPos=0,0\nSize=800,600\n\n[Docking][Data]\nDockSpace "
                  "ID=0x08BD597D\n");
        CHECK_FALSE(dock_settings_are_fresh(ini.path));
    }
    SECTION("floating-only layout from an older editor build") {
        ini.write("[Window][Hierarchy]\nPos=60,60\nSize=115,126\n");
        CHECK_FALSE(dock_settings_are_fresh(ini.path));
    }
    SECTION("a single stray byte after leading whitespace, even past the first read chunk") {
        ini.write(std::string(4096, '\n') + "x");
        CHECK_FALSE(dock_settings_are_fresh(ini.path));
    }
}

TEST_CASE("An unreadable or unexpected settings path is treated as existing, never fresh",
          "[editor][dock_settings]") {
    ScopedIni ini;

    SECTION("a directory where the file should be") {
        std::filesystem::create_directory(ini.path);
        CHECK_FALSE(dock_settings_are_fresh(ini.path));
    }
    SECTION("no configured settings path") {
        CHECK_FALSE(dock_settings_are_fresh(std::filesystem::path{}));
    }
}
