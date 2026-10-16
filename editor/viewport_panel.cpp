#include "viewport_panel.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/rhi/vulkan_native_handles.hpp>
#include <aurore/scene/world_transform.hpp>

#include <cmath>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <imgui_impl_vulkan.h>
#include <limits>
#include <optional>

#include "demo_color.hpp"
#include "edit_history.hpp"
#include "gizmo.hpp"

namespace aurore::editor {

namespace {
// Matches the editor-specific viewport vertex/fragment push constants.
struct PushConstants {
    float model_view_projection[16];
    float color[4];
    std::uint32_t entity_index;
    std::uint32_t entity_generation;
};
static_assert(sizeof(PushConstants) == 88);
} // namespace

ViewportPanel::ViewportPanel(rhi::Device& device, rhi::PipelineHandle pipeline,
                             assets::AssetManager& asset_manager)
    : device_(device), pipeline_(pipeline), asset_manager_(asset_manager) {}

ViewportPanel::~ViewportPanel() {
    destroy_images();
}

void ViewportPanel::destroy_images() {
    invalidate_picking();
    if (texture_id_ == VK_NULL_HANDLE && !color_image_.valid() && !depth_image_.valid() &&
        !id_image_.valid()) {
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
    if (id_image_.valid()) {
        device_.destroy_image(id_image_);
        id_image_ = rhi::ImageHandle{};
    }
    width_ = 0;
    height_ = 0;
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

    rhi::ImageDesc id_desc{};
    id_desc.width = static_cast<std::uint32_t>(width);
    id_desc.height = static_cast<std::uint32_t>(height);
    id_desc.format = rhi::Format::R32G32_UINT;
    id_desc.usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc;
    id_desc.memory = rhi::MemoryUsage::GpuOnly;
    id_image_ = device_.create_image(id_desc);

    const VkImageView color_view = rhi::vulkan::image_view_handle(device_, color_image_);
    texture_id_ = ImGui_ImplVulkan_AddTexture(color_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    width_ = width;
    height_ = height;
    // Freshly created images are in ResourceState::Undefined - render()
    // must transition from there on its first call after (re)creation.
    images_need_initial_transition_ = true;
    ++image_generation_;
}

void ViewportPanel::draw_panel(scene::Scene& current_scene, ecs::Entity selected,
                               const core::Mat4& view, const core::Mat4& projection,
                               EditHistory& history) {
    pick_request_.reset();
    // Pre-existing gap (found during T004 manual verification, unrelated
    // to the gizmo itself): with no saved imgui.ini layout, this window
    // has no explicit size hint, so on its very first appearance ImGui
    // auto-fits it to its content - which is empty on frame 1 (no
    // texture_id_ yet, below), permanently collapsing the window to a
    // few pixels since auto-fit only applies once. ImGuiCond_FirstUseEver
    // gives a sane default that a real saved layout (or a user resize)
    // still overrides on subsequent runs.
    ImGui::SetNextWindowSize(ImVec2(1024.0F, 768.0F), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Viewport")) {
        is_hovered_ = false;
        invalidate_picking();
        ImGui::End();
        return;
    }
    is_hovered_ = ImGui::IsWindowHovered();

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (!std::isfinite(avail.x) || !std::isfinite(avail.y) || avail.x < 1.0F || avail.y < 1.0F ||
        static_cast<double>(avail.x) > static_cast<double>(std::numeric_limits<int>::max()) ||
        static_cast<double>(avail.y) > static_cast<double>(std::numeric_limits<int>::max())) {
        is_hovered_ = false;
        invalidate_picking();
        ImGui::End();
        return;
    }
    const int want_width = static_cast<int>(avail.x);
    const int want_height = static_cast<int>(avail.y);
    if (want_width != width_ || want_height != height_) {
        recreate_images(want_width, want_height);
    }

    if (texture_id_ != VK_NULL_HANDLE) {
        ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture_id_)),
                     ImVec2(static_cast<float>(width_), static_cast<float>(height_)));

        ViewportImageRegion image{
            .min = {.x = ImGui::GetItemRectMin().x, .y = ImGui::GetItemRectMin().y},
            .max = {.x = ImGui::GetItemRectMax().x, .y = ImGui::GetItemRectMax().y},
            .width = static_cast<std::uint32_t>(width_),
            .height = static_cast<std::uint32_t>(height_),
            .visible = ImGui::IsItemVisible(),
        };
        if (!viewport_image_available(image)) {
            image.visible = false;
        }
        // Default-flag hover keeps ImGui's popup, active-widget (including resize
        // grips/splitters) and overlapping-window blocking; read it directly after
        // the image item and before the gizmo adds anything.
        const bool image_item_hovered = image.visible && ImGui::IsItemHovered();
        if (!image.visible || !same_viewport_image(image_region_, image)) {
            invalidate_picking();
        }
        image_region_ = image;

        // The gizmo must be drawn while this window is still current
        // (ImGuizmo::SetDrawlist() targets the current window) - scoped
        // to the image's own screen rect (ImGui::GetItemRect*()), not
        // the whole panel (which would include the title bar).
        bool gizmo_owns_pointer = false;
        if (image.visible) {
            const ImVec2 image_size = ImGui::GetItemRectSize();
            gizmo_owns_pointer =
                draw_viewport_gizmo(current_scene, selected, view, projection, image.min.x,
                                    image.min.y, image_size.x, image_size.y, history);
        }

        const ImGuiIO& io = ImGui::GetIO();
        pick_request_ = admit_viewport_pick(
            image, ViewportPickInput{
                       .left_pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left, false),
                       .press_position = {.x = io.MouseClickedPos[ImGuiMouseButton_Left].x,
                                          .y = io.MouseClickedPos[ImGuiMouseButton_Left].y},
                       .image_item_hovered = image_item_hovered,
                       .drag_drop_active = ImGui::GetDragDropPayload() != nullptr,
                       .right_down = ImGui::IsMouseDown(ImGuiMouseButton_Right),
                       .middle_down = ImGui::IsMouseDown(ImGuiMouseButton_Middle),
                       .wheel_active = io.MouseWheel != 0.0F || io.MouseWheelH != 0.0F,
                       .gizmo_owns_pointer = gizmo_owns_pointer,
                   });
    } else {
        invalidate_picking();
    }

    ImGui::End();
}

void ViewportPanel::render(rhi::CommandList& cmd, scene::Scene& current_scene,
                           const core::Mat4& view, const core::Mat4& projection,
                           std::uint64_t scene_epoch) {
    // The previous snapshot cannot describe pixels after this pass overwrites
    // them, even while this new recording is not yet a submitted frame.
    submitted_frame_.reset();
    candidate_frame_.reset();
    if (!viewport_image_available(image_region_) || !color_image_.valid() ||
        !depth_image_.valid() || !id_image_.valid()) {
        return;
    }

    const rhi::ResourceState color_before = images_need_initial_transition_
                                                ? rhi::ResourceState::Undefined
                                                : rhi::ResourceState::ShaderReadOnly;
    cmd.transition_image(color_image_, color_before, rhi::ResourceState::ColorAttachmentWrite);
    cmd.transition_image(depth_image_,
                         images_need_initial_transition_ ? rhi::ResourceState::Undefined
                                                         : rhi::ResourceState::DepthAttachmentWrite,
                         rhi::ResourceState::DepthAttachmentWrite);
    cmd.transition_image(id_image_,
                         images_need_initial_transition_ ? rhi::ResourceState::Undefined
                                                         : rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ColorAttachmentWrite);
    images_need_initial_transition_ = false;

    const rhi::OffscreenRenderingDesc rendering{
        .color_image = color_image_,
        .depth_image = depth_image_,
        .clear_color = {0.02F, 0.02F, 0.03F, 1.0F},
        .auxiliary_color_image = id_image_,
        .auxiliary_clear_color = {ecs::kNullEntity.index, ecs::kNullEntity.generation, 0, 0},
    };
    cmd.begin_offscreen_rendering(rendering);
    cmd.bind_pipeline(pipeline_);
    const core::Mat4 view_projection = projection * view;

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
        // An imported model draws the sub-mesh whose range starts at first_index; a reference
        // that selects none draws nothing (ADR-0019), never a different range.
        const std::optional<assets::SubMesh> sub_mesh =
            assets::find_sub_mesh(*mesh_asset, mesh_renderer.first_index);
        if (!sub_mesh) {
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
        push.entity_index = entity.index;
        push.entity_generation = entity.generation;
        cmd.push_constants(pipeline_, &push, sizeof(push));
        cmd.bind_vertex_buffer(mesh_asset->vertex_buffer);
        cmd.bind_index_buffer(mesh_asset->index_buffer);
        cmd.draw_indexed(sub_mesh->index_count, sub_mesh->first_index);
    }

    cmd.end_rendering();
    cmd.transition_image(color_image_, rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ShaderReadOnly);

    candidate_frame_ = ViewportFrame{
        .scene_epoch = scene_epoch,
        .image_generation = image_generation_,
        .serial = ++frame_serial_,
        .image = image_region_,
        .view = view,
        .projection = projection,
    };
}

void ViewportPanel::finish_frame(bool submitted) {
    if (submitted && candidate_frame_ && viewport_image_available(image_region_) &&
        candidate_frame_->image_generation == image_generation_ &&
        candidate_frame_->serial == frame_serial_ &&
        same_viewport_image(candidate_frame_->image, image_region_) &&
        image_region_.width == static_cast<std::uint32_t>(width_) &&
        image_region_.height == static_cast<std::uint32_t>(height_) && id_image_.valid()) {
        submitted_frame_ = candidate_frame_;
    } else {
        submitted_frame_.reset();
    }
    candidate_frame_.reset();
}

void ViewportPanel::invalidate_picking() noexcept {
    submitted_frame_.reset();
    candidate_frame_.reset();
    image_region_ = ViewportImageRegion{};
}

std::optional<ecs::Entity> ViewportPanel::read_pixel(std::uint32_t x, std::uint32_t y,
                                                     std::uint64_t current_scene_epoch) {
    if (!submitted_frame_ || candidate_frame_ || !viewport_image_available(image_region_) ||
        !id_image_.valid() || submitted_frame_->scene_epoch != current_scene_epoch ||
        submitted_frame_->image_generation != image_generation_ ||
        submitted_frame_->serial != frame_serial_ ||
        !same_viewport_image(submitted_frame_->image, image_region_) ||
        image_region_.width != static_cast<std::uint32_t>(width_) ||
        image_region_.height != static_cast<std::uint32_t>(height_) || x >= image_region_.width ||
        y >= image_region_.height) {
        return std::nullopt;
    }

    // The backend exclusively owns the transfer round trip and recording guard.
    // Return the original words, including live {0,0} and typed null; never
    // reconstruct a generation from the Registry currently occupying a slot.
    const auto pixel = device_.read_image_pixel_uint2_sync(id_image_, x, y);
    if (!pixel) {
        return std::nullopt;
    }
    return ecs::Entity{(*pixel)[0], (*pixel)[1]};
}

} // namespace aurore::editor
