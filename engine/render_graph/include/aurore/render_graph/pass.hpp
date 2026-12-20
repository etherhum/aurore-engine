#pragma once

#include <aurore/render_graph/resource.hpp>
#include <aurore/rhi/command_list.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace aurore::render_graph {

enum class PassKind : std::uint8_t {
    // Draws into the declared targets. The graph begins and ends the rendering.
    Raster,
    Compute,
    // A compute pass that runs beside the graphics work between the passes it depends on, on the
    // async compute queue (ADR-0044 Decision 1). Without that queue, when TransientPool turns it
    // off, or when the pass uses an image without storage usage, it is an ordinary compute pass.
    // Mark only a pass whose measured frame time improves.
    AsyncCompute,
    Copy,
};

// The single-layer colour target of a raster pass, or the swapchain image.
struct ColorTarget {
    GraphImageHandle image;
    rhi::LoadOp load = rhi::LoadOp::Clear;
    std::array<float, 4> clear{};
};
// The R32G32_UINT target beside an offscreen colour target (ADR-0017).
struct AuxiliaryTarget {
    GraphImageHandle image;
    rhi::LoadOp load = rhi::LoadOp::Clear;
    std::array<std::uint32_t, 4> clear{};
};
struct DepthTarget {
    GraphImageHandle image;
    rhi::LoadOp load = rhi::LoadOp::Clear;
    float clear = 1.0F;
    std::uint32_t layer = 0;
};

struct ImageAccess {
    GraphImageHandle image;
    Usage usage = Usage::FragmentRead;
    // The mip levels and layers used; every one when absent.
    std::optional<rhi::ImageSubresourceRange> range{};
};
// A pass may read one buffer in several ways, such as indirect arguments and a vertex stream.
struct BufferAccess {
    GraphBufferHandle buffer;
    Usage usage = Usage::FragmentRead;
};

struct PassDesc {
    // Also the pass's debug label and timestamp, which leave out its barriers.
    std::string name;
    PassKind kind = PassKind::Raster;
    // Raster passes only, with a colour or a depth target at least. The store operations are
    // derived: a result nothing uses later is discarded.
    std::optional<ColorTarget> color{};
    std::optional<AuxiliaryTarget> auxiliary{};
    std::optional<DepthTarget> depth{};
    std::vector<ImageAccess> images{};
    std::vector<BufferAccess> buffers{};
    // Keeps a pass whose results nothing uses.
    bool never_cull = false;
    std::function<void(rhi::CommandList&)> execute{};
};

} // namespace aurore::render_graph
