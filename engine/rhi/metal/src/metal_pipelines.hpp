#pragma once

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/pipeline.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>

#include "metal_common.hpp"
#include "metal_resources.hpp"

namespace aurore::rhi {

// As on Vulkan, whose devices all offer 16.
inline constexpr std::uint32_t kMaxVertexBindings = 16;
// Vertex buffers take the buffer slots of the vertex stage from the last one down. The shader
// compiler numbers what a stage declares from 0 up.
[[nodiscard]] constexpr std::uint32_t vertex_buffer_slot(std::uint32_t binding) noexcept {
    return kMetalBufferSlots - 1 - binding;
}

// Metal keeps the depth test, the culling and the topology out of the pipeline object.
struct MetalPipeline {
    Ref<MTL::RenderPipelineState> state;
    const MTL::DepthStencilState* depth = nullptr; // of MetalPipelines
    MTL::PrimitiveType primitive = MTL::PrimitiveTypeTriangle;
    MTL::TriangleFillMode fill = MTL::TriangleFillModeFill;
    MTL::CullMode cull = MTL::CullModeNone;
    MTL::Winding front = MTL::WindingCounterClockwise;
    std::uint32_t push_constant_size = 0;
    // The buffer slot of the push constants in each stage that reads them.
    std::optional<std::uint32_t> vertex_constants;
    std::optional<std::uint32_t> fragment_constants;
};

class MetalPipelines {
public:
    MetalPipelines(MTL::Device& device, MetalResources& resources);

    // Throws std::invalid_argument for a description the backend refuses, and std::runtime_error
    // with Metal's reason when it cannot build the pipeline.
    [[nodiscard]] PipelineHandle create(const GraphicsPipelineDesc& desc);
    // The object lives until the GPU has finished with it.
    void destroy(PipelineHandle handle);
    // Null for a handle that is not live.
    [[nodiscard]] const MetalPipeline* find(PipelineHandle handle) const;

private:
    [[nodiscard]] Ref<MTL4::LibraryFunctionDescriptor> function(const ShaderBlob& code) const;
    [[nodiscard]] const MTL::DepthStencilState* depth_state(const GraphicsPipelineDesc& desc);

    MTL::Device& device_;
    MetalResources& resources_;
    Ref<MTL4::Compiler> compiler_;
    std::unordered_map<std::uint64_t, MetalPipeline> pipelines_;
    // No depth test, then each comparison without and with depth writes. Made when needed.
    std::array<Ref<MTL::DepthStencilState>, 9> depth_states_;
    std::uint64_t next_id_ = 1;
};

} // namespace aurore::rhi
