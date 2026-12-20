#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <chrono>
#include <fcntl.h>
#include <filesystem>
#include <io.h>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "cli.hpp"
#include "golden.hpp"
#include "mcp_stdio.hpp"
#include "mcp_tools.hpp"
#include "pipe_client.hpp"

namespace aurore::cli {
// Paths are passed directly to CreateProcessW, never interpreted by a shell.
std::wstring quoted_path(std::wstring_view path) {
    if (path.empty() || path.contains(L'"')) {
        throw std::invalid_argument("invalid scenario path");
    }
    std::wstring result = L"\"";
    result.append(path);
    for (auto it = path.rbegin(); it != path.rend() && *it == L'\\'; ++it) {
        result += L'\\';
    }
    return result + L"\"";
}

unsigned long launch_editor(const std::wstring& options) {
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
    std::wstring line = quoted_path(editor.native()) + L" " + options;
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
} // namespace aurore::cli
namespace {
using aurore::cli::quoted_path;
int scenario_run(int argc, wchar_t** argv, const std::vector<std::string>& arguments) {
    using Json = nlohmann::json;
    try {
        if (argc < 4 || arguments[1] != "run" || argc % 2 != 0) {
            throw std::invalid_argument("usage: aurore scenario run <file> [--out <dir>] "
                                        "[--project <dir>] [--scene <file>]");
        }
        std::wstring line = L"--scenario " + quoted_path(argv[3]);
        std::string out = arguments[2] + ".out";
        bool explicit_out = false;
        for (int i = 4; i < argc; i += 2) {
            const std::wstring_view flag = argv[i];
            if (flag == L"--out") {
                explicit_out = true;
                out = arguments[static_cast<std::size_t>(i)];
            } else if (flag != L"--project" && flag != L"--scene" && flag != L"--fixed-step" &&
                       flag != L"--render-size" && flag != L"--transient-memory" &&
                       flag != L"--async-compute") {
                throw std::invalid_argument("unknown scenario option");
            }
            line += L" ";
            line += flag;
            line += L" " + quoted_path(argv[i + 1]);
        }
        if (!explicit_out) {
            line += L" --out " + quoted_path(std::wstring(argv[3]) + L".out");
        }
        const auto code = aurore::cli::launch_editor(line);
        std::cout << Json{{"out", out}, {"exit_code", code}}.dump() << '\n';
        return code == 0 ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cout << Json{{"error", ex.what()}}.dump() << '\n';
        return 2;
    }
}

int bridge(std::optional<std::uint32_t> pid) {
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1) {
        return 3;
    }
    aurore::cli::McpTools tools;
    return aurore::cli::serve_mcp(
        std::cin, std::cout, [&](std::string_view method, const nlohmann::json& params) {
            // Release the editor's one pipe slot between calls, but keep the
            // session bound to the first editor even if another starts later.
            std::optional<aurore::cli::PipeClient> client;
            // Stdio requests are serialized. Stop issuing new frame probes
            // after this budget so a long wait cannot monopolize the session.
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
            return tools.handle(method, params,
                                [&](std::optional<std::uint32_t>, std::string_view request) {
                                    if (std::chrono::steady_clock::now() >= deadline) {
                                        throw std::runtime_error("MCP editor wait timed out");
                                    }
                                    if (!client) {
                                        pid = client.emplace(pid).pid();
                                    }
                                    return client->exchange(request);
                                });
        });
}
} // namespace

// Read the wide command line directly so paths and JSON survive a non-UTF-8
// Windows ANSI code page. The wire and redirected stdout are always UTF-8.
int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; ++i) {
        const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1, nullptr,
                                               0, nullptr, nullptr);
        std::string text(static_cast<std::size_t>(length), '\0');
        if (length <= 0 || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1,
                                                text.data(), length, nullptr, nullptr)) {
            std::cout
                << R"({"jsonrpc":"2.0","id":null,"error":{"code":-32602,"message":"Invalid Unicode argument"}})"
                << '\n';
            return 2;
        }
        text.pop_back();
        arguments.push_back(std::move(text));
    }
    if (!arguments.empty() && arguments.front() == "golden") {
        return aurore::cli::golden(arguments);
    }
    if (!arguments.empty() && arguments.front() == "scenario") {
        return scenario_run(argc, argv, arguments);
    }
    if (arguments.size() == 1 && arguments.front() == "mcp") {
        return bridge(std::nullopt);
    }
    if (arguments.size() == 3 && arguments.front() == "--pid" && arguments.back() == "mcp") {
        try {
            return bridge(aurore::cli::parse_pid(arguments[1]));
        } catch (const std::invalid_argument&) {
            // Use the ordinary CLI usage error below.
        }
    }
    std::optional<aurore::cli::PipeClient> client;
    return aurore::cli::run(
        arguments,
        [&client](std::optional<std::uint32_t> pid, std::string_view request) {
            if (!client) {
                client.emplace(pid);
            }
            return client->exchange(request);
        },
        std::cout);
}
