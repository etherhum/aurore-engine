#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)

#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/hot_reload_watcher.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "test_scratch.hpp"

#ifndef _WIN32
#include <cerrno>
#include <cstdlib>
#include <sys/wait.h>
#endif

using namespace aurore::shader_system;
using namespace std::chrono_literals;

namespace {

constexpr auto kFormat = aurore::rhi::ShaderFormat::Spirv;

// The watcher uses compile()'s shared temp directory. Only the source filename
// survives there, so it must also carry the process scratch root's unique ID.
struct WatchFiles {
    explicit WatchFiles(const char* name)
        : dir(aurore::test::process_scratch_root() / "hot_reload" /
              aurore::core::path_from_utf8(name)),
          source(dir / aurore::core::path_from_utf8(
                           aurore::core::to_utf8(aurore::test::process_scratch_root().filename()) +
                           "_" + name + ".slang")),
          output(std::filesystem::temp_directory_path() / source.filename()) {
        std::filesystem::create_directories(dir);
    }

    WatchFiles(const WatchFiles&) = delete;
    WatchFiles& operator=(const WatchFiles&) = delete;
    WatchFiles(WatchFiles&&) = delete;
    WatchFiles& operator=(WatchFiles&&) = delete;

    ~WatchFiles() {
        std::error_code ignored;
        const std::string code(code_file_extension(kFormat));
        for (const std::string& suffix :
             {std::string(".log"), code, std::string(".json"), std::string(".d")}) {
            std::filesystem::remove(std::filesystem::path(output) += suffix, ignored);
        }
    }

    std::filesystem::path dir;
    std::filesystem::path source;
    std::filesystem::path output;
};

void write_file(const std::filesystem::path& path, const std::string& content) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    REQUIRE(stream.is_open());
    stream << content;
}

constexpr const char* kValidSource =
    "[shader(\"compute\")]\n[numthreads(1,1,1)]\nvoid main(uint3 tid : SV_DispatchThreadID) {}\n";
// A second, still-valid variant (different, so its compiled SPIR-V
// differs from kValidSource's) - proves a real recompilation happened
// rather than a cached/stale result being reused.
constexpr const char* kValidSourceV2 =
    "[shader(\"compute\")]\n[numthreads(2,1,1)]\nvoid main(uint3 tid : SV_DispatchThreadID) {}\n";
constexpr const char* kInvalidSource = "this is not valid slang !!!\n";

// The same shader with another workgroup, so with other code.
std::string source_with_group(int size) {
    return "[shader(\"compute\")]\n[numthreads(" + std::to_string(size) +
           ",1,1)]\nvoid main(uint3 tid : SV_DispatchThreadID) {}\n";
}

WatchedShader compute_shader(const std::filesystem::path& source) {
    WatchedShader shader;
    shader.source_path = source;
    shader.stage = ShaderStage::Compute;
    return shader;
}

std::vector<std::uint8_t> code_of(const std::filesystem::path& source) {
    CompileRequest request;
    request.source_path = source;
    request.format = kFormat;
    request.stage = ShaderStage::Compute;
    request.intermediate_dir = aurore::test::process_scratch_root() / "hot_reload_reference";
    return compile(request).bytes;
}

// Polls `watcher` until `predicate` becomes true or the timeout elapses.
// Returns whether the predicate became true in time.
template <typename Predicate>
bool poll_until(HotReloadWatcher& watcher, Predicate predicate,
                std::chrono::milliseconds timeout = 5s) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        watcher.poll();
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(50ms);
    }
    return false;
}

} // namespace

TEST_CASE("HotReloadWatcher::watch compiles a shader immediately", "[shader_system][hot_reload]") {
    const WatchFiles files("watch_initial");
    const auto& source = files.source;
    write_file(source, kValidSource);

    HotReloadWatcher watcher(files.dir, kFormat,
                             [](const std::filesystem::path&, CompiledShader) {});

    WatchedShader shader;
    shader.source_path = source;
    shader.stage = ShaderStage::Compute;
    shader.entry_point = "main";

    const CompiledShader compiled = watcher.watch(shader);
    CHECK_FALSE(compiled.bytes.empty());
}

TEST_CASE("HotReloadWatcher recompiles and invokes the callback when the watched file changes",
          "[shader_system][hot_reload]") {
    const WatchFiles files("watch_reload");
    const auto& source = files.source;
    write_file(source, kValidSource);

    std::vector<std::uint8_t> reloaded_code;
    int reload_count = 0;

    HotReloadWatcher watcher(files.dir, kFormat,
                             [&](const std::filesystem::path& path, CompiledShader compiled) {
                                 CHECK(path == source);
                                 reloaded_code = compiled.bytes;
                                 ++reload_count;
                             });

    WatchedShader shader;
    shader.source_path = source;
    shader.stage = ShaderStage::Compute;
    shader.entry_point = "main";
    const CompiledShader initial = watcher.watch(shader);

    write_file(source, kValidSourceV2);

    const bool reloaded = poll_until(watcher, [&] { return reload_count > 0; });
    REQUIRE(reloaded);
    CHECK(reloaded_code != initial.bytes);
}

TEST_CASE("HotReloadWatcher does not invoke the callback when recompilation fails",
          "[shader_system][hot_reload]") {
    const WatchFiles files("watch_reload_failure");
    const auto& source = files.source;
    write_file(source, kValidSource);

    int reload_count = 0;
    HotReloadWatcher watcher(files.dir, kFormat,
                             [&](const std::filesystem::path&, CompiledShader) { ++reload_count; });

    WatchedShader shader;
    shader.source_path = source;
    shader.stage = ShaderStage::Compute;
    shader.entry_point = "main";
    static_cast<void>(watcher.watch(shader));

    write_file(source, kInvalidSource);
    // Give the watcher every opportunity to (wrongly) fire; it must not.
    for (int i = 0; i < 10; ++i) {
        watcher.poll();
        std::this_thread::sleep_for(50ms);
    }

    CHECK(reload_count == 0);
}

TEST_CASE("HotReloadWatcher keeps the last valid shader through a broken save",
          "[shader_system][hot_reload]") {
    const WatchFiles files("watch_recovery");
    write_file(files.source, kValidSource);
    std::vector<std::vector<std::uint8_t>> reloads;
    HotReloadWatcher watcher(files.dir, kFormat,
                             [&](const std::filesystem::path&, CompiledShader compiled) {
                                 reloads.push_back(compiled.bytes);
                             });
    const CompiledShader initial = watcher.watch(compute_shader(files.source));

    write_file(files.source, kInvalidSource);
    CHECK_FALSE(poll_until(watcher, [&] { return !reloads.empty(); }, 1s));
    write_file(files.source, kValidSourceV2);
    REQUIRE(poll_until(watcher, [&] { return !reloads.empty(); }));
    CHECK(reloads.back() == code_of(files.source));
    CHECK(reloads.back() != initial.bytes);
}

TEST_CASE("HotReloadWatcher sees a save that renames a new file over the source",
          "[shader_system][hot_reload]") {
    const WatchFiles files("renommé 木 a");
    write_file(files.source, kValidSource);
    std::vector<std::uint8_t> reloaded;
    HotReloadWatcher watcher(
        files.dir, kFormat,
        [&](const std::filesystem::path&, CompiledShader compiled) { reloaded = compiled.bytes; });
    static_cast<void>(watcher.watch(compute_shader(files.source)));

    // Repeated, because Windows refuses to replace a file that the watcher has open: the
    // temporary file already notifies it.
    for (int size = 3; size <= 10; ++size) {
        reloaded.clear();
        const std::filesystem::path edited = files.dir / "edited.tmp";
        write_file(edited, source_with_group(size));
        std::filesystem::rename(edited, files.source);
        REQUIRE(poll_until(watcher, [&] { return !reloaded.empty(); }));
        CHECK(reloaded == code_of(files.source));
    }
}

TEST_CASE("HotReloadWatcher ends on the last of many rapid saves", "[shader_system][hot_reload]") {
    const WatchFiles files("watch_rapid");
    write_file(files.source, kValidSource);
    std::vector<std::uint8_t> reloaded;
    HotReloadWatcher watcher(
        files.dir, kFormat,
        [&](const std::filesystem::path&, CompiledShader compiled) { reloaded = compiled.bytes; });
    static_cast<void>(watcher.watch(compute_shader(files.source)));

    for (int size = 2; size <= 40; ++size) {
        write_file(files.source, source_with_group(size));
        std::this_thread::sleep_for(5ms);
    }
    const std::vector<std::uint8_t> last = code_of(files.source);
    CHECK(poll_until(watcher, [&] { return reloaded == last; }, 20s));
}

TEST_CASE("HotReloadWatcher refuses a directory that does not exist",
          "[shader_system][hot_reload]") {
    const std::filesystem::path missing =
        aurore::test::process_scratch_root() / "no_such_directory";
    CHECK_THROWS_AS(
        HotReloadWatcher(missing, kFormat, [](const std::filesystem::path&, CompiledShader) {}),
        std::runtime_error);
}

#ifndef _WIN32
TEST_CASE("destroying HotReloadWatcher ends a running compiler", "[shader_system][hot_reload]") {
    const WatchFiles files("watch_shutdown");
    write_file(files.source, kValidSource);
    const std::filesystem::path slow_compiler = files.dir / "slow_compiler.sh";
    write_file(slow_compiler, "#!/bin/sh\nsleep 60\n");
    std::filesystem::permissions(slow_compiler, std::filesystem::perms::owner_all);

    // Whether this process has a child, running or not yet collected.
    const auto has_child = [] {
        siginfo_t ended{};
        return waitid(P_ALL, 0, &ended, WEXITED | WNOHANG | WNOWAIT) == 0 || errno != ECHILD;
    };
    std::chrono::steady_clock::time_point stopping;
    const char* previous = std::getenv("AURORE_SLANGC");
    const std::string compiler = previous != nullptr ? previous : "";
    {
        HotReloadWatcher watcher(files.dir, kFormat,
                                 [](const std::filesystem::path&, CompiledShader) {});
        static_cast<void>(watcher.watch(compute_shader(files.source)));
        CHECK_FALSE(has_child());
        setenv("AURORE_SLANGC", slow_compiler.c_str(), 1);
        write_file(files.source, kValidSourceV2);
        CHECK(poll_until(watcher, has_child));
        stopping = std::chrono::steady_clock::now();
    }
    CHECK(std::chrono::steady_clock::now() - stopping < 5s);
    CHECK_FALSE(has_child());
    if (previous != nullptr) {
        setenv("AURORE_SLANGC", compiler.c_str(), 1);
    } else {
        unsetenv("AURORE_SLANGC");
    }
}
#endif

#endif // AURORE_SHADER_HOT_RELOAD_ENABLED
