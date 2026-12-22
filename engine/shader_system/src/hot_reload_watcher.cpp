#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/hot_reload_watcher.hpp>

#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)

#include <aurore/core/logging.hpp>
#include <aurore/shader_system/permutation.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <stop_token>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "directory_watcher.hpp"

namespace aurore::shader_system {

namespace {

constexpr const char* kLogCategory = "ShaderSystem";

// Not a cryptographic hash - just a cheap, deterministic way to tell
// "this file's content actually changed" apart from "the filesystem
// notified us again for the same content" (one save can notify more
// than once). Sufficient for this purpose;
// see ShaderCache/CacheKey (T007) for how it is used.
std::string hash_content(const std::string& content) {
    return std::to_string(std::hash<std::string>{}(content));
}

std::string read_file_text(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream.is_open()) {
        return {};
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

CompileRequest compile_request(const WatchedShader& shader, rhi::ShaderFormat format) {
    return {.source_path = shader.source_path,
            .format = format,
            .stage = shader.stage,
            .entry_point = shader.entry_point,
            .defines = shader.defines,
            .intermediate_dir = {}};
}

// The target format is part of the key: code of another format never hits.
CacheKey cache_key(const WatchedShader& shader, rhi::ShaderFormat format) {
    return {.source_path = core::to_utf8(shader.source_path),
            .defines_suffix = PermutationCombination{.defines = shader.defines}.suffix(),
            .content_hash = hash_content(read_file_text(shader.source_path)),
            .compiler_flags = std::string(rhi::shader_format_name(format))};
}

// A registered shader and the state of its file at the last compilation, successful or not.
struct WatchedFile {
    WatchedShader shader;
    std::filesystem::file_time_type saved;
    std::string content_hash;
};

} // namespace

struct HotReloadWatcher::Impl {
    rhi::ShaderFormat format;
    ReloadCallback callback;

    // Protects `watched` and `cache` together - both are touched from
    // the main thread (HotReloadWatcher::watch(), at setup time) and
    // from the background watch_loop() thread (see below).
    std::mutex state_mutex;
    std::vector<WatchedFile> watched;
    ShaderCache cache;

    // Completed reloads waiting to be applied by the next poll() call
    // (main/render thread). Populated by the background thread.
    std::mutex ready_mutex;
    std::vector<std::pair<std::filesystem::path, CompiledShader>> ready_reloads;

    DirectoryWatcher changes;
    std::jthread worker; // last: it uses the members above, and stops and joins before they go

    Impl(const std::filesystem::path& directory, rhi::ShaderFormat target, ReloadCallback cb)
        : format(target), callback(std::move(cb)), changes(directory),
          worker([this](const std::stop_token& stop) { watch_loop(stop); }) {}

    // Runs entirely on the dedicated background thread: detects
    // filesystem changes AND performs the actual recompilation
    // (compile(), which spawns a slangc subprocess and can take a
    // non-trivial amount of wall-clock time, especially on a failing
    // compile with a lot of diagnostic output).
    //
    // This is a deliberate design correction found during T016's
    // manual validation: an earlier version of this watcher performed
    // recompilation on whatever thread called poll() (typically the
    // main/render thread, once per frame), matching this feature's
    // original plan.md wording. Empirically, that stalled frame
    // presentation for however long slangc took to fail on a broken
    // shader, which is long enough to risk Windows' GPU driver Timeout
    // Detection and Recovery (TDR) kicking in and resetting the
    // device - observed as a subsequent, seemingly unrelated
    // VK_ERROR_OUT_OF_DEVICE_MEMORY a few seconds later, not a real
    // memory leak (confirmed absent once compilation moved off the
    // main thread). poll() now only drains already-completed results
    // (see ready_reloads) and invokes the caller's callback - fast,
    // no subprocess spawn, safe to call once per frame.
    void watch_loop(const std::stop_token& stop) {
        while (changes.wait(stop)) {
            for (const WatchedShader& shader : take_saved_shaders()) {
                // Outside of state_mutex - never blocking whatever thread
                // calls poll().
                try_recompile(shader, stop);
            }
        }
        if (!stop.stop_requested()) {
            AURORE_LOG_WARN(kLogCategory, "hot reload: the shader directory can no longer be "
                                          "watched");
        }
    }

    // The shaders whose file was saved since their last compilation. A broken file is
    // compiled, and its error logged, once per save.
    std::vector<WatchedShader> take_saved_shaders() {
        std::vector<WatchedShader> saved_shaders;
        const std::lock_guard<std::mutex> lock(state_mutex);
        for (WatchedFile& file : watched) {
            std::error_code missing;
            const auto saved = std::filesystem::last_write_time(file.shader.source_path, missing);
            if (missing) {
                continue; // between the two steps of a save by rename, or deleted
            }
            std::string content_hash = hash_content(read_file_text(file.shader.source_path));
            if (saved != file.saved || content_hash != file.content_hash) {
                file.saved = saved;
                file.content_hash = std::move(content_hash);
                saved_shaders.push_back(file.shader);
            }
        }
        return saved_shaders;
    }

    // On success, queues the result for poll() to pick up and invoke
    // the callback with. On failure, logs and does nothing further -
    // the previously cached/applied CompiledShader (if any) remains
    // whatever the caller already has.
    void try_recompile(const WatchedShader& shader, const std::stop_token& stop) {
        const CacheKey key = cache_key(shader, format);

        {
            std::lock_guard<std::mutex> lock(state_mutex);
            if (cache.find(key) != nullptr) {
                // Saved without a change, or back to the last valid
                // content - already applied, nothing to do.
                return;
            }
        }

        try {
            CompiledShader compiled = compile(compile_request(shader, format), stop);
            if (cache_key(shader, format).content_hash != key.content_hash) {
                return; // saved again meanwhile: which content was compiled is unknown, and
                        // the notification of that save compiles it again
            }
            {
                std::lock_guard<std::mutex> lock(state_mutex);
                cache.insert(key, compiled);
            }
            {
                std::lock_guard<std::mutex> lock(ready_mutex);
                ready_reloads.emplace_back(shader.source_path, std::move(compiled));
            }
        } catch (const std::exception& e) {
            if (stop.stop_requested()) {
                return;
            }
            AURORE_LOG_ERROR(kLogCategory, "hot reload: failed to recompile {}: {}",
                             core::to_utf8(shader.source_path), e.what());
        }
    }

    // Drains completed reloads and invokes the callback for each -
    // fast, no I/O or subprocess spawn, safe to call once per frame
    // from the main/render thread.
    void poll() {
        std::vector<std::pair<std::filesystem::path, CompiledShader>> ready;
        {
            std::lock_guard<std::mutex> lock(ready_mutex);
            ready.swap(ready_reloads);
        }
        for (auto& [path, compiled] : ready) {
            if (callback) {
                callback(path, std::move(compiled));
            }
        }
    }
};

HotReloadWatcher::HotReloadWatcher(std::filesystem::path directory, rhi::ShaderFormat format,
                                   ReloadCallback callback)
    : impl_(std::make_unique<Impl>(directory, format, std::move(callback))) {}

HotReloadWatcher::~HotReloadWatcher() = default;

CompiledShader HotReloadWatcher::watch(WatchedShader shader) {
    // Initial compile is not optional: if the shader does not even
    // compile once, there is nothing to hand back to the caller and no
    // sensible way to "keep the previous pipeline" (there isn't one
    // yet) - so this call intentionally propagates the exception. This
    // runs on whatever thread calls watch() (expected to be at sample
    // setup time, before the render loop/any frame is in flight - so,
    // unlike a mid-loop poll()-triggered recompile, there is no frame-
    // presentation-stall/TDR risk here).
    for (;;) {
        std::error_code missing; // compile() reports a missing file
        const auto saved = std::filesystem::last_write_time(shader.source_path, missing);
        const CacheKey key = cache_key(shader, impl_->format);
        CompiledShader compiled = compile(compile_request(shader, impl_->format));

        const std::lock_guard<std::mutex> lock(impl_->state_mutex);
        // Saved during the compilation: nobody was watching it yet.
        if (cache_key(shader, impl_->format).content_hash != key.content_hash) {
            continue;
        }
        impl_->cache.insert(key, compiled);
        impl_->watched.push_back(
            {.shader = std::move(shader), .saved = saved, .content_hash = key.content_hash});
        return compiled;
    }
}

void HotReloadWatcher::poll() {
    impl_->poll();
}

} // namespace aurore::shader_system

#endif // AURORE_SHADER_HOT_RELOAD_ENABLED
