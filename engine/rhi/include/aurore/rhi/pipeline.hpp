#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/shader.hpp>
#include <aurore/rhi/types.hpp>

#include <cstdint>
#include <vector>

namespace aurore::rhi {

enum class PrimitiveTopology {
    TriangleList,
    TriangleStrip,
    LineList,
    PointList,
};

enum class PolygonMode {
    Fill,
    Line,
    Point,
};

enum class CullMode {
    None,
    Front,
    Back,
};

enum class FrontFace {
    CounterClockwise,
    Clockwise,
};

// The depth test's comparison (ADR-0036 section 2): Less is the standard-depth default;
// reverse-Z pipelines (depth 1 at the near plane, cleared to 0) use Greater.
enum class CompareOp {
    Less,
    LessOrEqual,
    Greater,
    GreaterOrEqual,
};

// How a pipeline's colour output combines with its colour attachment (ADR-0047 Decision 3).
// Opaque, the default, replaces the attachment. StraightAlpha takes non-premultiplied colour
// over the attachment: rgb = src.rgb * src.a + dst.rgb * (1 - src.a) and
// a = src.a + dst.a * (1 - src.a). An sRGB attachment blends in linear space.
enum class BlendMode : std::uint8_t {
    Opaque,
    StraightAlpha,
};

struct VertexAttribute {
    std::uint32_t location = 0;
    std::uint32_t binding = 0;
    Format format = Format::Undefined;
    std::uint32_t offset = 0;
};

// Rate at which a vertex-input binding advances (ADR-0020 section 3): per vertex (the default)
// or per instance (the draw's first_instance/instance_count select the data).
enum class VertexInputRate {
    Vertex,
    Instance,
};

struct VertexInputBinding {
    std::uint32_t binding = 0;
    std::uint32_t stride = 0;
    VertexInputRate input_rate = VertexInputRate::Vertex;
};

struct VertexInputDesc {
    std::vector<VertexInputBinding> bindings;
    std::vector<VertexAttribute> attributes;
};

struct GraphicsPipelineDesc {
    ShaderModuleDesc vertex_shader;
    ShaderModuleDesc fragment_shader;
    VertexInputDesc vertex_input;
    PrimitiveTopology topology = PrimitiveTopology::TriangleList;
    PolygonMode polygon_mode = PolygonMode::Fill;
    CullMode cull_mode = CullMode::None;
    FrontFace front_face = FrontFace::CounterClockwise;
    Format color_attachment_format = Format::Undefined;
    // One optional unsigned output (ADR-0017); absent when Undefined.
    // Only R32G32_UINT is supported; depth-only pipelines cannot use it.
    Format auxiliary_color_attachment_format = Format::Undefined;
    // Applies to the primary colour attachment only; see blend_mode_error.
    BlendMode blend = BlendMode::Opaque;

    // Depth testing; off by default (no depth attachment).
    bool depth_test_enable = false;
    bool depth_write_enable = false;
    Format depth_attachment_format = Format::Undefined;
    // The depth test's comparison when depth_test_enable (ADR-0036 section 2).
    CompareOp depth_compare = CompareOp::Less;

    // Depth-only pipeline: no colour attachment and no blend state, so
    // `color_attachment_format` is ignored (otherwise Undefined means the swapchain format). The
    // fragment stage is optional: an empty `fragment_shader.code.bytes` adds none.
    bool depth_only = false;

    // Bytes of per-draw push-constant data, shared by both stages (0 = none). It must cover the
    // push-constant block of each stage; see push_constant_size_error.
    std::uint32_t push_constant_size = 0;
};

// Compute pipeline. `push_constant_size` (0 = none) reserves a push-constant range for per-dispatch
// data.
struct ComputePipelineDesc {
    ShaderModuleDesc compute_shader;
    std::uint32_t push_constant_size = 0;
};

// Why a pipeline cannot reserve `size` bytes of push constants on a device that supports
// `max_size` (DeviceCapabilities::max_push_constant_size), or nullptr when it can. Pipeline
// creation throws std::invalid_argument for a size this refuses.
[[nodiscard]] constexpr const char* push_constant_size_error(std::uint32_t size,
                                                             std::uint32_t max_size) noexcept {
    if (size % 4 != 0) {
        return "the push-constant size is not a multiple of 4";
    }
    if (size > max_size) {
        return "the push-constant size exceeds the device limit";
    }
    return nullptr;
}

// Why `desc` cannot use its blend mode, or nullptr when it can. Blending needs a colour
// attachment that takes it: a depth-only pipeline has none, and the unsigned auxiliary attachment
// cannot blend while every attachment shares one blend state. Pipeline creation throws
// std::invalid_argument for a description this refuses.
[[nodiscard]] constexpr const char* blend_mode_error(const GraphicsPipelineDesc& desc) noexcept {
    if (desc.blend == BlendMode::Opaque) {
        return nullptr;
    }
    if (desc.depth_only) {
        return "a depth-only pipeline cannot blend";
    }
    if (desc.auxiliary_color_attachment_format != Format::Undefined) {
        return "a pipeline with an auxiliary attachment cannot blend";
    }
    if (desc.color_attachment_format == Format::R32G32_UINT ||
        desc.color_attachment_format == Format::D32_SFLOAT) {
        return "the colour attachment format cannot blend";
    }
    return nullptr;
}

} // namespace aurore::rhi
