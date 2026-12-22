#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

// What the CLI needs from the operating system: host_win32.cpp and host_mac.cpp.
namespace aurore::cli {

// The editor beside this tool. Throws std::runtime_error where no editor exists:
// on macOS until the Metal backend (M47-M49).
[[nodiscard]] std::filesystem::path editor_program();

// Runs the editor with these UTF-8 arguments, without a shell, and waits for its
// exit code. Throws when it cannot start or an argument cannot be passed on.
[[nodiscard]] std::uint32_t launch_editor(std::span<const std::string> args);

// Keep the line endings of the standard streams as they are, for MCP.
[[nodiscard]] bool binary_stdio();

} // namespace aurore::cli
