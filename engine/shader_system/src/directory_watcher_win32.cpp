#include <windows.h>

#include <aurore/core/utf8.hpp>

#include <array>
#include <stdexcept>

#include "directory_watcher.hpp"

namespace aurore::shader_system {

struct DirectoryWatcher::Impl {
    HANDLE directory = INVALID_HANDLE_VALUE;
    HANDLE changed = nullptr;
    HANDLE stopped = nullptr;
    OVERLAPPED request{};
    bool pending = false;
    // The names are not read, so an overflow loses nothing: it still completes the request.
    std::array<DWORD, 1024> names{};

    explicit Impl(const std::filesystem::path& path)
        : directory(CreateFileW(path.c_str(), FILE_LIST_DIRECTORY,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                                nullptr)),
          changed(CreateEventW(nullptr, TRUE, FALSE, nullptr)),
          stopped(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
        if (directory != INVALID_HANDLE_VALUE && changed != nullptr && stopped != nullptr) {
            request_change();
        }
        if (!pending) {
            close();
            throw std::runtime_error("aurore::shader_system: cannot watch the directory " +
                                     core::to_utf8(path));
        }
    }

    ~Impl() {
        if (pending) {
            // The system writes to `request` and `names` until the cancellation completes.
            CancelIoEx(directory, &request);
            DWORD ignored = 0;
            GetOverlappedResult(directory, &request, &ignored, TRUE);
        }
        close();
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void close() const {
        for (const HANDLE handle : {changed, stopped}) {
            if (handle != nullptr) {
                CloseHandle(handle);
            }
        }
        if (directory != INVALID_HANDLE_VALUE) {
            CloseHandle(directory);
        }
    }

    // Between two requests the system keeps collecting changes for the handle.
    void request_change() {
        request = {};
        request.hEvent = changed;
        pending =
            ReadDirectoryChangesW(directory, names.data(), static_cast<DWORD>(sizeof(names)), TRUE,
                                  FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME,
                                  nullptr, &request, nullptr) != 0;
    }
};

DirectoryWatcher::DirectoryWatcher(const std::filesystem::path& directory)
    : impl_(std::make_unique<Impl>(directory)) {}

DirectoryWatcher::~DirectoryWatcher() = default;

bool DirectoryWatcher::wait(const std::stop_token& stop) {
    if (!impl_->pending) {
        return false;
    }
    const std::stop_callback wake(stop, [event = impl_->stopped] { SetEvent(event); });
    const std::array events{impl_->stopped, impl_->changed};
    if (WaitForMultipleObjects(static_cast<DWORD>(events.size()), events.data(), FALSE, INFINITE) !=
        WAIT_OBJECT_0 + 1) {
        return false;
    }
    DWORD ignored = 0;
    impl_->pending = false;
    if (!GetOverlappedResult(impl_->directory, &impl_->request, &ignored, FALSE)) {
        // Too many changes to name, or the thread that made the request ended: look at the files.
        const DWORD error = GetLastError();
        if (error != ERROR_NOTIFY_ENUM_DIR && error != ERROR_OPERATION_ABORTED) {
            return false;
        }
    }
    impl_->request_change();
    return true;
}

} // namespace aurore::shader_system
