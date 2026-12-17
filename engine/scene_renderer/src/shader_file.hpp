#pragma once

// Reads a compiled shader file (SPIR-V or reflection JSON bytes); shared by the translation units
// of this module that create pipelines.

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace aurore::scene_renderer::detail {

inline std::vector<std::uint8_t> read_binary_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        AURORE_LOG_FATAL("SceneRenderer", "Failed to open file: {}", core::to_utf8(path));
        throw std::runtime_error("scene_renderer: failed to open " + core::to_utf8(path));
    }
    const auto file_size = static_cast<std::size_t>(file.tellg());
    std::vector<std::uint8_t> buffer(file_size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(file_size));
    return buffer;
}

} // namespace aurore::scene_renderer::detail
