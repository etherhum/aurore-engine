#include "viewport_panel.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/rhi/vulkan_native_handles.hpp>
#include <aurore/scene/world_transform.hpp>

#include <algorithm>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <imgui_impl_vulkan.h>

#include "gizmo.hpp"

namespace aurore::editor {

namespace {
// Matches shaders/scene_demo.vert.slang / .frag.slang's shared push
// constants exactly (reused unmodified - this milestone needs no new
// shader, mirrors samples/scene_demo's identical struct).
struct PushConstants {
    float model_view_projection[16];
    float color[4];
};
} // namespace

ViewportPanel::ViewportPanel(rhi::Device& device, rhi::PipelineHandle pipeline,
                             assets::AssetManager& asset_manager)
    : device_(device), pipeline_(pipeline), asset_manager_(asset_manager) {}

ViewportPanel::~ViewportPanel() {
    destroy_images();
}

void ViewportPanel::destroy_images() {
    if (texture_id_ == VK_NULL_HANDLE && !color_image_.valid() && !depth_image_.valid()) {
        return;
    }
    // The device has up to 2 frames in flight (VulkanFrameContext) - an
    // in-flight command buffer may still reference this panel's old
    // color image's descriptor set (ImGui_ImplVulkan_RemoveTexture) or
    // sample/write the images themselves. Recreating on every panel
    // resize (including the first few frames while ImGui's dockspace
    // layout is still settling, spec 0012 T003) makes this a real,
    // not just theoretical, race - wait for the GPU to finish with
    // everything before freeing.
    device_.wait_idle();

    if (texture_id_ != VK_NULL_HANDLE) {
        ImGui_ImplVulkan_RemoveTexture(texture_id_);
        texture_id_ = VK_NULL_HANDLE;
    }
    if (color_image_.valid()) {
        device_.destroy_image(color_image_);
        color_image_ = rhi::ImageHandle{};
    }
    if (depth_image_.valid()) {
        device_.destroy_image(depth_image_);
        depth_image_ = rhi::ImageHandle{};
    }
}

void ViewportPanel::recreate_images(int width, int height) {
    destroy_images();

    rhi::ImageDesc color_desc{};
    color_desc.width = static_cast<std::uint32_t>(width);
    color_desc.height = static_cast<std::uint32_t>(height);
    color_desc.format = rhi::Format::R8G8B8A8_UNORM;
    color_desc.usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled;
    color_desc.memory = rhi::MemoryUsage::GpuOnly;
    color_image_ = device_.create_image(color_desc);

    rhi::ImageDesc depth_desc{};
    depth_desc.width = static_cast<std::uint32_t>(width);
    depth_desc.height = static_cast<std::uint32_t>(height);
    depth_desc.format = rhi::Format::D32_SFLOAT;
    depth_desc.usage = rhi::ImageUsage::DepthStencilAttachment;
    depth_desc.memory = rhi::MemoryUsage::GpuOnly;
    depth_image_ = device_.create_image(depth_desc);

    const VkImageView color_view = rhi::vulkan::image_view_handle(device_, color_image_);
    texture_id_ = ImGui_ImplVulkan_AddTexture(color_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    width_ = width;
    height_ = height;
    // Freshly created images are in ResourceState::Undefined - render()
    // must transition from there on its first call after (re)creation.
    color_needs_attachment_transition_ = true;
}

void ViewportPanel::draw_panel(scene::Scene& current_scene, ecs::Entity selected,
                               const core::Mat4& view, const core::Mat4& projection) {
    // Pre-existing gap (found during T004 manual verification, unrelated
    // to the gizmo itself): with no saved imgui.ini layout, this window
    // has no explicit size hint, so on its very first appearance ImGui
    // auto-fits it to its content - which is empty on frame 1 (no
    // texture_id_ yet, below), permanently collapsing the window to a
    // few pixels since auto-fit only applies once. ImGuiCond_FirstUseEver
    // gives a sane default that a real saved layout (or a user resize)
    // still overrides on subsequent runs.
    ImGui::SetNextWindowSize(ImVec2(1024.0F, 768.0F), ImGuiCond_FirstUseEver);
    ImGui::Begin("Viewport");
    is_hovered_ = ImGui::IsWindowHovered();

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const int want_width = std::max(1, static_cast<int>(avail.x));
    const int want_height = std::max(1, static_cast<int>(avail.y));
    if (want_width != width_ || want_height != height_) {
        recreate_images(want_width, want_height);
    }

    if (texture_id_ != VK_NULL_HANDLE) {
        ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture_id_)),
                     ImVec2(static_cast<float>(width_), static_cast<float>(height_)));

        // The gizmo must be drawn while this window is still current
        // (ImGuizmo::SetDrawlist() targets the current window) - scoped
        // to the image's own screen rect (ImGui::GetItemRect*()), not
        // the whole panel (which would include the title bar).
        const ImVec2 image_min = ImGui::GetItemRectMin();
        const ImVec2 image_size = ImGui::GetItemRectSize();
        draw_viewport_gizmo(current_scene, selected, view, projection, image_min.x, image_min.y,
                            image_size.x, image_size.y);
    }

    ImGui::End();
}

void ViewportPanel::render(rhi::CommandList& cmd, scene::Scene& current_scene,
                           const core::Mat4& view_projection) {
    if (!color_image_.valid()) {
        return; // panel not yet measured (e.g. first frame before draw_panel() has run once).
    }

    const rhi::ResourceState color_before = color_needs_attachment_transition_
                                                ? rhi::ResourceState::Undefined
                                                : rhi::ResourceState::ShaderReadOnly;
    cmd.transition_image(color_image_, color_before, rhi::ResourceState::ColorAttachmentWrite);
    cmd.transition_image(depth_image_,
                         color_needs_attachment_transition_
                             ? rhi::ResourceState::Undefined
                             : rhi::ResourceState::DepthAttachmentWrite,
                         rhi::ResourceState::DepthAttachmentWrite);
    color_needs_attachment_transition_ = false;

    const float clear_color[4] = {0.02F, 0.02F, 0.03F, 1.0F};
    cmd.begin_offscreen_rendering(color_image_, depth_image_, clear_color, 1.0F);
    cmd.bind_pipeline(pipeline_);

    for (auto [entity, transform, mesh_renderer, color_component] :
         ecs::View<ecs::Transform, ecs::MeshRenderer, DemoColor>(current_scene.registry())) {
        (void)transform;
        if (!current_scene.registry().has<scene::WorldTransform>(entity)) {
            continue;
        }

        // Resolves this entity's mesh AssetId to actual GPU buffers
        // (spec 0014-asset-pipeline-foundation T007 - mirrors M10 T009's
        // original buffer-id-resolution pattern). An id not yet loaded
        // this session (e.g. a Scene::load() referencing an asset never
        // explicitly load_mesh()'d) is a documented gap, not a crash -
        // skip drawing that entity and move on.
        const assets::MeshAsset* mesh_asset = asset_manager_.find(mesh_renderer.mesh);
        if (mesh_asset == nullptr) {
            continue;
        }

        const auto& world_transform = current_scene.registry().get<scene::WorldTransform>(entity);
        const core::Mat4 mvp = view_projection * world_transform.matrix;

        PushConstants push{};
        std::memcpy(push.model_view_projection, glm::value_ptr(mvp),
                    sizeof(push.model_view_projection));
        push.color[0] = color_component.r;
        push.color[1] = color_component.g;
        push.color[2] = color_component.b;
        push.color[3] = 1.0F;
        cmd.push_constants(pipeline_, &push, sizeof(push));
        cmd.bind_vertex_buffer(mesh_asset->vertex_buffer);
        cmd.bind_index_buffer(mesh_asset->index_buffer);
        cmd.draw_indexed(mesh_asset->index_count, mesh_renderer.first_index);
    }

    cmd.end_rendering();
    cmd.transition_image(color_image_, rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ShaderReadOnly);
}

} // namespace aurore::editor
