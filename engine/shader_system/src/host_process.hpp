#pragma once

// Starting a tool of the host: host_process_win32.cpp and host_process_posix.cpp (0047:T006).

#include <filesystem>
#include <optional>
#include <span>
#include <stop_token>
#include <string>

namespace aurore::shader_system {

// Runs the program arguments[0] with the other arguments, all UTF-8, and waits for its end. No
// shell sees them, so spaces and quotes need no escaping. A program without a directory is looked
// up in PATH. Both of its output streams go to the file `log_path`.
//
// Returns the exit code, or nothing when `stop` ended the process early. Either way the process is
// gone on return. Throws std::runtime_error when it cannot start.
[[nodiscard]] std::optional<int> run_process(std::span<const std::string> arguments,
                                             const std::filesystem::path& log_path,
                                             const std::stop_token& stop);

#ifdef _WIN32
// The one string Windows starts a process with, quoted so that the C runtime and
// CommandLineToArgvW split it back into `arguments`.
[[nodiscard]] std::wstring command_line(std::span<const std::string> arguments);
#endif

} // namespace aurore::shader_system
