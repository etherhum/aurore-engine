#pragma once

// What the Mac file dialogs decide themselves, because AppKit has no wildcard filter and no
// default extension for a compound one ("scene.json"). Private to the Mac backend and its tests.

#include <aurore/platform/window.hpp>

#include <filesystem>
#include <string>
#include <string_view>

namespace aurore::platform::mac {

// Whether a file name matches one of the ';'-separated patterns of a usable filter, ignoring
// case. As on Windows, "*.*" matches every name, even one without an extension.
[[nodiscard]] bool matches_filter(const std::string& patterns, const std::string& name);

// The name to save: `name`, with ".extension" added when it has no extension of its own.
// An empty name or extension changes nothing.
[[nodiscard]] std::string with_default_extension(std::string_view name, std::string_view extension);

// `path` with each accent and its letter as one character, the form that keyboards and other
// systems give: a save panel separates them. Unchanged when only the separated form exists, on a
// volume that tells the two apart.
[[nodiscard]] std::filesystem::path composed_path(const std::filesystem::path& path);

// Asks whether to replace `file`, over `parent`; blocks like the dialogs themselves.
[[nodiscard]] bool confirm_replace(const Window& parent, const std::filesystem::path& file);

} // namespace aurore::platform::mac
