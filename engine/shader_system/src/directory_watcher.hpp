#pragma once

// File notifications of the host: directory_watcher_win32.cpp (ReadDirectoryChangesW) and
// directory_watcher_mac.cpp (FSEvents) (0047:T006).

#include <filesystem>
#include <memory>
#include <stop_token>

namespace aurore::shader_system {

// Tells that something changed in a directory tree, not what: both systems may merge or drop
// single notifications under load, so the caller compares the files it cares about.
class DirectoryWatcher {
public:
    // Watches from now on. Throws std::runtime_error when `directory` cannot be watched.
    explicit DirectoryWatcher(const std::filesystem::path& directory);
    ~DirectoryWatcher();
    DirectoryWatcher(const DirectoryWatcher&) = delete;
    DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;

    // Blocks until a change that no earlier call reported, including one made between two calls.
    // Returns false after `stop`, or when the directory can no longer be watched. One thread waits.
    [[nodiscard]] bool wait(const std::stop_token& stop);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace aurore::shader_system
