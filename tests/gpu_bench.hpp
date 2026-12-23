#pragma once

// The device of the "[gpu]" conformance suite and what its cases share (0048:T003). Only the public
// RHI is used, so the same cases run on every backend. The cases are hidden: they need a real GPU
// and its validation, which CI does not have (KI-0001).

#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "log_capture.hpp"

namespace aurore::test {

using Bytes = std::vector<std::byte>;
using Rgba = std::array<std::uint8_t, 4>;

[[nodiscard]] Bytes random_bytes(std::mt19937& random, std::size_t size);

// What an R8G8B8A8_SRGB attachment stores for a linear colour.
[[nodiscard]] Rgba srgb(const std::array<float, 4>& linear);
// Within one step per channel: a GPU rounds the conversions its own way.
[[nodiscard]] bool near(const Rgba& actual, const Rgba& expected);
// The value of a finite half float.
[[nodiscard]] float half_to_float(std::uint16_t half);
// A checksum of `words` that depends on their order. The GPU computes the same one, so a comparison
// does not rest on the upload of the expected data alone.
[[nodiscard]] std::uint32_t digest(std::span<const std::uint32_t> words);

// The log of one case: made before the device, checked after its destruction.
class GpuLog {
public:
    // Validation was on and said nothing.
    void check_clean() const;

private:
    LogCapture validation_{rhi::kValidationLogCategory};
    LogCapture rhi_{"RHI"};
};

// A validated device on a hidden window. Shaders are compiled for the device's own format.
class GpuBench {
public:
    GpuBench();
    ~GpuBench();
    GpuBench(const GpuBench&) = delete;
    GpuBench& operator=(const GpuBench&) = delete;
    GpuBench(GpuBench&&) = delete;
    GpuBench& operator=(GpuBench&&) = delete;

    [[nodiscard]] rhi::Device& device() const {
        return *device_;
    }

    // Slang source text, which may include "bindless.slang".
    [[nodiscard]] shader_system::CompiledShader compile(rhi::ShaderStage stage,
                                                        std::string_view source);
    // A shader of the repository, by file name.
    [[nodiscard]] shader_system::CompiledShader compile_file(rhi::ShaderStage stage,
                                                             const std::string& name);
    [[nodiscard]] rhi::PipelineHandle compute_pipeline(std::string_view source,
                                                       std::uint32_t push_constant_size = 0);

    // A GpuOnly storage buffer, also of `usage`. The second form holds `data`.
    [[nodiscard]] rhi::BufferHandle buffer(std::size_t size,
                                           rhi::BufferUsage usage = rhi::BufferUsage::None);
    [[nodiscard]] rhi::BufferHandle buffer(std::span<const std::byte> data,
                                           rhi::BufferUsage usage = rhi::BufferUsage::None);

    // How the first bytes of `actual` differ from `expected`, or "none". The size is a multiple of
    // 4.
    [[nodiscard]] std::string difference(rhi::BufferHandle actual,
                                         std::span<const std::byte> expected);
    template <typename T>
    [[nodiscard]] std::string difference(rhi::BufferHandle actual, const std::vector<T>& expected) {
        return difference(actual, std::as_bytes(std::span(expected)));
    }
    // The same for the first `size` bytes of two buffers.
    [[nodiscard]] std::string difference(rhi::BufferHandle actual, rhi::BufferHandle expected,
                                         std::size_t size);

    // The number of levels of a texture of the bindless table, then the texels of `levels` levels
    // from the first, one R8G8B8A8 word each.
    [[nodiscard]] rhi::BufferHandle texels(rhi::Texture texture, std::uint32_t width,
                                           std::uint32_t height, std::uint32_t levels);
    // Every texel of an image of create_sampled_image in ShaderReadOnly, as four floats, in the
    // order of its initial data.
    [[nodiscard]] rhi::BufferHandle texels(rhi::ImageHandle image,
                                           const rhi::SampledImageDesc& desc);

    // An R8G8B8A8_SRGB image a pass draws and read_image_rgba8_sync reads.
    [[nodiscard]] rhi::ImageHandle target(std::uint32_t size) const;
    // One frame that calls `record` inside the rendering `desc`, whose images hold nothing to keep.
    // `before` runs ahead of it. The colour image is left in ShaderReadOnly.
    [[nodiscard]] bool draw_into(const rhi::OffscreenRenderingDesc& desc,
                                 const std::function<void(rhi::CommandList&)>& record,
                                 const std::function<void(rhi::CommandList&)>& before = {}) const;
    // The pixels of a square image that are not near `expected(x, y)`: how many and the first few,
    // or "none".
    [[nodiscard]] std::string
    mismatches(rhi::ImageHandle image, std::uint32_t size,
               const std::function<Rgba(std::uint32_t, std::uint32_t)>& expected) const;

private:
    struct Comparison {
        std::string difference;
        std::uint32_t digest = 0; // of the first buffer
    };
    [[nodiscard]] Comparison compare(rhi::BufferHandle actual, rhi::BufferHandle expected,
                                     std::size_t size);
    // The pipeline of `source`, kept until the bench ends.
    [[nodiscard]] rhi::PipelineHandle cached(const char* source, std::uint32_t push_constant_size);
    [[nodiscard]] rhi::PipelineHandle report_pipeline();

    platform::InputSystem input_;
    std::unique_ptr<platform::Window> window_;
    std::unique_ptr<rhi::Device> device_;
    std::map<const char*, rhi::PipelineHandle> pipelines_;
    rhi::PipelineHandle report_pipeline_;
    rhi::ImageHandle report_color_;
    rhi::ImageHandle report_words_;
    int shaders_ = 0;
};

// One vertex of the drawing cases: a position in Vulkan clip space, where +y points down, and a
// linear colour.
struct ColorVertex {
    std::array<float, 3> position{};
    std::array<float, 4> color{};
};
using ColorQuad = std::array<ColorVertex, 4>;
// The two triangles of a quad, for bind_index_buffer.
inline constexpr std::array<std::uint32_t, 6> kQuadIndices{0, 1, 2, 2, 1, 3};

// The rectangle between two corners in one colour: its vertices run left to right, then down.
[[nodiscard]] ColorQuad color_quad(float left, float top, float right, float bottom,
                                   const std::array<float, 4>& color, float depth = 0.0F);
// A pipeline of the two stages: ColorVertex input into an R8G8B8A8_SRGB target.
[[nodiscard]] rhi::GraphicsPipelineDesc
color_pipeline(const shader_system::CompiledShader& vertex,
               const shader_system::CompiledShader& fragment);
extern const char* const kColorVertexShader;
extern const char* const kColorFragmentShader;

} // namespace aurore::test
