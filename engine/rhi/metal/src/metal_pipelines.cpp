#include "metal_pipelines.hpp"

#include <aurore/core/logging.hpp>

#include <dispatch/dispatch.h>
#include <string>
#include <utility>

#include "metal_format.hpp"

namespace aurore::rhi {

namespace {

MTL::PrimitiveType primitive_type(PrimitiveTopology topology) {
    switch (topology) {
    case PrimitiveTopology::TriangleList:
        return MTL::PrimitiveTypeTriangle;
    case PrimitiveTopology::TriangleStrip:
        return MTL::PrimitiveTypeTriangleStrip;
    case PrimitiveTopology::LineList:
        return MTL::PrimitiveTypeLine;
    case PrimitiveTopology::PointList:
        return MTL::PrimitiveTypePoint;
    }
    throw std::invalid_argument("Unknown PrimitiveTopology");
}

MTL::TriangleFillMode fill_mode(PolygonMode mode) {
    switch (mode) {
    case PolygonMode::Fill:
        return MTL::TriangleFillModeFill;
    case PolygonMode::Line:
        return MTL::TriangleFillModeLines;
    case PolygonMode::Point:
        break;
    }
    throw std::invalid_argument("Metal cannot draw the corners of polygons (PolygonMode::Point)");
}

MTL::CullMode cull_mode(CullMode mode) {
    switch (mode) {
    case CullMode::None:
        return MTL::CullModeNone;
    case CullMode::Front:
        return MTL::CullModeFront;
    case CullMode::Back:
        return MTL::CullModeBack;
    }
    throw std::invalid_argument("Unknown CullMode");
}

// The name holds as it is with the viewport MetalCommandList sets (0048:T004).
MTL::Winding winding(FrontFace face) {
    return face == FrontFace::Clockwise ? MTL::WindingClockwise : MTL::WindingCounterClockwise;
}

MTL::CompareFunction compare_function(CompareOp op) {
    switch (op) {
    case CompareOp::Less:
        return MTL::CompareFunctionLess;
    case CompareOp::LessOrEqual:
        return MTL::CompareFunctionLessEqual;
    case CompareOp::Greater:
        return MTL::CompareFunctionGreater;
    case CompareOp::GreaterOrEqual:
        return MTL::CompareFunctionGreaterEqual;
    }
    throw std::invalid_argument("Unknown CompareOp");
}

MTL::VertexStepFunction step_function(VertexInputRate rate) {
    switch (rate) {
    case VertexInputRate::Vertex:
        return MTL::VertexStepFunctionPerVertex;
    case VertexInputRate::Instance:
        return MTL::VertexStepFunctionPerInstance;
    }
    throw std::invalid_argument("Unknown VertexInputRate");
}

// Refuses what no backend accepts, and code this one cannot consume.
void require_valid(const GraphicsPipelineDesc& desc) {
    if (desc.auxiliary_color_attachment_format != Format::Undefined) {
        if (desc.depth_only) {
            throw std::invalid_argument(
                "Depth-only pipelines cannot have an auxiliary color attachment");
        }
        if (desc.auxiliary_color_attachment_format != Format::R32G32_UINT) {
            throw std::invalid_argument("Auxiliary color attachments require R32G32_UINT");
        }
    }
    if (const char* error = blend_mode_error(desc); error != nullptr) {
        throw std::invalid_argument(std::string("create_graphics_pipeline: ") + error);
    }
    const auto require_shader = [](const ShaderModuleDesc& shader, ShaderStage stage) {
        if (const char* error = shader_module_error(shader, stage, ShaderFormat::MetalLibrary)) {
            throw std::invalid_argument(error);
        }
    };
    require_shader(desc.vertex_shader, ShaderStage::Vertex);
    if (!desc.depth_only || !desc.fragment_shader.code.bytes.empty()) {
        require_shader(desc.fragment_shader, ShaderStage::Fragment);
    }
    if (const std::string error =
            stage_slots_error(desc.vertex_shader.bindings, desc.fragment_shader.bindings);
        !error.empty()) {
        AURORE_LOG_ERROR("RHI", "Pipeline refused: {}.", error);
        throw std::invalid_argument(error);
    }
}

Ref<MTL::VertexDescriptor> vertex_descriptor(const VertexInputDesc& input,
                                             const ShaderBindings& stage) {
    const auto require_binding = [](std::uint32_t binding) {
        if (binding >= kMaxVertexBindings) {
            throw std::invalid_argument("A vertex binding is beyond the RHI limit");
        }
        return vertex_buffer_slot(binding);
    };
    auto result = make_descriptor<MTL::VertexDescriptor>();
    for (const VertexInputBinding& binding : input.bindings) {
        const std::uint32_t slot = require_binding(binding.binding);
        if (stage.uses_set(slot) || stage.push_constant_slot == slot) {
            throw std::invalid_argument("The shader uses the buffer slot of a vertex binding");
        }
        MTL::VertexBufferLayoutDescriptor& layout = *result->layouts()->object(slot);
        layout.setStride(binding.stride);
        layout.setStepFunction(step_function(binding.input_rate));
        layout.setStepRate(1);
    }
    for (const VertexAttribute& attribute : input.attributes) {
        MTL::VertexAttributeDescriptor& target = *result->attributes()->object(attribute.location);
        target.setFormat(vertex_format(attribute.format));
        target.setOffset(attribute.offset);
        target.setBufferIndex(require_binding(attribute.binding));
    }
    return result;
}

void set_blending(MTL4::RenderPipelineColorAttachmentDescriptor& target) {
    target.setBlendingState(MTL4::BlendStateEnabled);
    target.setRgbBlendOperation(MTL::BlendOperationAdd);
    target.setSourceRGBBlendFactor(MTL::BlendFactorSourceAlpha);
    target.setDestinationRGBBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
    target.setAlphaBlendOperation(MTL::BlendOperationAdd);
    target.setSourceAlphaBlendFactor(MTL::BlendFactorOne);
    target.setDestinationAlphaBlendFactor(MTL::BlendFactorOneMinusSourceAlpha);
}

} // namespace

MetalPipelines::MetalPipelines(MTL::Device& device, MetalResources& resources)
    : device_(device), resources_(resources) {
    const auto desc = make_descriptor<MTL4::CompilerDescriptor>();
    NS::Error* error = nullptr;
    MTL4::Compiler* const compiler = device.newCompiler(desc.get(), &error);
    compiler_ = own(compiler, "compiler", error);
}

Ref<MTL4::LibraryFunctionDescriptor> MetalPipelines::function(const ShaderBlob& code) const {
    // The default destructor makes a copy: the caller's bytes are only borrowed.
    dispatch_data_t const data = dispatch_data_create(code.bytes.data(), code.bytes.size(), nullptr,
                                                      DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    NS::Error* error = nullptr;
    MTL::Library* const made = device_.newLibrary(data, &error);
    dispatch_release(data);
    const auto library = own(made, "shader library", error);
    // Metal's API validation ends the process for a name the library does not have.
    NS::String* const name = NS::String::string(code.entry.c_str(), NS::UTF8StringEncoding);
    const NS::Array& names = *library->functionNames();
    bool found = false;
    for (NS::UInteger i = 0; i < names.count() && !found; ++i) {
        found = names.object<NS::String>(i)->isEqualToString(name);
    }
    if (!found) {
        throw std::invalid_argument("The shader library has no function '" + code.entry + "'");
    }
    auto result = make_descriptor<MTL4::LibraryFunctionDescriptor>();
    result->setLibrary(library.get());
    result->setName(name);
    return result;
}

const MTL::DepthStencilState* MetalPipelines::depth_state(const GraphicsPipelineDesc& desc) {
    const bool write = desc.depth_test_enable && desc.depth_write_enable;
    const std::size_t index =
        desc.depth_test_enable
            ? 1 + 2 * static_cast<std::size_t>(desc.depth_compare) + (write ? 1 : 0)
            : 0;
    Ref<MTL::DepthStencilState>& state = depth_states_.at(index);
    if (!state) {
        const auto depth = make_descriptor<MTL::DepthStencilDescriptor>();
        depth->setDepthCompareFunction(desc.depth_test_enable ? compare_function(desc.depth_compare)
                                                              : MTL::CompareFunctionAlways);
        depth->setDepthWriteEnabled(write);
        state = own(device_.newDepthStencilState(depth.get()), "depth state");
    }
    return state.get();
}

PipelineHandle MetalPipelines::create(const GraphicsPipelineDesc& desc) {
    require_valid(desc);
    MetalPipeline pipeline{.state = {},
                           .depth = depth_state(desc),
                           .primitive = primitive_type(desc.topology),
                           .fill = fill_mode(desc.polygon_mode),
                           .cull = cull_mode(desc.cull_mode),
                           .front = winding(desc.front_face),
                           .push_constant_size = desc.push_constant_size,
                           .vertex_constants = desc.vertex_shader.bindings.push_constant_slot,
                           .fragment_constants = desc.fragment_shader.bindings.push_constant_slot};

    const auto target = make_descriptor<MTL4::RenderPipelineDescriptor>();
    const auto vertex = function(desc.vertex_shader.code);
    target->setVertexFunctionDescriptor(vertex.get());
    Ref<MTL4::LibraryFunctionDescriptor> fragment;
    if (!desc.fragment_shader.code.bytes.empty()) {
        fragment = function(desc.fragment_shader.code);
        target->setFragmentFunctionDescriptor(fragment.get());
    }
    const auto input = vertex_descriptor(desc.vertex_input, desc.vertex_shader.bindings);
    target->setVertexDescriptor(input.get());
    if (!desc.depth_only) {
        MTL4::RenderPipelineColorAttachmentDescriptor& color =
            *target->colorAttachments()->object(0);
        color.setPixelFormat(pixel_format(desc.color_attachment_format == Format::Undefined
                                              ? kDrawableFormat
                                              : desc.color_attachment_format));
        if (desc.blend == BlendMode::StraightAlpha) {
            set_blending(color);
        }
        if (desc.auxiliary_color_attachment_format != Format::Undefined) {
            target->colorAttachments()->object(1)->setPixelFormat(
                pixel_format(desc.auxiliary_color_attachment_format));
        }
    }
    NS::Error* error = nullptr;
    MTL::RenderPipelineState* const state =
        compiler_->newRenderPipelineState(target.get(), nullptr, &error);
    pipeline.state = own(state, "render pipeline", error);

    const std::uint64_t id = next_id_++;
    pipelines_.emplace(id, std::move(pipeline));
    AURORE_LOG_INFO("RHI", "Graphics pipeline created (color format={}, depth_only={}).",
                    static_cast<int>(desc.color_attachment_format), desc.depth_only);
    return {.id = id};
}

void MetalPipelines::destroy(PipelineHandle handle) {
    if (const auto node = pipelines_.extract(handle.id)) {
        resources_.retire(*node.mapped().state.get());
    }
}

const MetalPipeline* MetalPipelines::find(PipelineHandle handle) const {
    const auto it = pipelines_.find(handle.id);
    return it != pipelines_.end() ? &it->second : nullptr;
}

} // namespace aurore::rhi
