#pragma once

#include <aurore/platform/window.hpp>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::platform {

// One entry of a dialog's file-type drop-down. `name` is the label shown to
// the user ("glTF models"); `pattern` is a ';'-separated list of wildcard
// patterns ("*.glb;*.gltf"). Both are UTF-8.
struct FileFilter {
    std::string name;
    std::string pattern;
};

// Modal OS file dialogs (ADR-0019 section 4, ADR-0001 amendment). Both are
// parented to `parent` (the application window), block the calling thread
// until the user answers (the caller's frame loop pauses meanwhile) and must
// be called from the thread that owns the window.
//
// Result: the chosen file as an absolute path, or std::nullopt when the user
// cancelled or the dialog could not be shown (failures are logged under the
// "Platform" category; a cancel is not an error and logs nothing). A filter
// with an empty name or no usable pattern is ignored; with no usable filter
// the dialog lists every file. `initial_dir` is only used when it names an
// existing directory; otherwise the OS decides.
//
// The open dialog only accepts an existing file. The save dialog asks before
// overwriting and, when the user types a name without an extension, appends
// the first concrete extension of the first usable filter. On a Mac the save
// dialog has no drop-down: it shows existing files greyed out whatever the filter.
//
// Open/save dialogs cannot be exercised by CPU tests; their behavior is
// verified on the real OS surface (0020:T002a evidence). The helpers below
// hold the pure argument handling and are unit-tested.
[[nodiscard]] std::optional<std::filesystem::path>
open_file_dialog(const Window& parent, std::string_view title, std::span<const FileFilter> filters,
                 const std::filesystem::path& initial_dir);

[[nodiscard]] std::optional<std::filesystem::path>
save_file_dialog(const Window& parent, std::string_view title, std::span<const FileFilter> filters,
                 const std::filesystem::path& initial_dir, std::string_view default_name);

// --- Pure argument handling (platform independent, CPU-tested) ------------

// The filters a dialog actually shows: those with a non-empty name and at
// least one non-blank pattern. Each kept filter's pattern is normalized to
// "p1;p2" (tokens trimmed, empty tokens removed); order is preserved.
[[nodiscard]] std::vector<FileFilter> usable_filters(std::span<const FileFilter> filters);

// Extension (without dot, as written) the save dialog appends to a typed
// name without one: the first "*.ext" pattern of the first usable filter.
// Empty when that filter only has wildcard-extension patterns ("*.*", "*")
// or there is no usable filter.
[[nodiscard]] std::string default_extension(std::span<const FileFilter> filters);

// The file-name component of `name` (anything up to the last '/' or '\\' is
// dropped), so a suggested default name can never redirect the dialog to
// another folder. Empty input or a trailing separator yields an empty name.
[[nodiscard]] std::string leaf_file_name(std::string_view name);

} // namespace aurore::platform
