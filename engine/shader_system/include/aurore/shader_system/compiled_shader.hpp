#pragma once

#include <aurore/shader_system/reflection.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace aurore::shader_system {

// Graphics/compute pipeline stages Aurore's shader system can produce.
// Kept intentionally small — only stages Aurore actually uses; extend as
// real needs appear (mirrors the "no speculative engineering" rule
// applied elsewhere in the project, e.g. ROADMAP.md's Phase 4b
// rationale).
enum class ShaderStage {
    Vertex,
    Fragment,
    Compute,
};

// The result of compiling one Slang entry point to SPIR-V (R1/R2): the
// SPIR-V words themselves, which stage/entry point they were compiled
// for, and the reflection data extracted alongside (R2). This is the
// shader system's public output type — no Slang compiler/reflection
// types appear here (R6); consumers (RHI/render graph) build
// VkShaderModules and descriptor layouts from this alone.
struct CompiledShader {
    ShaderStage stage = ShaderStage::Vertex;
    std::string entry_point;

    // SPIR-V binary, as 32-bit words (matches VkShaderModuleCreateInfo's
    // pCode expectations directly, no reinterpretation needed downstream).
    std::vector<uint32_t> spirv;

    ReflectionData reflection;
};

} // namespace aurore::shader_system
