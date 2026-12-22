// The process layer behind compile() (0047:T006): arguments, output, exit codes and cancellation.

#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "host_process.hpp"
#include "test_scratch.hpp"

#ifdef _WIN32
#include <windows.h>

#include <shellapi.h>
#else
#include <csignal>
#endif

using namespace aurore::shader_system;
using namespace std::chrono_literals;

namespace {

std::filesystem::path log_file(const char* name) {
    const std::filesystem::path dir =
        aurore::test::process_scratch_root() / aurore::core::path_from_utf8("journal été 木");
    std::filesystem::create_directories(dir);
    return dir / name;
}

std::string text_of(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}

// A script of the host's own shell.
std::vector<std::string> script(const char* posix, const char* windows) {
#ifdef _WIN32
    static_cast<void>(posix);
    return {"powershell.exe", "-NoProfile", "-Command", windows};
#else
    static_cast<void>(windows);
    return {"/bin/sh", "-c", posix};
#endif
}

} // namespace

TEST_CASE("a process receives its arguments unchanged", "[shader_system][host_process]") {
    const std::vector<std::string> arguments{"with space",
                                             "",
                                             "quote \" inside",
                                             R"(C:\dir with space\)",
                                             R"(back\\slash \" both)",
                                             "$HOME `id` *",
                                             "été 木",
                                             "-DKEY=a b"};
#ifdef _WIN32
    std::vector<std::string> all{"tool.exe"};
    all.insert(all.end(), arguments.begin(), arguments.end());
    int count = 0;
    wchar_t** split = CommandLineToArgvW(command_line(all).c_str(), &count);
    REQUIRE(split != nullptr);
    std::vector<std::string> received;
    for (int i = 1; i < count; ++i) {
        received.push_back(aurore::core::wide_to_utf8(split[i]));
    }
    LocalFree(static_cast<void*>(split));
    CHECK(received == arguments);
#else
    std::vector<std::string> command{"printf", "[%s]\n"}; // found in PATH
    command.insert(command.end(), arguments.begin(), arguments.end());
    std::string expected;
    for (const std::string& argument : arguments) {
        expected += "[" + argument + "]\n";
    }
    const std::filesystem::path log = log_file("arguments.log");
    CHECK(run_process(command, log, {}) == 0);
    CHECK(text_of(log) == expected);
#endif
}

TEST_CASE("a process gives its exit code and both output streams",
          "[shader_system][host_process]") {
    const std::filesystem::path log = log_file("streams.log");
    const auto command =
        script("echo out; echo err >&2; exit 3",
               "[Console]::Out.WriteLine('out'); [Console]::Error.WriteLine('err'); exit 3");
    CHECK(run_process(command, log, {}) == 3);
    CHECK(text_of(log).find("out") != std::string::npos);
    CHECK(text_of(log).find("err") != std::string::npos);
}

TEST_CASE("a program that does not exist is an error, not an exit code",
          "[shader_system][host_process]") {
    const std::vector<std::string> command{"aurore_no_such_program"};
    CHECK_THROWS_AS(run_process(command, log_file("missing.log"), {}), std::runtime_error);
}

TEST_CASE("a stop ends a running process", "[shader_system][host_process]") {
    const std::filesystem::path log = log_file("stopped.log");
    // The POSIX script starts a process of its own, which must end too.
    const auto command = script("sleep 60 & echo $!; wait",
                                "[Console]::Out.WriteLine('1'); Start-Sleep -Seconds 60");
    std::stop_source stop;
    const auto started = std::chrono::steady_clock::now();
    std::optional<int> result = 0;
    {
        const std::jthread runner([&] { result = run_process(command, log, stop.get_token()); });
        while (text_of(log).find('\n') == std::string::npos &&
               std::chrono::steady_clock::now() - started < 20s) {
            std::this_thread::sleep_for(10ms);
        }
        stop.request_stop();
    }
    CHECK_FALSE(result.has_value());
    CHECK(std::chrono::steady_clock::now() - started < 30s);
#ifndef _WIN32
    const int grandchild = std::stoi(text_of(log));
    bool gone = false;
    for (int i = 0; i < 200 && !gone; ++i) {
        gone = kill(grandchild, 0) != 0;
        std::this_thread::sleep_for(10ms);
    }
    CHECK(gone);
#endif
    // A stop that came first.
    CHECK_FALSE(run_process(command, log, stop.get_token()).has_value());
}
