#pragma once

// Backend-neutral shader artifacts (ADR-0043 Decision 4). shader_system::ShaderLibrary resolves a
// logical shader name to one of these; only the build, shader_system and the backend know files.

#include <aurore/rhi/bind_group.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace aurore::rhi {

enum class ShaderStage {
    Vertex,
    Fragment,
    Compute,
};

// What a device's pipelines are created from (DeviceCapabilities::shader_format).
enum class ShaderFormat {
    Unknown,
    Spirv,
    MetalSource,
    MetalLibrary, // a .metallib of Apple's compiler
};

// The format's name in the shader manifest, the logs and the editor's session probe.
[[nodiscard]] constexpr std::string_view shader_format_name(ShaderFormat format) noexcept {
    switch (format) {
    case ShaderFormat::Spirv:
        return "spirv";
    case ShaderFormat::MetalSource:
        return "metal";
    case ShaderFormat::MetalLibrary:
        return "metallib";
    case ShaderFormat::Unknown:
        break;
    }
    return "unknown";
}

// One compiled entry point. `bytes` is borrowed: its owner (a ShaderLibrary or a CompiledShader)
// must outlive the pipeline creation that reads it. `entry` is the function's name in the code,
// which is not always the one in the Slang source: Metal reserves `main`.
struct ShaderBlob {
    ShaderFormat format = ShaderFormat::Unknown;
    std::span<const std::uint8_t> bytes;
    std::string entry = "main";
};

// `bindings` come from the code's reflection; the pipeline's layout is built from them.
struct ShaderModuleDesc {
    ShaderStage stage = ShaderStage::Vertex;
    ShaderBlob code;
    ShaderBindings bindings{};
};

// Why a pipeline of a device that consumes `format` cannot use `shader` as its `stage`, or nullptr
// when it can. Pipeline creation throws std::invalid_argument for a shader this refuses.
[[nodiscard]] constexpr const char* shader_module_error(const ShaderModuleDesc& shader,
                                                        ShaderStage stage,
                                                        ShaderFormat format) noexcept {
    if (shader.code.bytes.empty()) {
        return "the shader has no code";
    }
    if (shader.code.format != format) {
        return "the shader is not in the device's format";
    }
    if (shader.stage != stage) {
        return "the shader was compiled for another stage";
    }
    constexpr std::size_t kSpirvWordBytes = 4;
    if (format == ShaderFormat::Spirv && shader.code.bytes.size() % kSpirvWordBytes != 0) {
        return "the SPIR-V size is not a multiple of 4";
    }
    constexpr std::string_view kMetalLibraryMagic = "MTLB";
    if (format == ShaderFormat::MetalLibrary &&
        !std::ranges::equal(
            shader.code.bytes.first(std::min(shader.code.bytes.size(), kMetalLibraryMagic.size())),
            kMetalLibraryMagic)) {
        return "the code is not a Metal library";
    }
    return nullptr;
}

} // namespace aurore::rhi
