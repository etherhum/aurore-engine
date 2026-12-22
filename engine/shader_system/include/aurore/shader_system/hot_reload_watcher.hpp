#pragma once

// Debug-only (per R5/ADR-0007): this entire header is a no-op outside
// Debug builds. AURORE_SHADER_HOT_RELOAD_ENABLED is only defined by
// engine/shader_system/CMakeLists.txt when CMAKE_BUILD_TYPE == "Debug".
#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)

#include <aurore/shader_system/compiled_shader.hpp>
#include <aurore/shader_system/permutation.hpp>
#include <aurore/shader_system/shader_cache.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace aurore::shader_system {

// One shader entry point registered for hot reload.
struct WatchedShader {
    std::filesystem::path source_path;
    ShaderStage stage = ShaderStage::Vertex;
    std::string entry_point = "main";
    ShaderDefines defines;
};

// Watches a directory tree (`ReadDirectoryChangesW` on Windows, FSEvents
// on macOS, on a dedicated background thread) and recompiles registered
// WatchedShader source files when their content changes, however they were
// saved (in place or by a rename). Imported modules are not tracked;
// transitive depfile invalidation belongs to the build-time path.
//
// Recompilation happens on the background watcher thread. poll() drains
// completed reloads and invokes callbacks on its calling thread
// (typically the main/render thread, once per frame in a Debug run).
//
// On successful recompilation, the caller-supplied callback is invoked
// with the new CompiledShader. On failure (a slangc compile error), the
// error is logged (category "ShaderSystem") and the callback is *not*
// invoked - the render graph/sample keeps using whatever CompiledShader
// it already has, per R5's "never a crash, never a silently broken
// frame" requirement.
//
// The destructor ends a running compilation and joins the thread.
class HotReloadWatcher {
public:
    using ReloadCallback =
        std::function<void(const std::filesystem::path& source_path, CompiledShader compiled)>;

    // `directory` is watched recursively and recompiled to `format`, the
    // device's (DeviceCapabilities::shader_format). `callback` is invoked
    // from poll(), never from the background thread.
    HotReloadWatcher(std::filesystem::path directory, rhi::ShaderFormat format,
                     ReloadCallback callback);
    ~HotReloadWatcher();

    HotReloadWatcher(const HotReloadWatcher&) = delete;
    HotReloadWatcher& operator=(const HotReloadWatcher&) = delete;

    // Registers a shader entry point to recompile on change. Compiles it
    // once immediately (synchronously) so the caller has an initial
    // CompiledShader without needing a file change to occur first, and
    // seeds the cache with the result.
    [[nodiscard]] CompiledShader watch(WatchedShader shader);

    // Call once per frame. Drains completed reloads and invokes callbacks;
    // does not perform file I/O or compilation. The completed-results queue
    // is protected by a short-lived lock.
    void poll();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace aurore::shader_system

#endif // AURORE_SHADER_HOT_RELOAD_ENABLED
