#include "viewport_panel.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/rhi/vulkan_native_handles.hpp>
#include <aurore/world/physics_eligibility.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <cstring>
#include <format>
#include <imgui_impl_vulkan.h>
#include <optional>
#include <string>
#include <utility>

#include "collider_outline.hpp"
#include "edit_history.hpp"
#include "gizmo.hpp"
#include "gpu_timing.hpp"
#include "physics_authoring.hpp"
#include "play_mode_style.hpp"

namespace aurore::editor {

ViewportPanel::ViewportPanel(rhi::Device& device, ViewMode mode,
                             std::optional<RenderSize> render_size)
    : device_(device), mode_(mode), render_size_(render_size) {}

ViewportPanel::~ViewportPanel() {
    destroy_images();
}

void ViewportPanel::destroy_images() {
    invalidate_picking();
    if (texture_id_ == VK_NULL_HANDLE && !color_image_.valid() && !id_image_.valid()) {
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
    color_desc.format = kViewportColorFormat;
    color_desc.usage =
        rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled | rhi::ImageUsage::TransferSrc;
    color_desc.memory = rhi::MemoryUsage::GpuOnly;
    color_image_ = device_.create_image(color_desc);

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

namespace {

// Draw-list only, so the timings neither resize the render target nor claim
// pointer input from the viewport. The caller already clips to the image.
void draw_gpu_timings(ImDrawList& draw, const ViewportImageRegion& image,
                      std::span<const rhi::GpuPassTiming> passes) {
    const auto rows = std::ranges::count_if(passes, show_gpu_pass);
    if (rows == 0) {
        return;
    }
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float pad = ImGui::GetStyle().WindowPadding.x;
    const float right = image.max.x - 2.0F * pad;
    const float left = right - ImGui::CalcTextSize("Multiple scattering    000.000").x;
    float y = image.min.y + 2.0F * pad;
    const float bottom = y + line * (static_cast<float>(rows) + 1.0F);
    draw.AddRectFilled({left - pad, y - pad}, {right + pad, bottom + pad},
                       IM_COL32(12, 16, 23, 212), ImGui::GetStyle().FrameRounding);
    const auto row = [&](const char* name, const char* value, ImU32 color) {
        draw.AddText({left, y}, color, name);
        draw.AddText({right - ImGui::CalcTextSize(value).x, y}, color, value);
        y += line;
    };
    row("GPU pass", "ms", IM_COL32(124, 208, 245, 255));
    for (const auto& pass : passes) {
        if (show_gpu_pass(pass)) {
            row(pass.name.c_str(), gpu_duration(pass).c_str(), IM_COL32_WHITE);
        }
    }
}

constexpr float kMarkerRadius = 9.0F;
constexpr ImU32 kMarkerGround = IM_COL32(110, 220, 130, 255);
constexpr ImU32 kMarkerAir = IM_COL32(240, 190, 90, 255);
constexpr ImU32 kMarkerNone = IM_COL32(235, 100, 90, 255);

// The hover marker of a dragged mesh (ADR-0022 section 5): a ring at the cursor, which is where
// the drop ray passes, coloured by the branch of the rule that decides the position, with the
// position as text. No ghost mesh.
void draw_drop_marker(ViewportPoint cursor, const std::optional<DropPoint>& drop) {
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    const ImVec2 center(cursor.x, cursor.y);
    const ImU32 color = !drop ? kMarkerNone : (drop->on_ground ? kMarkerGround : kMarkerAir);
    draw_list->AddCircle(center, kMarkerRadius, color, 24, 2.0F);
    draw_list->AddCircleFilled(center, 2.0F, color);
    const std::string text =
        !drop ? std::string("cannot place here")
              : std::format("{} ({:.2f}, {:.2f}, {:.2f})", drop->on_ground ? "ground" : "in air",
                            drop->position.x, drop->position.y, drop->position.z);
    draw_list->AddText(ImVec2(center.x + kMarkerRadius + 4.0F, center.y - 2.0F * kMarkerRadius),
                       color, text.c_str());
}

constexpr ImU32 kColliderEligible = IM_COL32(80, 220, 120, 255);
// The terrain brush outline (0037:T003a).
constexpr ImU32 kTerrainBrushColor = IM_COL32(255, 255, 255, 220);
constexpr float kTerrainBrushThickness = 2.0F;
constexpr ImU32 kColliderIneligible = IM_COL32(255, 176, 40, 255);
constexpr float kColliderLineThickness = 1.5F;

// One collider's outline on the image: green when the entity becomes a physics body, amber when
// it does not (the Inspector says why). No depth test (ADR-0025 section 8).
void draw_collider_outline(ImDrawList& draw_list, ecs::Registry& registry, ecs::Entity entity,
                           const core::Mat4& view, const core::Mat4& projection,
                           const OutlineRect& rect) {
    if (!registry.valid(entity) || !registry.has<world::Collider>(entity) ||
        !registry.has<world::WorldTransform>(entity)) {
        return;
    }
    const ColliderPose pose = collider_pose(registry.get<world::WorldTransform>(entity).matrix);
    const ImU32 color =
        world::classify_physics_body(registry, entity) ? kColliderEligible : kColliderIneligible;
    for (const WorldSegment& segment :
         collider_outline_segments(registry.get<world::Collider>(entity), pose)) {
        if (const auto line = project_outline_segment(segment, view, projection, rect)) {
            draw_list.AddLine(ImVec2(line->ax, line->ay), ImVec2(line->bx, line->by), color,
                              kColliderLineThickness);
        }
    }
}

// The character's capsule outline (ADR-0028 section 4), beside the collider outlines and with
// their colours: green for the character Play uses, amber when Play does not use it (the
// Inspector says why). Upright at the entity's world position, which is the feet.
void draw_character_outline(ImDrawList& draw_list, ecs::Registry& registry, ecs::Entity entity,
                            const core::Mat4& view, const core::Mat4& projection,
                            const OutlineRect& rect) {
    if (!registry.valid(entity) || !registry.has<world::CharacterController>(entity) ||
        !registry.has<world::WorldTransform>(entity)) {
        return;
    }
    const core::Vec3 feet =
        collider_pose(registry.get<world::WorldTransform>(entity).matrix).position;
    const ImU32 color = character_status_message(registry, entity).has_value() ? kColliderIneligible
                                                                               : kColliderEligible;
    for (const WorldSegment& segment :
         character_outline_segments(registry.get<world::CharacterController>(entity), feet)) {
        if (const auto line = project_outline_segment(segment, view, projection, rect)) {
            draw_list.AddLine(ImVec2(line->ax, line->ay), ImVec2(line->bx, line->by), color,
                              kColliderLineThickness);
        }
    }
}

} // namespace

std::optional<DropPoint> ViewportPanel::drop_point_at(ViewportPoint cursor) const noexcept {
    if (!submitted_frame_ || !viewport_image_available(image_region_) ||
        !same_viewport_image(submitted_frame_->image, image_region_)) {
        return std::nullopt;
    }
    return viewport_drop_point(submitted_frame_->image, cursor, submitted_frame_->view,
                               submitted_frame_->projection, submitted_frame_->orbit_distance);
}

void ViewportPanel::handle_asset_drop() {
    if (!ImGui::BeginDragDropTarget()) {
        return;
    }
    // Peek at the payload while it hovers (the marker) and take it on the release; accepting
    // only a mesh or material by value keeps a texture payload undelivered.
    const ImGuiPayload* current = ImGui::GetDragDropPayload();
    if (current != nullptr && current->IsDataType(kAssetPayloadType) &&
        current->DataSize == static_cast<int>(sizeof(AssetPayload))) {
        AssetPayload asset;
        std::memcpy(&asset, current->Data, sizeof(asset));
        if (viewport_accepts_asset(asset.kind)) {
            const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(kAssetPayloadType, ImGuiDragDropFlags_AcceptPeekOnly);
            if (payload != nullptr) {
                const ImVec2 mouse = ImGui::GetMousePos();
                const ViewportPoint cursor{.x = mouse.x, .y = mouse.y};
                if (payload->IsDelivery()) {
                    drop_request_ =
                        AssetDropRequest{.id = asset.id, .kind = asset.kind, .cursor = cursor};
                } else if (asset.kind == assets::AssetKind::Mesh) {
                    draw_drop_marker(cursor, drop_point_at(cursor));
                }
            }
        }
    }
    ImGui::EndDragDropTarget();
}

void ViewportPanel::draw_panel(scene_io::Scene& current_scene, ecs::Entity selected,
                               const core::Mat4& view, const core::Mat4& projection,
                               EditHistory& history, bool show_all_colliders, EditorMode mode,
                               const TerrainToolView& terrain_tool) {
    pick_request_.reset();
    drop_request_.reset();
    terrain_pointer_.reset();
    if (!terrain_tool.active) {
        terrain_drag_ = false;
    }
    // Pre-existing gap (found during T004 manual verification, unrelated
    // to the gizmo itself): with no saved imgui.ini layout, this window
    // has no explicit size hint, so on its very first appearance ImGui
    // auto-fits it to its content - which is empty on frame 1 (no
    // texture_id_ yet, below), permanently collapsing the window to a
    // few pixels since auto-fit only applies once. ImGuiCond_FirstUseEver
    // gives a sane default that a real saved layout (or a user resize)
    // still overrides on subsequent runs.
    ImGui::SetNextWindowSize(ImVec2(1024.0F, 768.0F), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(title())) {
        is_hovered_ = false;
        terrain_drag_ = false;
        invalidate_picking();
        ImGui::End();
        return;
    }
    // While a payload is dragged the source row is the active item, which blocks the default
    // window hover; the drop target must still make this view the one that renders.
    const ImGuiPayload* dragged = ImGui::GetDragDropPayload();
    const bool asset_drag = dragged != nullptr && dragged->IsDataType(kAssetPayloadType);
    is_hovered_ = ImGui::IsWindowHovered(asset_drag ? ImGuiHoveredFlags_AllowWhenBlockedByActiveItem
                                                    : ImGuiHoveredFlags_None);

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const auto layout = viewport_layout({avail.x, avail.y}, render_size_);
    if (!layout) {
        is_hovered_ = false;
        terrain_drag_ = false;
        invalidate_picking();
        ImGui::End();
        return;
    }
    if (layout->render.width != width_ || layout->render.height != height_) {
        recreate_images(layout->render.width, layout->render.height);
    }

    if (texture_id_ != VK_NULL_HANDLE) {
        if (render_size_) {
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(
                ImVec2(origin.x + layout->offset.x, origin.y + layout->offset.y));
        }
        ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture_id_)),
                     ImVec2(layout->display.x, layout->display.y));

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
        if (render_size_) {
            // Exclude the margins from camera input without taking ownership
            // of hover from a dragged asset.
            is_hovered_ =
                is_hovered_ && image.visible &&
                ImGui::IsItemHovered(asset_drag ? ImGuiHoveredFlags_AllowWhenBlockedByActiveItem
                                                : ImGuiHoveredFlags_None);
        }
        if (!image.visible || !same_viewport_image(image_region_, image)) {
            invalidate_picking();
        }
        image_region_ = image;
        // The asset drop target comes right after the image item, before the gizmo adds items.
        if (image.visible) {
            handle_asset_drop();
        }

        // The collider and character outlines: draw-list lines only (no item), below the gizmo and
        // clipped to the image, so hover, picking and the drop target are unchanged.
        if (image.visible) {
            const ImVec2 image_size = ImGui::GetItemRectSize();
            const OutlineRect rect{
                .x = image.min.x, .y = image.min.y, .width = image_size.x, .height = image_size.y};
            ImDrawList& draw_list = *ImGui::GetWindowDrawList();
            draw_list.PushClipRect(ImVec2(image.min.x, image.min.y),
                                   ImVec2(image.max.x, image.max.y), true);
            ecs::Registry& registry = current_scene.registry();
            if (show_all_colliders) {
                for (const auto& [entity, collider] : ecs::View<world::Collider>(registry)) {
                    static_cast<void>(collider);
                    draw_collider_outline(draw_list, registry, entity, view, projection, rect);
                }
                for (const auto& [entity, controller] :
                     ecs::View<world::CharacterController>(registry)) {
                    static_cast<void>(controller);
                    draw_character_outline(draw_list, registry, entity, view, projection, rect);
                }
            } else {
                draw_collider_outline(draw_list, registry, selected, view, projection, rect);
                draw_character_outline(draw_list, registry, selected, view, projection, rect);
            }
            // The terrain brush outline (0037:T003a): draw-list only, like the outlines.
            if (terrain_tool.active) {
                for (std::size_t i = 0; i + 1 < terrain_tool.brush_ring.size(); ++i) {
                    const WorldSegment segment{.a = terrain_tool.brush_ring[i],
                                               .b = terrain_tool.brush_ring[i + 1]};
                    if (const auto line =
                            project_outline_segment(segment, view, projection, rect)) {
                        draw_list.AddLine(ImVec2(line->ax, line->ay), ImVec2(line->bx, line->by),
                                          kTerrainBrushColor, kTerrainBrushThickness);
                    }
                }
            }
            // The Play indication: draw-list only, like the outlines.
            if (const char* label = editor_mode_label(mode)) {
                const ImU32 color = ImGui::ColorConvertFloat4ToU32(play_mode_color(mode));
                constexpr float kBorder = 3.0F;
                constexpr float kInset = kBorder * 0.5F;
                constexpr float kLabelMargin = 8.0F;
                draw_list.AddRect(ImVec2(image.min.x + kInset, image.min.y + kInset),
                                  ImVec2(image.max.x - kInset, image.max.y - kInset), color, 0.0F,
                                  0, kBorder);
                draw_list.AddText(ImVec2(image.min.x + kLabelMargin, image.min.y + kLabelMargin),
                                  color, label);
            }
            if (mode_ == ViewMode::Lit && submitted_frame_) {
                draw_gpu_timings(draw_list, image, device_.gpu_timings());
            }
            draw_list.PopClipRect();
        }

        // The gizmo must be drawn while this window is still current
        // (ImGuizmo::SetDrawlist() targets the current window) - scoped
        // to the image's own screen rect (ImGui::GetItemRect*()), not
        // the whole panel (which would include the title bar).
        bool gizmo_owns_pointer = false;
        if (image.visible && !terrain_tool.active) {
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
        // The terrain tool takes the admitted press instead of a pick (0037:T003a).
        if (terrain_tool.active) {
            const bool pressed = pick_request_.has_value();
            pick_request_.reset();
            terrain_drag_ = pressed || (terrain_drag_ && ImGui::IsMouseDown(ImGuiMouseButton_Left));
            std::optional<CursorRay> ray;
            if (image.visible && (image_item_hovered || terrain_drag_)) {
                ray = cursor_ray(image, ViewportPoint{.x = io.MousePos.x, .y = io.MousePos.y}, view,
                                 projection);
            }
            if (ray.has_value() || terrain_drag_) {
                terrain_pointer_ =
                    TerrainToolPointer{.ray = ray, .pressed = pressed, .down = terrain_drag_};
            }
        }
    } else {
        terrain_drag_ = false;
        invalidate_picking();
    }

    ImGui::End();
}

void ViewportPanel::render(rhi::CommandList& cmd, scene_renderer::SceneRenderer* renderer,
                           const core::Mat4& view, const core::Mat4& projection,
                           std::uint64_t scene_epoch, float orbit_distance) {
    // The previous snapshot cannot describe pixels after this pass overwrites
    // them, even while this new recording is not yet a submitted frame.
    submitted_frame_.reset();
    candidate_frame_.reset();
    if (!viewport_image_available(image_region_) || !color_image_.valid() || !id_image_.valid()) {
        return;
    }

    // Lit pre-passes (cascade shadows, clustered light culling) are outside any rendering
    // scope; the renderer owns the shadow-map and cluster-buffer synchronization (ADR-0020
    // section 2). The Viewport view is unlit and needs none of it.
    if (renderer != nullptr && mode_ == ViewMode::Lit) {
        renderer->record_prepasses(cmd);
    }

    const rhi::ResourceState color_before = images_need_initial_transition_
                                                ? rhi::ResourceState::Undefined
                                                : rhi::ResourceState::ShaderReadOnly;
    cmd.transition_image(id_image_,
                         images_need_initial_transition_ ? rhi::ResourceState::Undefined
                                                         : rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ColorAttachmentWrite);
    images_need_initial_transition_ = false;

    constexpr std::array<float, 4> kClearColor = {0.02F, 0.02F, 0.03F, 1.0F};
    const std::array<std::uint32_t, 4> id_clear = {ecs::kNullEntity.index,
                                                   ecs::kNullEntity.generation, 0, 0};
    // The scene pass renders into the renderer's own HDR and depth targets and this panel's id
    // target (0036:T001); the post pass then resolves it into the colour image. Without a renderer
    // the colour and id images are only cleared.
    if (renderer != nullptr) {
        renderer->record_scene(cmd,
                               scene_renderer::ScenePassTargets{
                                   .entity_id = id_image_,
                                   .entity_id_clear = id_clear,
                                   .clear_color = {kClearColor[0], kClearColor[1], kClearColor[2]},
                               });
    }
    cmd.transition_image(color_image_, color_before, rhi::ResourceState::ColorAttachmentWrite);
    rhi::OffscreenRenderingDesc rendering{.color_image = color_image_, .clear_color = kClearColor};
    if (renderer == nullptr) {
        rendering.auxiliary_color_image = id_image_;
        rendering.auxiliary_clear_color = id_clear;
    }
    cmd.begin_offscreen_rendering(rendering);
    if (renderer != nullptr) {
        renderer->draw_post(cmd);
    }
    cmd.end_rendering();
    cmd.transition_image(color_image_, rhi::ResourceState::ColorAttachmentWrite,
                         rhi::ResourceState::ShaderReadOnly);

    if (renderer == nullptr) {
        return; // cleared only: nothing a click could pick
    }
    candidate_frame_ = ViewportFrame{
        .scene_epoch = scene_epoch,
        .image_generation = image_generation_,
        .serial = ++frame_serial_,
        .image = image_region_,
        .view = view,
        .projection = projection,
        .orbit_distance = orbit_distance,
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

std::optional<CapturedView> ViewportPanel::capture_view() const {
    // finish_frame publishes only the rendered view, never a clear-only panel.
    if (!submitted_frame_ || candidate_frame_ || !color_image_.valid()) {
        return std::nullopt;
    }
    const auto& image = submitted_frame_->image;
    auto rgba = device_.read_image_rgba8_sync(color_image_, 0, 0, image.width, image.height);
    if (!rgba) {
        return std::nullopt;
    }
    // The target already stores top-down sRGB bytes. ImGui only scales it for display.
    return CapturedView{{width_, height_}, std::move(*rgba)};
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
