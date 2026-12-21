// The C++23 library operations the engine uses (0047 build.md), run on the installed libc++.
// Floating-point from_chars is the newest: libc++ marks it available from macOS 26.

#include <atomic>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>

#include "probe.hpp"

namespace probe {
namespace {

template <typename T> std::expected<T, std::errc> parse(std::string_view text) {
    T value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::unexpected(error == std::errc{} ? std::errc::invalid_argument : error);
    }
    return value;
}

void check_expected() {
    const auto half = [](float value) -> std::expected<float, std::errc> { return value / 2.0F; };
    require(parse<float>("0.015625").and_then(half) == 0.0078125F, "float from_chars, and_then");
    require(parse<double>("-1.5e3").transform([](double v) { return v * 2.0; }) == -3000.0,
            "double from_chars, transform");
    const auto failed =
        parse<float>("1.5x").transform_error([](std::errc e) { return std::make_error_code(e); });
    require(!failed && failed.error() == std::errc::invalid_argument, "transform_error");
    require(parse<float>("1e999").error() == std::errc::result_out_of_range, "float range");
    require(parse<int>("no").or_else([](std::errc) { return parse<int>("7"); }) == 7, "or_else");

    std::uint64_t guid = 0;
    constexpr std::string_view kHex = "00ff12ab34cd56ef";
    require(std::from_chars(kHex.data(), kHex.data() + kHex.size(), guid, 16).ec == std::errc{} &&
                guid == 0x00ff12ab34cd56efULL,
            "hexadecimal from_chars");
}

void check_format() {
    require(std::format("{:016x} {:.3f} {:>4}", 0xabcULL, 2.5, "ok") ==
                "0000000000000abc 2.500   ok",
            "std::format");
    require(std::bit_cast<std::uint32_t>(1.0F) == 0x3f800000U, "std::bit_cast");
}

void check_thread() {
    std::atomic<int> turns = 0;
    std::atomic<bool> stopped = false;
    {
        const std::jthread worker([&](const std::stop_token& stop) {
            while (!stop.stop_requested()) {
                ++turns;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            stopped = true;
        });
        while (turns < 3) {
            std::this_thread::yield();
        }
    } // Requests the stop and joins.
    require(stopped, "std::jthread stops and joins");
}

void check_paths() {
    namespace fs = std::filesystem;
    // A space and characters outside ASCII, as in a user's folder.
    const fs::path directory =
        fs::temp_directory_path() / std::format("aurore probe {}", ::getpid()) / u8"été 雪";
    fs::create_directories(directory);
    const fs::path temporary = directory / "scene.tmp";
    const fs::path target = directory / "scene.json";
    std::ofstream(target) << "old";
    std::ofstream(temporary) << "new";
    fs::rename(temporary, target); // The atomic replacement engine/core/src/fs.cpp relies on.
    std::string text;
    std::ifstream(target) >> text;
    const bool replaced = text == "new" && !fs::exists(temporary);
    fs::remove_all(directory.parent_path());
    require(replaced, "UTF-8 path and atomic replacement");
}

} // namespace

void language() {
    check_expected();
    check_format();
    check_thread();
    check_paths();
}

} // namespace probe
