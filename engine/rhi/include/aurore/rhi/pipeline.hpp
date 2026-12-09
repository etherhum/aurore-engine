#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace aurore::rhi {

enum class ShaderStage {
    Vertex,
    Fragment,
    Compute,
};

struct ShaderModuleDesc {
    ShaderStage stage = ShaderStage::Vertex;
    std::span<const std::uint8_t> spirv;
    std::string entry_point = "main";
};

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

// The depth test's comparison (ADR-0036 section 2): Less is the standard-depth default every
// pipeline had before; reverse-Z pipelines (depth 1 at the near plane, cleared to 0) use Greater.
enum class CompareOp {
    Less,
    LessOrEqual,
    Greater,
    GreaterOrEqual,
};

struct VertexAttribute {
    std::uint32_t location = 0;
    std::uint32_t binding = 0;
    Format format = Format::Undefined;
    std::uint32_t offset = 0;
};

// Rate at which a vertex-input binding advances (ADR-0020 section 3):
// per vertex (default, every pre-existing binding) or per instance
// (the draw's first_instance/instance_count select the data).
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

    // Depth testing (M3, render graph combined depth+color pass, R2/R6).
    // Defaults preserve M2 behavior (no depth attachment/testing) for
    // pipelines that don't opt in, e.g. the triangle_demo sample.
    bool depth_test_enable = false;
    bool depth_write_enable = false;
    Format depth_attachment_format = Format::Undefined;
    // The depth test's comparison when depth_test_enable (ADR-0036 section 2, 0037:T003d). The
    // default keeps the standard-depth Less of every pipeline that does not opt into reverse-Z.
    CompareOp depth_compare = CompareOp::Less;

    // Depth-only pipeline (spec 0009 T006 — shadow-map cascade
    // rendering). When true, the Vulkan backend builds a
    // VkPipelineRenderingCreateInfo with colorAttachmentCount = 0 (no
    // color attachment at all) and skips color blend state; the caller
    // must not rely on `color_attachment_format`'s "Undefined means use
    // the swapchain format" default (vulkan_device.cpp) — that default
    // is explicitly skipped when depth_only is true. The fragment
    // shader is optional: if `fragment_shader.spirv` is empty, no
    // fragment stage is added to the pipeline (a pure depth pass may
    // need no fragment shader at all). Defaults to false, preserving
    // every existing call site's behavior exactly.
    bool depth_only = false;
};

// Compute pipeline (spec 0008, R3 — the engine's first compute
// pipeline capability, human-approved architecture addition per
// AGENTS.md Section 7/spec 0008's "Architecture decision requiring
// human approval"). Reuses the same set-0 bindless descriptor set
// layout graphics pipelines already bind (the light-culling compute
// pass only needs to read/write bindings already declared there — see
// spec 0008 plan.md) rather than inventing a second descriptor set
// layout. `push_constant_size` (0 = none) reserves a push constant
// range sized for compute-specific per-frame data (e.g. spec 0008
// T008's light-culling shader needs the view matrix/near/far/fov -
// discovered necessary during implementation, not anticipated when
// T005 first added compute pipeline support).
struct ComputePipelineDesc {
    ShaderModuleDesc compute_shader;
    std::uint32_t push_constant_size = 0;
};

} // namespace aurore::rhi
