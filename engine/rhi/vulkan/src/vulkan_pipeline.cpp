#include "vulkan_pipeline.hpp"

#include <array>
#include <stdexcept>

#include "vulkan_vertex_input.hpp"

namespace aurore::rhi {

namespace {

VkFormat to_vk_format(Format format) noexcept {
    switch (format) {
    case Format::Undefined:
        return VK_FORMAT_UNDEFINED;
    case Format::R8G8B8A8_UNORM:
        return VK_FORMAT_R8G8B8A8_UNORM;
    case Format::R8G8B8A8_SRGB:
        return VK_FORMAT_R8G8B8A8_SRGB;
    case Format::B8G8R8A8_UNORM:
        return VK_FORMAT_B8G8R8A8_UNORM;
    case Format::B8G8R8A8_SRGB:
        return VK_FORMAT_B8G8R8A8_SRGB;
    case Format::R32G32_SFLOAT:
        return VK_FORMAT_R32G32_SFLOAT;
    case Format::R32G32B32_SFLOAT:
        return VK_FORMAT_R32G32B32_SFLOAT;
    case Format::R32G32B32A32_SFLOAT:
        return VK_FORMAT_R32G32B32A32_SFLOAT;
    case Format::D32_SFLOAT:
        return VK_FORMAT_D32_SFLOAT;
    case Format::R32G32_UINT:
        return VK_FORMAT_R32G32_UINT;
    case Format::R16G16B16A16_SFLOAT:
        return VK_FORMAT_R16G16B16A16_SFLOAT;
    }
    return VK_FORMAT_UNDEFINED;
}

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

} // namespace

VulkanPipelineManager::VulkanPipelineManager(VkDevice device,
                                             VkDescriptorSetLayout bindless_set_layout,
                                             VkDescriptorSetLayout compute_job_set_layout,
                                             VkDescriptorSetLayout pass_input_set_layout)
    : device_(device), bindless_set_layout_(bindless_set_layout),
      compute_job_set_layout_(compute_job_set_layout),
      pass_input_set_layout_(pass_input_set_layout) {}

VulkanPipelineManager::~VulkanPipelineManager() {
    for (auto& [id, record] : pipelines_) {
        if (record.pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, record.pipeline, nullptr);
        }
        if (record.layout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device_, record.layout, nullptr);
        }
    }
    pipelines_.clear();
}

VulkanPipelineManager::VulkanPipelineManager(VulkanPipelineManager&& other) noexcept
    : device_(other.device_), bindless_set_layout_(other.bindless_set_layout_),
      compute_job_set_layout_(other.compute_job_set_layout_),
      pass_input_set_layout_(other.pass_input_set_layout_),
      next_pipeline_id_(other.next_pipeline_id_), pipelines_(std::move(other.pipelines_)) {
    other.device_ = VK_NULL_HANDLE;
}

VulkanPipelineManager& VulkanPipelineManager::operator=(VulkanPipelineManager&& other) noexcept {
    if (this != &other) {
        this->~VulkanPipelineManager();
        device_ = other.device_;
        bindless_set_layout_ = other.bindless_set_layout_;
        compute_job_set_layout_ = other.compute_job_set_layout_;
        pass_input_set_layout_ = other.pass_input_set_layout_;
        next_pipeline_id_ = other.next_pipeline_id_;
        pipelines_ = std::move(other.pipelines_);
        other.device_ = VK_NULL_HANDLE;
    }
    return *this;
}

VkShaderModule VulkanPipelineManager::create_shader_module(std::span<const std::uint8_t> spirv) {
    VkShaderModuleCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    create_info.codeSize = spirv.size();
    create_info.pCode = reinterpret_cast<const uint32_t*>(spirv.data());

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
    const uint32_t color_attachment_count = desc.depth_only ? 0U : (has_auxiliary ? 2U : 1U);
    VkShaderModule vert_module = create_shader_module(desc.vertex_shader.spirv);
    // Spec 0009 T006: a depth-only pipeline may have no fragment shader
    // at all (a pure depth pass has nothing to write color output).
    // Only create/bind a fragment stage when SPIR-V was actually
    // provided — every existing call site provides a non-empty
    // fragment_shader.spirv, so this is unaffected for them.
    const bool has_fragment_shader = !desc.fragment_shader.spirv.empty();
    VkShaderModule frag_module = VK_NULL_HANDLE;
    if (has_fragment_shader) {
        frag_module = create_shader_module(desc.fragment_shader.spirv);
    }

    std::vector<VkPipelineShaderStageCreateInfo> shader_stages;
    VkPipelineShaderStageCreateInfo vert_stage{};
    vert_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vert_stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vert_stage.module = vert_module;
    vert_stage.pName = desc.vertex_shader.entry_point.c_str();
    shader_stages.push_back(vert_stage);

    if (has_fragment_shader) {
        VkPipelineShaderStageCreateInfo frag_stage{};
        frag_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        frag_stage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        frag_stage.module = frag_module;
        frag_stage.pName = desc.fragment_shader.entry_point.c_str();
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

    // Pipeline Layout: set 0 is the single global bindless descriptor set
    // (T003, may be VK_NULL_HANDLE for pipelines that don't need it, e.g.
    // the M2 triangle demo — harmless to include unconditionally). Push
    // constant layout (used by M3's textured_mesh shaders, see spec 0003
    // R6/R7; extended by spec 0006 T004 with material_index, spec 0007
    // T002 with camera_position, spec 0008 T010 with camera_forward/
    // screen dimensions/near/far for the fragment shader's per-cluster
    // light lookup):
    //   offset  0, size 64: mat4 view_projection
    //   offset 64, size  4: uint32 bindless_texture_index
    //   offset 68, size  4: uint32 material_index (spec 0006 — indexes
    //                        the material parameter storage buffer, set 0
    //                        binding 1; kInvalidBindlessIndex-style
    //                        "no material" sentinel is the caller's
    //                        convention, not enforced here)
    //   offset 72, size  8: padding
    //   offset 80, size 12: float3 camera_position (spec 0007 — world-
    //                        space eye position for the BRDF's view
    //                        vector; vec3 has 16-byte base alignment
    //                        under push-constant/std430 rules, hence
    //                        starting at the next 16-byte boundary after
    //                        offset 72 rather than immediately after)
    //   offset 92, size  4: padding
    //   offset 96, size 12: float3 camera_forward (spec 0008 — world-
    //                        space view direction, used to reconstruct
    //                        view-space depth for cluster lookup without
    //                        needing the full view matrix in the
    //                        fragment shader)
    //   offset 108, size 4: float screen_width
    //   offset 112, size 4: float screen_height
    //   offset 116, size 4: float near_plane
    //   offset 120, size 4: float far_plane
    //   offset 124, size 4: padding (round up to 16-byte alignment)
    //   total: 128 bytes — exactly the guaranteed minimum; no further
    //   headroom remains for future push-constant fields (a small
    //   uniform buffer would be needed instead, mirroring spec 0008's
    //   own LightParams -> storage buffer precedent).
    struct PushConstants {
        float view_projection[16];
        std::uint32_t bindless_texture_index;
        std::uint32_t material_index;
        std::uint32_t _padding[2];
        float camera_position[3];
        float _padding2;
        float camera_forward[3];
        float screen_width;
        float screen_height;
        float near_plane;
        float far_plane;
        float _padding3;
    };
    static_assert(sizeof(PushConstants) == 128);

    VkPushConstantRange push_constant_range{};
    push_constant_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    push_constant_range.offset = 0;
    push_constant_range.size = sizeof(PushConstants);

    // Set kPassInputDescriptorSet (0036:T001) is the pass-input set that only
    // CommandList::bind_pass_inputs binds; a shader that declares nothing in set 1 is unaffected,
    // and every graphics layout sharing set 0 and the push-constant range keeps set 0 bound.
    const std::array<VkDescriptorSetLayout, 2> set_layouts{bindless_set_layout_,
                                                           pass_input_set_layout_};
    VkPipelineLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    if (bindless_set_layout_ != VK_NULL_HANDLE) {
        layout_info.setLayoutCount = pass_input_set_layout_ != VK_NULL_HANDLE ? 2U : 1U;
        layout_info.pSetLayouts = set_layouts.data();
    }
    layout_info.pushConstantRangeCount = 1;
    layout_info.pPushConstantRanges = &push_constant_range;

    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreatePipelineLayout(device_, &layout_info, nullptr, &pipeline_layout));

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
    pipeline_create_info.layout = pipeline_layout;
    pipeline_create_info.renderPass = VK_NULL_HANDLE; // Dynamic rendering!

    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipeline_create_info, nullptr,
                                       &pipeline));

    // Clean up shader modules
    vkDestroyShaderModule(device_, vert_module, nullptr);
    vkDestroyShaderModule(device_, frag_module, nullptr);

    const uint64_t id = next_pipeline_id_++;
    pipelines_.emplace(id, VulkanPipelineRecord{
                               .pipeline = pipeline,
                               .layout = pipeline_layout,
                               .is_compute = false,
                           });

    AURORE_LOG_INFO("RHI",
                    "Graphics pipeline created (dynamic rendering, format={}, depth_only={}).",
                    static_cast<int>(color_format), desc.depth_only);

    return PipelineHandle{.id = id};
}

PipelineHandle VulkanPipelineManager::create_compute_pipeline(const ComputePipelineDesc& desc) {
    VkShaderModule compute_module = create_shader_module(desc.compute_shader.spirv);

    VkPipelineShaderStageCreateInfo shader_stage{};
    shader_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shader_stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    shader_stage.module = compute_module;
    shader_stage.pName = desc.compute_shader.entry_point.c_str();

    // Reuses the same set-0 bindless descriptor set layout graphics
    // pipelines already bind (spec 0008 plan.md's "Architecture
    // approval gate" — the light-culling compute pass only needs
    // bindings already declared there). Push constant range sized per
    // desc.push_constant_size (0 = none) — added when T008's culling
    // shader turned out to need per-frame camera data, not anticipated
    // when this method was first written (T005).
    VkPushConstantRange compute_push_constant_range{};
    compute_push_constant_range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    compute_push_constant_range.offset = 0;
    compute_push_constant_range.size = desc.push_constant_size;

    // Set 0 is the bindless set; set kComputeJobDescriptorSet (0024:T001a) is the compute-job set
    // that only a running Device::run_compute_job binds. A shader that declares nothing in set 1
    // (the light-culling pass) is unaffected by its presence in the layout.
    std::array<VkDescriptorSetLayout, 2> set_layouts{bindless_set_layout_, compute_job_set_layout_};
    VkPipelineLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    if (bindless_set_layout_ != VK_NULL_HANDLE) {
        layout_info.setLayoutCount = compute_job_set_layout_ != VK_NULL_HANDLE ? 2U : 1U;
        layout_info.pSetLayouts = set_layouts.data();
    }
    if (desc.push_constant_size > 0) {
        layout_info.pushConstantRangeCount = 1;
        layout_info.pPushConstantRanges = &compute_push_constant_range;
    }

    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreatePipelineLayout(device_, &layout_info, nullptr, &pipeline_layout));

    VkComputePipelineCreateInfo pipeline_create_info{};
    pipeline_create_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipeline_create_info.stage = shader_stage;
    pipeline_create_info.layout = pipeline_layout;

    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipeline_create_info, nullptr,
                                      &pipeline));

    vkDestroyShaderModule(device_, compute_module, nullptr);

    const uint64_t id = next_pipeline_id_++;
    pipelines_.emplace(id, VulkanPipelineRecord{
                               .pipeline = pipeline,
                               .layout = pipeline_layout,
                               .is_compute = true,
                           });

    AURORE_LOG_INFO("RHI", "Compute pipeline created.");

    return PipelineHandle{.id = id};
}

void VulkanPipelineManager::destroy_pipeline(PipelineHandle handle) {
    auto it = pipelines_.find(handle.id);
    if (it != pipelines_.end()) {
        vkDestroyPipeline(device_, it->second.pipeline, nullptr);
        vkDestroyPipelineLayout(device_, it->second.layout, nullptr);
        pipelines_.erase(it);
    }
}

VkPipeline VulkanPipelineManager::get_pipeline(PipelineHandle handle) const {
    auto it = pipelines_.find(handle.id);
    return it != pipelines_.end() ? it->second.pipeline : VK_NULL_HANDLE;
}

VkPipelineLayout VulkanPipelineManager::get_pipeline_layout(PipelineHandle handle) const {
    auto it = pipelines_.find(handle.id);
    return it != pipelines_.end() ? it->second.layout : VK_NULL_HANDLE;
}

bool VulkanPipelineManager::is_compute_pipeline(PipelineHandle handle) const {
    auto it = pipelines_.find(handle.id);
    return it != pipelines_.end() && it->second.is_compute;
}

} // namespace aurore::rhi
