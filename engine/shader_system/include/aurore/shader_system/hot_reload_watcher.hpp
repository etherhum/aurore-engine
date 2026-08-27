#pragma once

// Debug-only (per R5/ADR-0007): this entire header is a no-op outside
// Debug builds. AURORE_SHADER_HOT_RELOAD_ENABLED is only defined by
// engine/shader_system/CMakeLists.txt when CMAKE_BUILD_TYPE == "Debug",
// mirroring engine/core's AURORE_TRACKED_ALLOCATOR_ENABLED pattern.
#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)

#include <aurore/shader_system/compiled_shader.hpp>
#include <aurore/shader_system/shader_cache.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace aurore::shader_system {

// One shader entry point registered for hot reload.
struct WatchedShader {
    std::filesystem::path source_path;
    ShaderStage stage = ShaderStage::Vertex;
    std::string entry_point = "main";
    std::vector<std::pair<std::string, std::string>> defines;
};

// Watches a directory tree (Win32 `ReadDirectoryChangesW`, on a
// dedicated background thread) for changes to `.slang` files, and
// recompiles any registered WatchedShader whose source file changed
// (directly, or transitively via an imported module it depends on -
// see plan.md's depfile-based invalidation note; T008's watcher itself
// only reacts to changes under the watched directory, matching the
// scope needed for Aurore's small, flat shader set today).
//
// Recompilation happens synchronously on the thread that calls poll()
// (typically the main/render thread, once per frame in a Debug run),
// never on the background watcher thread - the watcher thread only
// detects changes and hands them to poll().
//
// On successful recompilation, the caller-supplied callback is invoked
// with the new CompiledShader. On failure (a slangc compile error), the
// error is logged (category "ShaderSystem") and the callback is *not*
// invoked - the render graph/sample keeps using whatever CompiledShader
// it already has, per R5's "never a crash, never a silently broken
// frame" requirement.
class HotReloadWatcher {
public:
    using ReloadCallback =
        std::function<void(const std::filesystem::path& source_path, CompiledShader compiled)>;

    // `directory` is watched recursively. `callback` is invoked from
    // poll(), never from the background thread.
    HotReloadWatcher(std::filesystem::path directory, ReloadCallback callback);
    ~HotReloadWatcher();

    HotReloadWatcher(const HotReloadWatcher&) = delete;
    HotReloadWatcher& operator=(const HotReloadWatcher&) = delete;

    // Registers a shader entry point to recompile on change. Compiles it
    // once immediately (synchronously) so the caller has an initial
    // CompiledShader without needing a file change to occur first, and
    // seeds the cache with the result.
    [[nodiscard]] CompiledShader watch(WatchedShader shader);

    // Call once per frame. Drains any filesystem changes detected since
    // the last call and recompiles affected watched shaders. Never
    // blocks on the background thread (only a short-lived, already-
    // populated queue is drained).
    void poll();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace aurore::shader_system

#endif // AURORE_SHADER_HOT_RELOAD_ENABLED
