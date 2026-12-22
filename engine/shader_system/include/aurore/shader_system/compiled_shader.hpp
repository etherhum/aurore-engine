#pragma once

#include <aurore/rhi/shader.hpp>
#include <aurore/shader_system/reflection.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace aurore::shader_system {

// The RHI owns the stages (ADR-0043 Decision 4); the shader system only names them.
using rhi::ShaderStage;

// The result of compiling one Slang entry point (R1/R2): the code in the
// requested format, which stage/entry point it was compiled for, and the
// reflection data extracted alongside (R2). No Slang compiler/reflection
// types appear here (R6).
struct CompiledShader {
    ShaderStage stage = ShaderStage::Vertex;
    std::string entry_point; // the function in `bytes` (rhi::ShaderBlob::entry)
    rhi::ShaderFormat format = rhi::ShaderFormat::Unknown;
    std::vector<std::uint8_t> bytes;

    ReflectionData reflection;

    // What a pipeline is created from; it borrows `bytes`.
    [[nodiscard]] rhi::ShaderModuleDesc module_desc() const {
        return {.stage = stage,
                .code = {.format = format, .bytes = bytes, .entry = entry_point},
                .bindings = reflection.bindings};
    }
};

} // namespace aurore::shader_system
