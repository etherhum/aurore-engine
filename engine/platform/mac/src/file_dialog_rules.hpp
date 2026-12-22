#pragma once

// What the Mac file dialogs decide themselves, because AppKit has no wildcard filter and no
// default extension for a compound one ("scene.json"). Pure functions, private to the Mac
// backend and its tests.

#include <string>
#include <string_view>

namespace aurore::platform::mac {

// Whether a file name matches one of the ';'-separated patterns of a usable filter, ignoring
// case. As on Windows, "*.*" matches every name, even one without an extension.
[[nodiscard]] bool matches_filter(const std::string& patterns, const std::string& name);

// The name to save: `name`, with ".extension" added when it has no extension of its own.
// An empty name or extension changes nothing.
[[nodiscard]] std::string with_default_extension(std::string_view name, std::string_view extension);

} // namespace aurore::platform::mac
