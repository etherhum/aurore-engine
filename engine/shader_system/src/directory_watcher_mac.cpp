#include <aurore/core/utf8.hpp>

#include <CoreServices/CoreServices.h>
#include <array>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <system_error>

#include "directory_watcher.hpp"

namespace aurore::shader_system {

struct DirectoryWatcher::Impl {
    static constexpr CFTimeInterval kLatencySeconds = 0.02; // merges the steps of one save

    std::mutex mutex;
    std::condition_variable_any wake;
    bool changed = false;
    FSEventStreamRef stream = nullptr;
    dispatch_queue_t queue = nullptr;

    explicit Impl(const std::filesystem::path& path) {
        // FSEvents accepts a directory that does not exist.
        std::error_code ignored;
        if (std::filesystem::is_directory(path, ignored)) {
            start(path);
        }
        if (stream == nullptr) {
            throw std::runtime_error("aurore::shader_system: cannot watch the directory " +
                                     core::to_utf8(path));
        }
    }

    ~Impl() {
        FSEventStreamStop(stream);
        release();
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void start(const std::filesystem::path& path) {
        const CFStringRef name =
            CFStringCreateWithFileSystemRepresentation(kCFAllocatorDefault, path.c_str());
        if (name == nullptr) {
            return;
        }
        std::array<const void*, 1> names{name};
        const CFArrayRef paths =
            CFArrayCreate(kCFAllocatorDefault, names.data(), names.size(), &kCFTypeArrayCallBacks);
        CFRelease(name);
        FSEventStreamContext context{};
        context.info = this;
        stream = FSEventStreamCreate(kCFAllocatorDefault, &Impl::on_change, &context, paths,
                                     kFSEventStreamEventIdSinceNow, kLatencySeconds,
                                     kFSEventStreamCreateFlagNoDefer);
        CFRelease(paths);
        if (stream == nullptr) {
            return;
        }
        queue = dispatch_queue_create("aurore.directory_watcher", DISPATCH_QUEUE_SERIAL);
        FSEventStreamSetDispatchQueue(stream, queue);
        if (!FSEventStreamStart(stream)) {
            release();
        }
    }

    void release() {
        FSEventStreamInvalidate(stream);
        FSEventStreamRelease(stream);
        stream = nullptr;
        // A callback may still run: the queue is serial, so this waits for it.
        dispatch_sync_f(queue, nullptr, [](void*) {});
        dispatch_release(queue);
        queue = nullptr;
    }

    static void on_change(ConstFSEventStreamRef /*stream*/, void* info, std::size_t /*count*/,
                          void* /*paths*/, const FSEventStreamEventFlags* /*flags*/,
                          const FSEventStreamEventId* /*ids*/) {
        auto& self = *static_cast<Impl*>(info);
        {
            const std::lock_guard lock(self.mutex);
            self.changed = true;
        }
        self.wake.notify_one();
    }
};

DirectoryWatcher::DirectoryWatcher(const std::filesystem::path& directory)
    : impl_(std::make_unique<Impl>(directory)) {}

DirectoryWatcher::~DirectoryWatcher() = default;

bool DirectoryWatcher::wait(const std::stop_token& stop) {
    std::unique_lock lock(impl_->mutex);
    if (!impl_->wake.wait(lock, stop, [this] { return impl_->changed; })) {
        return false;
    }
    impl_->changed = false;
    return !stop.stop_requested();
}

} // namespace aurore::shader_system
