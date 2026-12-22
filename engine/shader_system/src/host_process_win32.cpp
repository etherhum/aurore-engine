#include <windows.h>

#include <aurore/core/utf8.hpp>

#include <cstddef>
#include <stdexcept>
#include <string_view>

#include "host_process.hpp"

namespace aurore::shader_system {

namespace {

constexpr UINT kStoppedExitCode = 1;

// Backslashes are literal, except before a quote: there they are doubled, and the quote escaped.
void append_quoted(std::wstring& line, std::wstring_view argument) {
    line += L'"';
    std::size_t backslashes = 0;
    for (const wchar_t c : argument) {
        if (c == L'\\') {
            ++backslashes;
            continue;
        }
        line.append(c == L'"' ? (backslashes * 2) + 1 : backslashes, L'\\');
        backslashes = 0;
        line += c;
    }
    line.append(backslashes * 2, L'\\');
    line += L'"';
}

} // namespace

std::wstring command_line(std::span<const std::string> arguments) {
    std::wstring line;
    for (const std::string& argument : arguments) {
        if (!line.empty()) {
            line += L' ';
        }
        append_quoted(line, core::utf8_to_wide(argument));
    }
    return line;
}

std::optional<int> run_process(std::span<const std::string> arguments,
                               const std::filesystem::path& log_path, const std::stop_token& stop) {
    SECURITY_ATTRIBUTES inheritable{};
    inheritable.nLength = sizeof(inheritable);
    inheritable.bInheritHandle = TRUE;

    // A file rather than a pipe: nothing has to drain it while the process runs.
    const HANDLE log_handle =
        CreateFileW(log_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inheritable, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log_handle == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("aurore::shader_system: failed to create the log file " +
                                 core::to_utf8(log_path));
    }

    STARTUPINFOW startup_info{};
    startup_info.cb = sizeof(startup_info);
    startup_info.dwFlags = STARTF_USESTDHANDLES;
    startup_info.hStdOutput = log_handle;
    startup_info.hStdError = log_handle;
    startup_info.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION process_info{};
    std::wstring line = command_line(arguments); // CreateProcessW may write into it
    const BOOL created =
        CreateProcessW(nullptr, line.data(), nullptr, nullptr,
                       /*bInheritHandles=*/TRUE, 0, nullptr, nullptr, &startup_info, &process_info);
    const DWORD error = created ? ERROR_SUCCESS : GetLastError();
    CloseHandle(log_handle);
    if (!created) {
        throw std::runtime_error("aurore::shader_system: failed to start " + arguments[0] +
                                 " (Windows error " + std::to_string(error) + ")");
    }
    CloseHandle(process_info.hThread);

    {
        // Runs at once when the stop came first. The handle outlives the callback.
        const std::stop_callback terminate(stop, [process = process_info.hProcess] {
            TerminateProcess(process, kStoppedExitCode);
        });
        WaitForSingleObject(process_info.hProcess, INFINITE);
    }

    DWORD exit_code = kStoppedExitCode;
    GetExitCodeProcess(process_info.hProcess, &exit_code);
    CloseHandle(process_info.hProcess);
    if (stop.stop_requested()) {
        return std::nullopt;
    }
    return static_cast<int>(exit_code);
}

} // namespace aurore::shader_system
