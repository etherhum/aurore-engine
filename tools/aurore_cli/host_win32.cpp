#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <stdexcept>
#include <string_view>

#include "host.hpp"

namespace aurore::cli {
namespace {

// Arguments are passed directly to CreateProcessW, never interpreted by a shell.
std::wstring quoted(const std::string& argument) {
    const std::wstring text =
        std::filesystem::path(std::u8string(argument.begin(), argument.end())).native();
    if (text.empty() || text.contains(L'"')) {
        throw std::invalid_argument("invalid scenario path");
    }
    std::wstring result = L"\"";
    result.append(text);
    for (auto it = text.rbegin(); it != text.rend() && *it == L'\\'; ++it) {
        result += L'\\';
    }
    return result + L"\"";
}

} // namespace

std::filesystem::path editor_program() {
    namespace fs = std::filesystem;
    std::wstring module(32768, L'\0');
    const auto length =
        GetModuleFileNameW(nullptr, module.data(), static_cast<DWORD>(module.size()));
    if (length == 0 || length >= module.size()) {
        throw std::runtime_error("cannot locate aurore");
    }
    module.resize(length);
    const auto dir = fs::path(module).parent_path();
    auto editor = dir / "aurore_editor.exe";
    if (!fs::exists(editor)) {
        editor = dir.parent_path().parent_path() / "editor" / "aurore_editor.exe";
    }
    return editor;
}

std::uint32_t launch_editor(std::span<const std::string> args) {
    const auto editor = editor_program();
    std::wstring line = L"\"" + editor.native() + L"\"";
    for (const auto& argument : args) {
        line += L" " + quoted(argument);
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(editor.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &startup, &process)) {
        throw std::runtime_error("cannot launch aurore_editor: " + std::to_string(GetLastError()));
    }
    CloseHandle(process.hThread);
    DWORD code = 1;
    const bool finished = WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                          GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    if (!finished) {
        throw std::runtime_error("cannot read editor exit status");
    }
    return code;
}

GoldenSet golden_set() {
    return {};
}

bool binary_stdio() {
    return _setmode(_fileno(stdin), _O_BINARY) != -1 && _setmode(_fileno(stdout), _O_BINARY) != -1;
}

} // namespace aurore::cli
