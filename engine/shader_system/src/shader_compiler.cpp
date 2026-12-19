#include <aurore/core/utf8.hpp>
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

std::string read_file_text(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream.is_open()) {
        return {};
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

// slangc's arguments for one output format.
std::wstring_view target_arguments(rhi::ShaderFormat format) {
    switch (format) {
    case rhi::ShaderFormat::Spirv:
        return L"-target spirv -profile spirv_1_6";
    case rhi::ShaderFormat::MetalSource:
        return L"-target metal";
    case rhi::ShaderFormat::Unknown:
        break;
    }
    throw std::invalid_argument("aurore::shader_system: no shader format given");
}

std::vector<std::uint8_t> read_code(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
        throw std::runtime_error(
            "aurore::shader_system: slangc reported success but its output is missing: " +
            core::to_utf8(path));
    }
    const std::streamsize size = stream.tellg();
    if (size <= 0) {
        throw std::runtime_error("aurore::shader_system: slangc's output is empty: " +
                                 core::to_utf8(path));
    }
    stream.seekg(0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), size)) {
        throw std::runtime_error("aurore::shader_system: failed to read slangc's output: " +
                                 core::to_utf8(path));
    }
    return bytes;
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
                                 core::to_utf8(log_path));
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

std::string_view code_file_extension(rhi::ShaderFormat format) {
    switch (format) {
    case rhi::ShaderFormat::Spirv:
        return ".spv";
    case rhi::ShaderFormat::MetalSource:
        return ".metal";
    case rhi::ShaderFormat::Unknown:
        break;
    }
    throw std::invalid_argument("aurore::shader_system: no shader format given");
}

CompiledShader compile(const CompileRequest& request) {
    const std::wstring_view target = target_arguments(request.format);
    const std::filesystem::path intermediate_dir = request.intermediate_dir.empty()
                                                       ? std::filesystem::temp_directory_path()
                                                       : request.intermediate_dir;
    std::filesystem::create_directories(intermediate_dir);

    const std::string suffix = PermutationCombination{.defines = request.defines}.suffix();
    const std::string base_name = core::to_utf8(request.source_path.filename()) +
                                  (suffix.empty() ? std::string{} : ("." + suffix));

    const std::filesystem::path code_path =
        intermediate_dir /
        core::path_from_utf8(base_name + std::string(code_file_extension(request.format)));
    const std::filesystem::path json_path =
        intermediate_dir / core::path_from_utf8(base_name + ".json");
    const std::filesystem::path dep_path =
        intermediate_dir / core::path_from_utf8(base_name + ".d");
    const std::filesystem::path log_path =
        intermediate_dir / core::path_from_utf8(base_name + ".log");

    std::wstring command_line =
        L"\"" + locate_slangc().wstring() + L"\" \"" + request.source_path.wstring() + L"\"" +
        // -matrix-layout-row-major: Slang's flag naming is the
        // *opposite* of SPIR-V/GLSL terminology (see research.md/
        // ADR-0007) - this produces the ColMajor SPIR-V decoration
        // matching glm::mat4's default (column-major) memory layout,
        // which all of Aurore's C++ side assumes for push
        // constants/uniforms. See also textured_mesh.vert.slang's
        // comment on Slang's mul() operand order.
        L" " + std::wstring(target) + L" -matrix-layout-row-major -entry " +
        core::utf8_to_wide(request.entry_point) + L" -I \"" +
        request.source_path.parent_path().wstring() + L"\"" + L" -depfile \"" + dep_path.wstring() +
        L"\"" + L" -reflection-json \"" + json_path.wstring() + L"\"" + L" -o \"" +
        code_path.wstring() + L"\"";

    for (const auto& [key, value] : request.defines) {
        command_line += L" -D" + core::utf8_to_wide(key) + L"=" + core::utf8_to_wide(value);
    }

    const DWORD exit_code = run_process(command_line, log_path);
    const std::string log_text = read_file_text(log_path);
    std::error_code ignored;
    std::filesystem::remove(log_path, ignored);

    if (exit_code != 0) {
        throw std::runtime_error("aurore::shader_system: slangc failed compiling " +
                                 core::to_utf8(request.source_path) + " (exit code " +
                                 std::to_string(exit_code) + "):\n" + log_text);
    }

    CompiledShader result;
    result.stage = request.stage;
    result.entry_point = request.entry_point;
    result.format = request.format;
    result.bytes = read_code(code_path);
    result.reflection = parse_reflection_json(read_file_text(json_path));
    return result;
}

} // namespace aurore::shader_system
