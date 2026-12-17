#pragma once

// Helpers shared by the editor operations that copy files into the open project (File > Import
// Mesh... and the material texture slots): the inside-Assets test and a ledger that puts the
// project back exactly as it was when a copy fails midway.

#include <aurore/core/utf8.hpp>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "menu_bar.hpp"

namespace aurore::editor {

// `path` lies under `directory` (both compared in canonical form, so spelling, case and `..` do
// not matter; neither has to exist for the comparison, as in AssetManager's project imports).
[[nodiscard]] inline bool is_inside(const std::filesystem::path& directory,
                                    const std::filesystem::path& path) {
    std::error_code ec;
    const std::filesystem::path relative =
        std::filesystem::weakly_canonical(path, ec).lexically_relative(
            std::filesystem::weakly_canonical(directory, ec));
    return !relative.empty() && *relative.begin() != "..";
}

// What a copy created, so a failure can put the project back exactly as it was.
class CopyLedger {
public:
    // Creates `directory`, remembering the topmost folder that did not exist before.
    void make_directories(const std::filesystem::path& directory) {
        std::error_code ec;
        std::filesystem::path top;
        for (std::filesystem::path p = directory; !p.empty() && !std::filesystem::exists(p, ec);
             p = p.parent_path()) {
            top = p;
        }
        // Recorded before the call: a failure midway still leaves the folders it did create.
        if (!top.empty()) {
            new_roots_.push_back(top);
        }
        std::filesystem::create_directories(directory, ec);
        if (ec) {
            throw std::runtime_error("cannot create " + core::to_utf8(directory) + ": " +
                                     ec.message());
        }
    }
    void copy_file(const std::filesystem::path& from, const std::filesystem::path& to) {
        std::error_code ec;
        // Recorded before the copy: a failure partway leaves a partial file. The destination was
        // checked absent, so removing it on rollback never touches anything that was not ours.
        files_.push_back(to);
        if (!std::filesystem::copy_file(from, to, std::filesystem::copy_options::none, ec)) {
            throw std::runtime_error("cannot copy " + core::to_utf8(from) + " to " +
                                     core::to_utf8(to) +
                                     (ec ? ": " + ec.message() : ": the destination exists"));
        }
    }
    // Removes everything this ledger created. Best effort, never throws.
    void rollback() noexcept {
        std::error_code ec;
        for (const std::filesystem::path& file : files_) {
            std::filesystem::remove(file, ec);
        }
        for (const std::filesystem::path& root : new_roots_) {
            std::filesystem::remove_all(root, ec);
        }
        release();
    }
    // The copy is final (the asset is now loaded from it).
    void release() noexcept {
        files_.clear();
        new_roots_.clear();
    }

private:
    std::vector<std::filesystem::path> files_;
    std::vector<std::filesystem::path> new_roots_; // did not exist before, so wholly ours
};

} // namespace aurore::editor
