#include <aurore/core/utf8.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "host_process.hpp"

namespace aurore::shader_system {

namespace {

// The slangc to run, in UTF-8.
std::string locate_slangc() {
#ifdef _WIN32
    char* vulkan_sdk = nullptr;
    std::size_t vulkan_sdk_len = 0;
    if (_dupenv_s(&vulkan_sdk, &vulkan_sdk_len, "VULKAN_SDK") == 0 && vulkan_sdk != nullptr) {
        const std::filesystem::path candidate =
            std::filesystem::path(vulkan_sdk) / "Bin" / "slangc.exe";
        free(vulkan_sdk);
        if (std::filesystem::exists(candidate)) {
            return core::to_utf8(candidate);
        }
    }
    return "slangc.exe"; // looked up in PATH
#else
    // The one that built the shaders, unless AURORE_SLANGC names another (docs/setup/macos.md).
    const char* chosen = std::getenv("AURORE_SLANGC");
    return chosen != nullptr ? chosen : AURORE_SLANGC_EXECUTABLE;
#endif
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
std::vector<std::string> target_arguments(rhi::ShaderFormat format) {
    switch (format) {
    case rhi::ShaderFormat::Spirv:
        return {"-target", "spirv", "-profile", "spirv_1_6"};
    case rhi::ShaderFormat::MetalSource:
    case rhi::ShaderFormat::MetalLibrary:
        // AURORE_METAL: shaders/bindless.slang. 40100 announces the renaming of function_name().
        return {"-target", "metal", "-DAURORE_METAL", "-warnings-disable", "40100"};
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

// Runs one step of a compilation. Throws with the tool's output when it fails or is stopped.
void run_tool(const std::string& name, const std::vector<std::string>& arguments,
              const std::filesystem::path& source, const std::filesystem::path& log_path,
              const std::stop_token& stop) {
    const std::optional<int> exit_code = run_process(arguments, log_path, stop);
    const std::string log_text = read_file_text(log_path);
    std::error_code ignored;
    std::filesystem::remove(log_path, ignored);
    if (!exit_code) {
        throw std::runtime_error("aurore::shader_system: stopped compiling " +
                                 core::to_utf8(source));
    }
    if (*exit_code != 0) {
        throw std::runtime_error("aurore::shader_system: " + name + " failed compiling " +
                                 core::to_utf8(source) + " (exit code " +
                                 std::to_string(*exit_code) + "):\n" + log_text);
    }
}

// The name of the function slangc writes for `entry_point`.
std::string function_name(rhi::ShaderFormat format, const std::string& entry_point) {
    const bool metal =
        format == rhi::ShaderFormat::MetalSource || format == rhi::ShaderFormat::MetalLibrary;
    return metal && entry_point == "main" ? "main_0" : entry_point; // reserved in Metal
}

} // namespace

std::string_view code_file_extension(rhi::ShaderFormat format) {
    switch (format) {
    case rhi::ShaderFormat::Spirv:
        return ".spv";
    case rhi::ShaderFormat::MetalSource:
        return ".metal";
    case rhi::ShaderFormat::MetalLibrary:
        return ".metallib";
    case rhi::ShaderFormat::Unknown:
        break;
    }
    throw std::invalid_argument("aurore::shader_system: no shader format given");
}

CompiledShader compile(const CompileRequest& request, const std::stop_token& stop) {
#ifndef __APPLE__
    if (request.format == rhi::ShaderFormat::MetalLibrary) {
        throw std::invalid_argument("aurore::shader_system: a Metal library needs macOS");
    }
#endif
    const std::vector<std::string> target = target_arguments(request.format);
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
    // What slangc writes: the code itself, or the source of the Metal library.
    const std::filesystem::path slang_path =
        request.format == rhi::ShaderFormat::MetalLibrary
            ? intermediate_dir / core::path_from_utf8(base_name + ".metal")
            : code_path;
    const std::filesystem::path json_path =
        intermediate_dir / core::path_from_utf8(base_name + ".json");
    const std::filesystem::path dep_path =
        intermediate_dir / core::path_from_utf8(base_name + ".d");
    const std::filesystem::path log_path =
        intermediate_dir / core::path_from_utf8(base_name + ".log");

    std::vector<std::string> arguments{locate_slangc(), core::to_utf8(request.source_path)};
    arguments.insert(arguments.end(), target.begin(), target.end());
    arguments.insert(arguments.end(),
                     {
                         // Slang's flag naming is the *opposite* of SPIR-V/GLSL terminology (see
                         // research.md/ADR-0007) - this produces the ColMajor SPIR-V decoration
                         // matching glm::mat4's default (column-major) memory layout, which all of
                         // Aurore's C++ side assumes for push constants/uniforms. See also
                         // textured_mesh.vert.slang's comment on Slang's mul() operand order.
                         "-matrix-layout-row-major",
                         "-entry",
                         request.entry_point,
                         "-I",
                         core::to_utf8(request.source_path.parent_path()),
                         "-depfile",
                         core::to_utf8(dep_path),
                         "-reflection-json",
                         core::to_utf8(json_path),
                         "-o",
                         core::to_utf8(slang_path),
                     });
    for (const auto& [key, value] : request.defines) {
        arguments.push_back(std::string("-D").append(key).append("=").append(value));
    }

    run_tool("slangc", arguments, request.source_path, log_path, stop);
#ifdef __APPLE__
    if (request.format == rhi::ShaderFormat::MetalLibrary) {
        run_tool("metal",
                 {"/usr/bin/env", std::string("DEVELOPER_DIR=") + AURORE_DEVELOPER_DIR,
                  "/usr/bin/xcrun", "--sdk", "macosx", "metal", core::to_utf8(slang_path), "-o",
                  core::to_utf8(code_path)},
                 request.source_path, log_path, stop);
    }
#endif

    CompiledShader result;
    result.stage = request.stage;
    result.entry_point = function_name(request.format, request.entry_point);
    result.format = request.format;
    result.bytes = read_code(code_path);
    result.reflection = parse_reflection_json(read_file_text(json_path));
    return result;
}

} // namespace aurore::shader_system
