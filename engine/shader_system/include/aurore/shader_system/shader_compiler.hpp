#pragma once

#include <aurore/shader_system/compiled_shader.hpp>
#include <aurore/shader_system/permutation.hpp>

#include <filesystem>
#include <stop_token>
#include <string>
#include <string_view>

namespace aurore::shader_system {

// Everything needed to compile one Slang entry point and its reflection
// data via `slangc`.
struct CompileRequest {
    std::filesystem::path source_path;
    // Required: DeviceCapabilities::shader_format of the device the code is for.
    rhi::ShaderFormat format = rhi::ShaderFormat::Unknown;
    ShaderStage stage = ShaderStage::Vertex;
    std::string entry_point = "main";

    // One permutation combination's `-D<key>=<value>` flags (see
    // permutation.hpp) - empty for an unpermuted shader.
    ShaderDefines defines;

    // Directory slangc's intermediate outputs (code/.json/.d/.log) are
    // written to. CompiledShader's data is read back from there, so
    // callers do not need to manage these files themselves; only
    // `intermediate_dir` itself must be writable. Defaults to the
    // platform temp directory if left empty.
    std::filesystem::path intermediate_dir;
};

// File extension of compiled code in `format`, with its dot. Throws
// std::invalid_argument for an Unknown format.
[[nodiscard]] std::string_view code_file_extension(rhi::ShaderFormat format);

// Compiles one Slang entry point + reflection data via a
// synchronous `slangc` subprocess invocation (R1/R2; ADR-0007's
// "offline only" decision - see research.md - this is never invoked by
// the shipped engine at arbitrary runtime, only by build tooling and
// the Debug-only hot-reload watcher, T008).
//
// For ShaderFormat::MetalLibrary, on macOS only, Apple's compiler then
// turns slangc's Metal source into a library.
//
// Throws std::invalid_argument for a request without a format or with one
// this system cannot build, and
// std::runtime_error (with the compiler's captured stdout/stderr in
// the message) if compilation fails, or if slangc reports success but
// an expected output file is missing/malformed. Callers decide what to
// do with a failure - e.g. hot reload (T008) catches this and keeps the
// previously working pipeline rather than propagating it.
//
// `stop` ends slangc early; the call then throws std::runtime_error too.
// Windows and macOS (0047:T006).
[[nodiscard]] CompiledShader compile(const CompileRequest& request,
                                     const std::stop_token& stop = {});

} // namespace aurore::shader_system
