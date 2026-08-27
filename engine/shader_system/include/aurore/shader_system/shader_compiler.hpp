#pragma once

#include <aurore/shader_system/compiled_shader.hpp>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace aurore::shader_system {

// Everything needed to compile one Slang entry point to SPIR-V + its
// reflection data via `slangc`.
struct CompileRequest {
    std::filesystem::path source_path;
    ShaderStage stage = ShaderStage::Vertex;
    std::string entry_point = "main";

    // One permutation combination's `-D<key>=<value>` flags (see
    // permutation.hpp) - empty for an unpermuted shader.
    std::vector<std::pair<std::string, std::string>> defines;

    // Directory slangc's intermediate outputs (.spv/.json/.d/.log) are
    // written to. CompiledShader's data is read back from there, so
    // callers do not need to manage these files themselves; only
    // `intermediate_dir` itself must be writable. Defaults to the
    // platform temp directory if left empty.
    std::filesystem::path intermediate_dir;
};

// Compiles one Slang entry point to SPIR-V + reflection data via a
// synchronous `slangc` subprocess invocation (R1/R2; ADR-0007's
// "offline only" decision - see research.md - this is never invoked by
// the shipped engine at arbitrary runtime, only by build tooling and
// the Debug-only hot-reload watcher, T008).
//
// Throws std::runtime_error (with slangc's captured stdout/stderr in
// the message) if compilation fails, or if slangc reports success but
// an expected output file is missing/malformed. Callers decide what to
// do with a failure - e.g. hot reload (T008) catches this and keeps the
// previously working pipeline rather than propagating it.
//
// Windows-only for now (uses the Win32 process API directly), matching
// engine/platform's current Windows-only scope (ADR-0001: portability
// preserved by design, no other platform targeted yet).
[[nodiscard]] CompiledShader compile(const CompileRequest& request);

} // namespace aurore::shader_system
