#include "vulkan_pipeline.hpp"

#include <array>
#include <stdexcept>
#include <string>
#include <utility>

#include "vulkan_bind_groups.hpp"
#include "vulkan_format.hpp"
#include "vulkan_vertex_input.hpp"

namespace aurore::rhi {

namespace {

VkPrimitiveTopology to_vk_topology(PrimitiveTopology topology) noexcept {
    switch (topology) {
    case PrimitiveTopology::TriangleList:
        return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    case PrimitiveTopology::TriangleStrip:
        return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    case PrimitiveTopology::LineList:
        return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case PrimitiveTopology::PointList:
        return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    }
    return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
}

VkPolygonMode to_vk_polygon_mode(PolygonMode mode) noexcept {
    switch (mode) {
    case PolygonMode::Fill:
        return VK_POLYGON_MODE_FILL;
    case PolygonMode::Line:
        return VK_POLYGON_MODE_LINE;
    case PolygonMode::Point:
        return VK_POLYGON_MODE_POINT;
    }
    return VK_POLYGON_MODE_FILL;
}

VkCullModeFlags to_vk_cull_mode(CullMode mode) noexcept {
    switch (mode) {
    case CullMode::None:
        return VK_CULL_MODE_NONE;
    case CullMode::Front:
        return VK_CULL_MODE_FRONT_BIT;
    case CullMode::Back:
        return VK_CULL_MODE_BACK_BIT;
    }
    return VK_CULL_MODE_NONE;
}

VkCompareOp to_vk_compare_op(CompareOp op) noexcept {
    switch (op) {
    case CompareOp::Less:
        return VK_COMPARE_OP_LESS;
    case CompareOp::LessOrEqual:
        return VK_COMPARE_OP_LESS_OR_EQUAL;
    case CompareOp::Greater:
        return VK_COMPARE_OP_GREATER;
    case CompareOp::GreaterOrEqual:
        return VK_COMPARE_OP_GREATER_OR_EQUAL;
    }
    return VK_COMPARE_OP_LESS;
}

VkFrontFace to_vk_front_face(FrontFace face) noexcept {
    switch (face) {
    case FrontFace::CounterClockwise:
        return VK_FRONT_FACE_COUNTER_CLOCKWISE;
    case FrontFace::Clockwise:
        return VK_FRONT_FACE_CLOCKWISE;
    }
    return VK_FRONT_FACE_COUNTER_CLOCKWISE;
}

// Refuses code this backend cannot consume before any Vulkan object exists.
void require_shader(const ShaderModuleDesc& shader, ShaderStage stage) {
    if (const char* error = shader_module_error(shader, stage, ShaderFormat::Spirv)) {
        throw std::invalid_argument(error);
    }
}

// Adds what `shader` declares to the pipeline's bindings, refusing what cannot form one pipeline.
void require_bindings(ShaderBindings& pipeline, const ShaderModuleDesc& shader) {
    if (const std::string error = add_stage_bindings(pipeline, shader.bindings); !error.empty()) {
        AURORE_LOG_ERROR("RHI", "Pipeline refused: {}.", error);
        throw std::invalid_argument(error);
    }
}

} // namespace

VulkanPipelineManager::VulkanPipelineManager(VkDevice device, VkDescriptorSetLayout bindless_layout)
    : device_(device), bindless_layout_(bindless_layout) {
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    VK_CHECK(vkCreateDescriptorSetLayout(device_, &info, nullptr, &empty_set_layout_));
}

VulkanPipelineManager::~VulkanPipelineManager() {
    for (const auto& [id, record] : pipelines_) {
        destroy(record);
    }
    vkDestroyDescriptorSetLayout(device_, empty_set_layout_, nullptr);
}

void VulkanPipelineManager::destroy(const VulkanPipelineRecord& record) const noexcept {
    vkDestroyPipeline(device_, record.pipeline, nullptr);
    vkDestroyPipelineLayout(device_, record.layout, nullptr);
    for (const VkDescriptorSetLayout layout : record.group_layouts) {
        vkDestroyDescriptorSetLayout(device_, layout, nullptr);
    }
}

void VulkanPipelineManager::create_layout(VulkanPipelineRecord& record,
                                          std::uint32_t push_constant_size) const {
    const VkShaderStageFlags stages =
        record.is_compute ? VK_SHADER_STAGE_COMPUTE_BIT
                          : VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    const ShaderBindings& bindings = record.bindings;
    std::array<VkDescriptorSetLayout, kMaxBoundSets> sets{};
    record.group_layouts.reserve(bindings.groups.size());
    for (const BindGroupLayout& group : bindings.groups) {
        record.group_layouts.push_back(create_bind_group_layout(device_, group, stages));
        sets.at(group.set) = record.group_layouts.back();
    }
    if (bindings.bindless_set) {
        sets.at(*bindings.bindless_set) = bindless_layout_;
    }
    std::uint32_t set_count = kMaxBoundSets;
    while (set_count > 0 && sets.at(set_count - 1) == VK_NULL_HANDLE) {
        --set_count;
    }
    for (VkDescriptorSetLayout& set : sets) {
        if (set == VK_NULL_HANDLE) {
            set = empty_set_layout_;
        }
    }

    // Pipelines with other set layouts or another push-constant size have incompatible layouts, so
    // bind_pipeline binds the bindless table again and callers bind their groups and push their
    // constants after each bind.
    const VkPushConstantRange push_constants{
        .stageFlags = stages, .offset = 0, .size = push_constant_size};
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = set_count;
    info.pSetLayouts = sets.data();
    info.pushConstantRangeCount = push_constant_size > 0 ? 1U : 0U;
    info.pPushConstantRanges = &push_constants;
    VK_CHECK(vkCreatePipelineLayout(device_, &info, nullptr, &record.layout));
}

VkShaderModule VulkanPipelineManager::create_shader_module(const ShaderBlob& code) {
    VkShaderModuleCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    create_info.codeSize = code.bytes.size();
    create_info.pCode = reinterpret_cast<const uint32_t*>(code.bytes.data());

    VkShaderModule shader_module = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(device_, &create_info, nullptr, &shader_module));
    return shader_module;
}

PipelineHandle VulkanPipelineManager::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    const bool has_auxiliary = desc.auxiliary_color_attachment_format != Format::Undefined;
    if (has_auxiliary && desc.depth_only) {
        throw std::invalid_argument(
            "Depth-only pipelines cannot have an auxiliary color attachment");
    }
    if (has_auxiliary && desc.auxiliary_color_attachment_format != Format::R32G32_UINT) {
        throw std::invalid_argument("Auxiliary color attachments require R32G32_UINT");
    }
    if (const char* error = blend_mode_error(desc); error != nullptr) {
        throw std::invalid_argument(std::string("create_graphics_pipeline: ") + error);
    }
    const uint32_t color_attachment_count = desc.depth_only ? 0U : (has_auxiliary ? 2U : 1U);
    // Spec 0009 T006: a depth-only pipeline may have no fragment shader at all (a pure depth pass
    // has nothing to write color output). Both stages are checked before a module is created.
    const bool has_fragment_shader = !desc.fragment_shader.code.bytes.empty();
    require_shader(desc.vertex_shader, ShaderStage::Vertex);
    if (has_fragment_shader) {
        require_shader(desc.fragment_shader, ShaderStage::Fragment);
    }
    VulkanPipelineRecord record{};
    require_bindings(record.bindings, desc.vertex_shader);
    if (has_fragment_shader) {
        require_bindings(record.bindings, desc.fragment_shader);
    }
    VkShaderModule vert_module = create_shader_module(desc.vertex_shader.code);
    VkShaderModule frag_module = VK_NULL_HANDLE;
    if (has_fragment_shader) {
        frag_module = create_shader_module(desc.fragment_shader.code);
    }

    std::vector<VkPipelineShaderStageCreateInfo> shader_stages;
    VkPipelineShaderStageCreateInfo vert_stage{};
    vert_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vert_stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vert_stage.module = vert_module;
    vert_stage.pName = desc.vertex_shader.code.entry.c_str();
    shader_stages.push_back(vert_stage);

    if (has_fragment_shader) {
        VkPipelineShaderStageCreateInfo frag_stage{};
        frag_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        frag_stage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        frag_stage.module = frag_module;
        frag_stage.pName = desc.fragment_shader.code.entry.c_str();
        shader_stages.push_back(frag_stage);
    }

    // Vertex input setup
    std::vector<VkVertexInputBindingDescription> bindings;
    bindings.reserve(desc.vertex_input.bindings.size());
    for (const auto& b : desc.vertex_input.bindings) {
        bindings.push_back({
            .binding = b.binding,
            .stride = b.stride,
            .inputRate = translate_input_rate(b.input_rate),
        });
    }

    std::vector<VkVertexInputAttributeDescription> attributes;
    attributes.reserve(desc.vertex_input.attributes.size());
    for (const auto& a : desc.vertex_input.attributes) {
        attributes.push_back({
            .location = a.location,
            .binding = a.binding,
            .format = to_vk_format(a.format),
            .offset = a.offset,
        });
    }

    VkPipelineVertexInputStateCreateInfo vertex_input_info{};
    vertex_input_info.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertex_input_info.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
    vertex_input_info.pVertexBindingDescriptions = bindings.data();
    vertex_input_info.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
    vertex_input_info.pVertexAttributeDescriptions = attributes.data();

    // Input assembly
    VkPipelineInputAssemblyStateCreateInfo input_assembly{};
    input_assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    input_assembly.topology = to_vk_topology(desc.topology);
    input_assembly.primitiveRestartEnable = VK_FALSE;

    // Dynamic viewport & scissor
    VkPipelineViewportStateCreateInfo viewport_state{};
    viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state.viewportCount = 1;
    viewport_state.scissorCount = 1;

    std::vector<VkDynamicState> dynamic_states = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };

    VkPipelineDynamicStateCreateInfo dynamic_state_info{};
    dynamic_state_info.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic_state_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
    dynamic_state_info.pDynamicStates = dynamic_states.data();

    // Rasterizer
    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = to_vk_polygon_mode(desc.polygon_mode);
    rasterizer.lineWidth = 1.0F;
    rasterizer.cullMode = to_vk_cull_mode(desc.cull_mode);
    rasterizer.frontFace = to_vk_front_face(desc.front_face);
    rasterizer.depthBiasEnable = VK_FALSE;

    // Multisampling
    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    // Color blend attachment (skipped entirely for depth-only pipelines,
    // spec 0009 T006 — no color attachment means no color blend state).
    VkPipelineColorBlendAttachmentState color_blend_attachment{};
    color_blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    color_blend_attachment.blendEnable = VK_FALSE;
    if (desc.blend == BlendMode::StraightAlpha) {
        // blend_mode_error refused it with an auxiliary attachment, so the two states below
        // stay identical where both are used.
        color_blend_attachment.blendEnable = VK_TRUE;
        color_blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        color_blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        color_blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
        color_blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        color_blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        color_blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    // Identical states avoid requiring the independentBlend device feature.
    const std::array<VkPipelineColorBlendAttachmentState, 2> color_blend_attachments = {
        color_blend_attachment, color_blend_attachment};

    VkPipelineColorBlendStateCreateInfo color_blending{};
    color_blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    color_blending.logicOpEnable = VK_FALSE;
    color_blending.attachmentCount = color_attachment_count;
    color_blending.pAttachments = desc.depth_only ? nullptr : color_blend_attachments.data();

    // Depth/stencil state (M3, render graph depth+color pass, R2/R6).
    VkPipelineDepthStencilStateCreateInfo depth_stencil{};
    depth_stencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth_stencil.depthTestEnable = desc.depth_test_enable ? VK_TRUE : VK_FALSE;
    depth_stencil.depthWriteEnable = desc.depth_write_enable ? VK_TRUE : VK_FALSE;
    depth_stencil.depthCompareOp = to_vk_compare_op(desc.depth_compare);
    depth_stencil.depthBoundsTestEnable = VK_FALSE;
    depth_stencil.stencilTestEnable = VK_FALSE;

    create_layout(record, desc.push_constant_size);

    // Dynamic Rendering Create Info
    // Spec 0009 T006: depth-only pipelines declare zero color
    // attachments (colorAttachmentCount = 0, no
    // pColorAttachmentFormats) — the "Undefined means use the
    // swapchain's format" default (vulkan_device.cpp) is explicitly
    // skipped for depth_only pipelines, so color_attachment_format
    // stays Format::Undefined/VK_FORMAT_UNDEFINED here and is simply
    // not referenced.
    const VkFormat color_format = to_vk_format(desc.color_attachment_format);
    const std::array<VkFormat, 2> color_formats = {
        color_format, to_vk_format(desc.auxiliary_color_attachment_format)};
    const VkFormat depth_format = to_vk_format(desc.depth_attachment_format);
    VkPipelineRenderingCreateInfo rendering_info{};
    rendering_info.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering_info.colorAttachmentCount = color_attachment_count;
    rendering_info.pColorAttachmentFormats = desc.depth_only ? nullptr : color_formats.data();
    rendering_info.depthAttachmentFormat = depth_format;

    // Pipeline create info
    VkGraphicsPipelineCreateInfo pipeline_create_info{};
    pipeline_create_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline_create_info.pNext = &rendering_info;
    pipeline_create_info.stageCount = static_cast<uint32_t>(shader_stages.size());
    pipeline_create_info.pStages = shader_stages.data();
    pipeline_create_info.pVertexInputState = &vertex_input_info;
    pipeline_create_info.pInputAssemblyState = &input_assembly;
    pipeline_create_info.pViewportState = &viewport_state;
    pipeline_create_info.pRasterizationState = &rasterizer;
    pipeline_create_info.pMultisampleState = &multisampling;
    pipeline_create_info.pColorBlendState = &color_blending;
    pipeline_create_info.pDynamicState = &dynamic_state_info;
    pipeline_create_info.pDepthStencilState = &depth_stencil;
    pipeline_create_info.layout = record.layout;
    pipeline_create_info.renderPass = VK_NULL_HANDLE; // Dynamic rendering!

    VK_CHECK(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipeline_create_info, nullptr,
                                       &record.pipeline));

    // Clean up shader modules
    vkDestroyShaderModule(device_, vert_module, nullptr);
    vkDestroyShaderModule(device_, frag_module, nullptr);

    const uint64_t id = next_pipeline_id_++;
    pipelines_.emplace(id, std::move(record));

    AURORE_LOG_INFO("RHI",
                    "Graphics pipeline created (dynamic rendering, format={}, depth_only={}).",
                    static_cast<int>(color_format), desc.depth_only);

    return PipelineHandle{.id = id};
}

PipelineHandle VulkanPipelineManager::create_compute_pipeline(const ComputePipelineDesc& desc) {
    require_shader(desc.compute_shader, ShaderStage::Compute);
    VulkanPipelineRecord record{};
    record.is_compute = true;
    require_bindings(record.bindings, desc.compute_shader);
    VkShaderModule compute_module = create_shader_module(desc.compute_shader.code);

    VkPipelineShaderStageCreateInfo shader_stage{};
    shader_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shader_stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    shader_stage.module = compute_module;
    shader_stage.pName = desc.compute_shader.code.entry.c_str();

    create_layout(record, desc.push_constant_size);

    VkComputePipelineCreateInfo pipeline_create_info{};
    pipeline_create_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipeline_create_info.stage = shader_stage;
    pipeline_create_info.layout = record.layout;

    VK_CHECK(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipeline_create_info, nullptr,
                                      &record.pipeline));

    vkDestroyShaderModule(device_, compute_module, nullptr);

    const uint64_t id = next_pipeline_id_++;
    pipelines_.emplace(id, std::move(record));

    AURORE_LOG_INFO("RHI", "Compute pipeline created.");

    return PipelineHandle{.id = id};
}

void VulkanPipelineManager::destroy_pipeline(PipelineHandle handle) {
    const auto it = pipelines_.find(handle.id);
    if (it != pipelines_.end()) {
        destroy(it->second);
        pipelines_.erase(it);
    }
}

const VulkanPipelineRecord* VulkanPipelineManager::find(PipelineHandle handle) const {
    const auto it = pipelines_.find(handle.id);
    return it != pipelines_.end() ? &it->second : nullptr;
}

} // namespace aurore::rhi
