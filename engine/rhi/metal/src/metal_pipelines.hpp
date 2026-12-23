#pragma once

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/pipeline.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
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
    // Each stage numbers its buffer slots on its own. The first is the vertex or the compute stage.
    ShaderBindings first;
    ShaderBindings fragment;
    Ref<MTL::ComputePipelineState> compute; // instead of `state`
    MTL::Size threads;                      // of one group

    [[nodiscard]] bool is_compute() const {
        return static_cast<bool>(compute);
    }
    // The parameter block `name`, whose fields are the same in both stages. Null without one.
    [[nodiscard]] const BindGroupLayout* find(std::string_view name) const noexcept {
        const BindGroupLayout* const group = first.find(name);
        return group != nullptr ? group : fragment.find(name);
    }
};

class MetalPipelines {
public:
    MetalPipelines(MTL::Device& device, MetalResources& resources);

    // Throws std::invalid_argument for a description the backend refuses, and std::runtime_error
    // with Metal's reason when it cannot build the pipeline.
    [[nodiscard]] PipelineHandle create(const GraphicsPipelineDesc& desc);
    [[nodiscard]] PipelineHandle create(const ComputePipelineDesc& desc);
    // The object lives until the GPU has finished with it.
    void destroy(PipelineHandle handle);
    // Null for a handle that is not live.
    [[nodiscard]] const MetalPipeline* find(PipelineHandle handle) const;
    // Writes the 32-bit word at slot 1 to one word per thread from slot 0 on: Metal's own fill
    // repeats a byte. Made when needed.
    [[nodiscard]] const MTL::ComputePipelineState& fill();

private:
    [[nodiscard]] PipelineHandle add(MetalPipeline pipeline);
    [[nodiscard]] Ref<MTL4::LibraryFunctionDescriptor> function(const ShaderBlob& code) const;
    [[nodiscard]] const MTL::DepthStencilState* depth_state(const GraphicsPipelineDesc& desc);

    MTL::Device& device_;
    MetalResources& resources_;
    Ref<MTL4::Compiler> compiler_;
    std::unordered_map<std::uint64_t, MetalPipeline> pipelines_;
    // No depth test, then each comparison without and with depth writes. Made when needed.
    std::array<Ref<MTL::DepthStencilState>, 9> depth_states_;
    Ref<MTL::ComputePipelineState> fill_;
    std::uint64_t next_id_ = 1;
};

} // namespace aurore::rhi
