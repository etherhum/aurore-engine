#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)

#include <aurore/shader_system/hot_reload_watcher.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <fstream>
#include <thread>

#include "test_scratch.hpp"

using namespace aurore::shader_system;
using namespace std::chrono_literals;

namespace {

constexpr auto kFormat = aurore::rhi::ShaderFormat::Spirv;

// The watcher uses compile()'s shared temp directory. Only the source filename
// survives there, so it must also carry the process scratch root's unique ID.
struct WatchFiles {
    explicit WatchFiles(const char* name)
        : dir(aurore::test::process_scratch_root() / "hot_reload" / name),
          source(dir / (aurore::test::process_scratch_root().filename().string() + "_" + name +
                        ".slang")),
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

#endif // AURORE_SHADER_HOT_RELOAD_ENABLED
