#include <aurore/shader_system/shader_compiler.hpp>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>

// Windows-only implementation (see shader_compiler.hpp) - uses the Win32
// process API directly to synchronously spawn slangc and capture its
// combined stdout/stderr via a redirected log file (simpler and just as
// robust as pipes for a short-lived, non-interactive child process, and
// avoids pipe-buffer-full deadlocks entirely).
#include <windows.h>

namespace aurore::shader_system {

namespace {

std::filesystem::path locate_slangc() {
    char* vulkan_sdk = nullptr;
    std::size_t vulkan_sdk_len = 0;
    if (_dupenv_s(&vulkan_sdk, &vulkan_sdk_len, "VULKAN_SDK") == 0 && vulkan_sdk != nullptr) {
        const std::filesystem::path candidate =
            std::filesystem::path(vulkan_sdk) / "Bin" / "slangc.exe";
        free(vulkan_sdk);
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    // Fall back to letting CreateProcessW resolve it via PATH.
    return "slangc.exe";
}

std::wstring to_wide(const std::string& narrow) {
    if (narrow.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, narrow.c_str(),
                                         static_cast<int>(narrow.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, narrow.c_str(), static_cast<int>(narrow.size()), wide.data(),
                        size);
    return wide;
}

std::string read_file_text(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream.is_open()) {
        return {};
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

std::vector<uint32_t> read_spirv(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
        throw std::runtime_error(
            "aurore::shader_system: slangc reported success but its SPIR-V output is missing: " +
            path.string());
    }
    const std::streamsize size = stream.tellg();
    if (size < 0 || size % 4 != 0) {
        throw std::runtime_error(
            "aurore::shader_system: SPIR-V output size is not a multiple of 4 bytes: " +
            path.string());
    }
    stream.seekg(0);
    std::vector<uint32_t> words(static_cast<std::size_t>(size) / 4);
    stream.read(reinterpret_cast<char*>(words.data()), size);
    return words;
}

std::string build_suffix(const std::vector<std::pair<std::string, std::string>>& defines) {
    std::ostringstream out;
    for (std::size_t i = 0; i < defines.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << defines[i].first << '=' << defines[i].second;
    }
    return out.str();
}

// Runs `command_line` synchronously with stdout+stderr redirected to
// `log_path`. Returns the child process's exit code.
DWORD run_process(std::wstring command_line, const std::filesystem::path& log_path) {
    SECURITY_ATTRIBUTES inheritable{};
    inheritable.nLength = sizeof(inheritable);
    inheritable.bInheritHandle = TRUE;

    const HANDLE log_handle =
        CreateFileW(log_path.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inheritable,
                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log_handle == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("aurore::shader_system: failed to create slangc log file at " +
                                 log_path.string());
    }

    STARTUPINFOW startup_info{};
    startup_info.cb = sizeof(startup_info);
    startup_info.dwFlags = STARTF_USESTDHANDLES;
    startup_info.hStdOutput = log_handle;
    startup_info.hStdError = log_handle;
    startup_info.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION process_info{};

    // CreateProcessW requires a mutable command-line buffer.
    command_line.push_back(L'\0');

    const BOOL created =
        CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, /*bInheritHandles=*/TRUE, 0,
                       nullptr, nullptr, &startup_info, &process_info);

    CloseHandle(log_handle);

    if (!created) {
        throw std::runtime_error(
            "aurore::shader_system: failed to launch slangc (CreateProcessW failed)");
    }

    WaitForSingleObject(process_info.hProcess, INFINITE);

    DWORD exit_code = 1;
    GetExitCodeProcess(process_info.hProcess, &exit_code);

    CloseHandle(process_info.hProcess);
    CloseHandle(process_info.hThread);

    return exit_code;
}

} // namespace

CompiledShader compile(const CompileRequest& request) {
    const std::filesystem::path intermediate_dir = request.intermediate_dir.empty()
                                                       ? std::filesystem::temp_directory_path()
                                                       : request.intermediate_dir;
    std::filesystem::create_directories(intermediate_dir);

    const std::string suffix = build_suffix(request.defines);
    const std::string base_name =
        request.source_path.filename().string() + (suffix.empty() ? std::string{} : ("." + suffix));

    const std::filesystem::path spv_path = intermediate_dir / (base_name + ".spv");
    const std::filesystem::path json_path = intermediate_dir / (base_name + ".json");
    const std::filesystem::path dep_path = intermediate_dir / (base_name + ".d");
    const std::filesystem::path log_path = intermediate_dir / (base_name + ".log");

    std::wstring command_line =
        L"\"" + locate_slangc().wstring() + L"\" \"" + request.source_path.wstring() + L"\"" +
        // -matrix-layout-row-major: Slang's flag naming is the
        // *opposite* of SPIR-V/GLSL terminology (see research.md/
        // ADR-0007) - this produces the ColMajor SPIR-V decoration
        // matching glm::mat4's default (column-major) memory layout,
        // which all of Aurore's C++ side assumes for push
        // constants/uniforms. See also textured_mesh.vert.slang's
        // comment on Slang's mul() operand order.
        L" -target spirv -profile spirv_1_6 -matrix-layout-row-major -entry " +
        to_wide(request.entry_point) + L" -I \"" + request.source_path.parent_path().wstring() +
        L"\"" + L" -depfile \"" + dep_path.wstring() + L"\"" + L" -reflection-json \"" +
        json_path.wstring() + L"\"" + L" -o \"" + spv_path.wstring() + L"\"";

    for (const auto& [key, value] : request.defines) {
        command_line += L" -D" + to_wide(key) + L"=" + to_wide(value);
    }

    const DWORD exit_code = run_process(command_line, log_path);
    const std::string log_text = read_file_text(log_path);
    std::error_code ignored;
    std::filesystem::remove(log_path, ignored);

    if (exit_code != 0) {
        throw std::runtime_error("aurore::shader_system: slangc failed compiling " +
                                 request.source_path.string() + " (exit code " +
                                 std::to_string(exit_code) + "):\n" + log_text);
    }

    CompiledShader result;
    result.stage = request.stage;
    result.entry_point = request.entry_point;
    result.spirv = read_spirv(spv_path);
    result.reflection = parse_reflection_json(read_file_text(json_path));
    return result;
}

} // namespace aurore::shader_system
