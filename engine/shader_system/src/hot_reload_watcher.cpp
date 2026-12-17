#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/hot_reload_watcher.hpp>

#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)

#include <windows.h>

#include <aurore/core/logging.hpp>
#include <aurore/shader_system/permutation.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <sstream>
#include <thread>
#include <vector>

namespace aurore::shader_system {

namespace {

constexpr const char* kLogCategory = "ShaderSystem";

// Not a cryptographic hash - just a cheap, deterministic way to tell
// "this file's content actually changed" apart from "the filesystem
// notified us again for the same content" (ReadDirectoryChangesW can
// fire more than once per logical save). Sufficient for this purpose;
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

std::string defines_suffix(const std::vector<std::pair<std::string, std::string>>& defines) {
    PermutationCombination combination;
    combination.defines = defines;
    return combination.suffix();
}

// Fixed compiler configuration string, part of the cache key alongside
// content_hash - bumping this (e.g. changing the SPIR-V target profile)
// correctly invalidates every cached hot-reload entry.
constexpr const char* kCompilerFlags = "target=spirv;profile=spirv_1_6";

} // namespace

struct HotReloadWatcher::Impl {
    std::filesystem::path directory;
    ReloadCallback callback;

    // Protects `watched` and `cache` together - both are touched from
    // the main thread (HotReloadWatcher::watch(), at setup time) and
    // from the background watch_loop() thread (see below).
    std::mutex state_mutex;
    std::vector<WatchedShader> watched;
    ShaderCache cache;

    // Completed reloads waiting to be applied by the next poll() call
    // (main/render thread). Populated by the background thread.
    std::mutex ready_mutex;
    std::vector<std::pair<std::filesystem::path, CompiledShader>> ready_reloads;

    HANDLE directory_handle = INVALID_HANDLE_VALUE;
    std::thread worker;
    std::atomic<bool> stop_requested{false};

    Impl(std::filesystem::path dir, ReloadCallback cb)
        : directory(std::move(dir)), callback(std::move(cb)) {
        directory_handle = CreateFileW(directory.wstring().c_str(), FILE_LIST_DIRECTORY,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                       nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (directory_handle == INVALID_HANDLE_VALUE) {
            throw std::runtime_error(
                "aurore::shader_system: HotReloadWatcher failed to open directory " +
                core::to_utf8(directory));
        }
        worker = std::thread([this] { watch_loop(); });
    }

    ~Impl() {
        stop_requested.store(true);
        CancelIoEx(directory_handle, nullptr);
        if (worker.joinable()) {
            worker.join();
        }
        CloseHandle(directory_handle);
    }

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
    void watch_loop() {
        std::vector<std::byte> buffer(64 * 1024);

        while (!stop_requested.load()) {
            DWORD bytes_returned = 0;
            const BOOL ok = ReadDirectoryChangesW(
                directory_handle, buffer.data(), static_cast<DWORD>(buffer.size()), TRUE,
                FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME, &bytes_returned,
                nullptr, nullptr);
            if (!ok || stop_requested.load()) {
                // Either the handle was closed/cancelled (shutdown) or a
                // genuine error - either way, stop watching.
                return;
            }
            if (bytes_returned == 0) {
                continue;
            }

            std::vector<std::wstring> changed_names;
            std::size_t offset = 0;
            for (;;) {
                const auto* info =
                    reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(buffer.data() + offset);
                changed_names.emplace_back(info->FileName, info->FileNameLength / sizeof(WCHAR));
                if (info->NextEntryOffset == 0) {
                    break;
                }
                offset += info->NextEntryOffset;
            }

            process_changes(changed_names);
        }
    }

    void process_changes(const std::vector<std::wstring>& changed_names) {
        std::vector<std::filesystem::path> changed_paths;
        changed_paths.reserve(changed_names.size());
        std::error_code ignored;
        for (const std::wstring& name : changed_names) {
            std::filesystem::path candidate =
                std::filesystem::weakly_canonical(directory / name, ignored);
            changed_paths.push_back(ignored ? (directory / name) : candidate);
        }

        std::vector<WatchedShader> matched_shaders;
        {
            std::lock_guard<std::mutex> lock(state_mutex);
            for (const WatchedShader& shader : watched) {
                const std::filesystem::path canonical_source =
                    std::filesystem::weakly_canonical(shader.source_path, ignored);
                const bool matched =
                    std::ranges::any_of(changed_paths, [&](const std::filesystem::path& p) {
                        return p == canonical_source || p == shader.source_path;
                    });
                if (matched) {
                    matched_shaders.push_back(shader);
                }
            }
        }

        // Actual compilation (potentially slow) happens here, on this
        // background thread, outside of state_mutex - never blocking
        // whatever thread calls poll().
        for (const WatchedShader& shader : matched_shaders) {
            try_recompile(shader);
        }
    }

    // On success, queues the result for poll() to pick up and invoke
    // the callback with. On failure, logs and does nothing further -
    // the previously cached/applied CompiledShader (if any) remains
    // whatever the caller already has.
    void try_recompile(const WatchedShader& shader) {
        const std::string content = read_file_text(shader.source_path);
        const CacheKey key{
            .source_path = core::to_utf8(shader.source_path),
            .defines_suffix = defines_suffix(shader.defines),
            .content_hash = hash_content(content),
            .compiler_flags = kCompilerFlags,
        };

        {
            std::lock_guard<std::mutex> lock(state_mutex);
            if (cache.find(key) != nullptr) {
                // Unchanged content (e.g. a duplicate filesystem
                // notification for the same save) - already applied,
                // nothing to do.
                return;
            }
        }

        CompileRequest request;
        request.source_path = shader.source_path;
        request.stage = shader.stage;
        request.entry_point = shader.entry_point;
        request.defines = shader.defines;

        try {
            CompiledShader compiled = compile(request);
            {
                std::lock_guard<std::mutex> lock(state_mutex);
                cache.insert(key, compiled);
            }
            {
                std::lock_guard<std::mutex> lock(ready_mutex);
                ready_reloads.emplace_back(shader.source_path, std::move(compiled));
            }
        } catch (const std::exception& e) {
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

HotReloadWatcher::HotReloadWatcher(std::filesystem::path directory, ReloadCallback callback)
    : impl_(std::make_unique<Impl>(std::move(directory), std::move(callback))) {}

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
    CompileRequest request;
    request.source_path = shader.source_path;
    request.stage = shader.stage;
    request.entry_point = shader.entry_point;
    request.defines = shader.defines;

    CompiledShader compiled = compile(request);

    const std::string content = read_file_text(shader.source_path);
    const CacheKey key{
        .source_path = core::to_utf8(shader.source_path),
        .defines_suffix = defines_suffix(shader.defines),
        .content_hash = hash_content(content),
        .compiler_flags = kCompilerFlags,
    };

    {
        std::lock_guard<std::mutex> lock(impl_->state_mutex);
        impl_->cache.insert(key, compiled);
        impl_->watched.push_back(std::move(shader));
    }

    return compiled;
}

void HotReloadWatcher::poll() {
    impl_->poll();
}

} // namespace aurore::shader_system

#endif // AURORE_SHADER_HOT_RELOAD_ENABLED
