#pragma once

// Where text meets a path (ADR-0042 Decision 7, CORE-14): paths become and come from UTF-8 only
// through these helpers. path::string() converts through the Windows code page and throws, or
// loses characters, for a name outside it (KI-0023); a check rejects it in engine/.

#include <filesystem>
#include <string>
#include <string_view>

namespace aurore::core {

// Text becomes a path the same way: `directory / path_from_utf8(name)`, never `directory / name`
// with a std::string, which the MSVC library decodes through the code page too.
//
// The UTF-8 form of `path` (for logs, messages, JSON and C libraries that take UTF-8). Throws
// std::system_error for a name that is not valid UTF-16 (an unpaired surrogate, which NTFS allows).
[[nodiscard]] std::string to_utf8(const std::filesystem::path& path);
// The generic form ('/' separators) in UTF-8, for stable, platform-neutral text such as a
// project-relative asset path.
[[nodiscard]] std::string to_generic_utf8(const std::filesystem::path& path);
// The path that UTF-8 `text` names. Throws std::system_error when `text` is not valid UTF-8.
[[nodiscard]] std::filesystem::path path_from_utf8(std::string_view text);

// UTF-8 to UTF-16 and back, for wide Windows APIs (titles, dialog filters, command lines). On
// Windows invalid input becomes U+FFFD instead of failing; elsewhere they go through
// std::filesystem::path and throw like the path helpers.
[[nodiscard]] std::wstring utf8_to_wide(std::string_view text);
[[nodiscard]] std::string wide_to_utf8(std::wstring_view text);

} // namespace aurore::core
