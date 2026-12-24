#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

// What the CLI needs from the operating system: host_win32.cpp and host_mac.cpp.
namespace aurore::cli {

// The editor beside this tool or in the same build folder.
[[nodiscard]] std::filesystem::path editor_program();

// Runs the editor with these UTF-8 arguments, without a shell, and waits for its
// exit code. Throws when it cannot start, an argument cannot be passed on, or a signal ended it.
[[nodiscard]] std::uint32_t launch_editor(std::span<const std::string> args);

// The reference images made on this host (ADR-0052 Decision 2). `golden update` writes them.
struct GoldenSet {
    std::filesystem::path folder; // in tests/golden; empty for the Windows set itself
    std::string not_exact;        // why this run cannot match them byte for byte, or empty
};
[[nodiscard]] GoldenSet golden_set();

// Keep the line endings of the standard streams as they are, for MCP.
[[nodiscard]] bool binary_stdio();

} // namespace aurore::cli
