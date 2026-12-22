#pragma once

#include <aurore/rhi/shader.hpp>
#include <aurore/shader_system/permutation.hpp>
#include <aurore/shader_system/reflection.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::shader_system {

// Resolves logical shader names to the code the build compiled for one device format (ADR-0043
// Decision 4), from the manifest.json that aurore_compile_shaders (cmake/AuroreShaders.cmake)
// writes next to its outputs. A name is the Slang source's without its extension
// ("textured_mesh.frag"); a permuted shader needs a value for every key it declares, in any order.
// Files are read on first use and kept. Not thread-safe.
class ShaderLibrary {
public:
    // `format` is DeviceCapabilities::shader_format. Throws std::runtime_error, naming the file,
    // when the manifest is missing or malformed, and std::invalid_argument for an Unknown format.
    ShaderLibrary(const std::filesystem::path& directory, rhi::ShaderFormat format);

    // The descriptors it returns borrow its storage.
    ShaderLibrary(const ShaderLibrary&) = delete;
    ShaderLibrary& operator=(const ShaderLibrary&) = delete;
    ShaderLibrary(ShaderLibrary&&) = delete;
    ShaderLibrary& operator=(ShaderLibrary&&) = delete;
    ~ShaderLibrary() = default;

    // What a pipeline stage is created from (the code and the bindings its reflection declares),
    // valid as long as the library. Throws std::runtime_error, naming the shader, when the manifest
    // has no such permutation, when it was not built for the library's format, or when a file
    // cannot be read or is not code of that format.
    [[nodiscard]] rhi::ShaderModuleDesc load(std::string_view name,
                                             const ShaderDefines& defines = {});

    // The reflection data slangc wrote with that code. Throws like load().
    [[nodiscard]] const ReflectionData& reflection(std::string_view name,
                                                   const ShaderDefines& defines = {});

private:
    struct Variant {
        rhi::ShaderStage stage = rhi::ShaderStage::Vertex;
        std::string entry;
        std::filesystem::path code_path; // empty = not built for this format
        std::filesystem::path reflection_path;
        std::vector<std::uint8_t> bytes; // empty until load()
        std::optional<ReflectionData> reflection;
    };

    [[nodiscard]] Variant& find(std::string_view name, const ShaderDefines& defines);

    rhi::ShaderFormat format_;
    std::map<std::string, Variant, std::less<>> variants_; // by name and sorted defines
};

} // namespace aurore::shader_system
