#pragma once
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <span>
#include <string>

namespace aurore::cli {
[[nodiscard]] int golden(std::span<const std::string> args, std::ostream& out);

// Creates `golden-<stamp>` in a parent, or the next free number after it: runs started together
// share no folder.
[[nodiscard]] std::filesystem::path create_run_folder(const std::filesystem::path& parent,
                                                      std::int64_t stamp);
} // namespace aurore::cli
