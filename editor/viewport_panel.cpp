#include "viewport_panel.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/world/physics_eligibility.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <utility>

#include "collider_outline.hpp"
#include "edit_history.hpp"
#include "gizmo.hpp"
#include "kit/drag_drop.hpp"
#include "kit/input.hpp"
#include "kit/paint.hpp"
#include "kit/widgets.hpp"
#include "light_outline.hpp"
#include "physics_authoring.hpp"
#include "view_toolbar.hpp"

namespace aurore::editor {

ViewportPanel::ViewportPanel(rhi::Device& device, ui::ImageRegistry& images,
                             std::optional<RenderSize> render_size)
    : device_(device), images_(images), render_size_(render_size) {}

ViewportPanel::~ViewportPanel() {
    destroy_images();
}

void ViewportPanel::destroy_images() {
    invalidate_picking();
    if (texture_id_ == ui::kNoImage && !color_image_.valid() && !id_image_.valid()) {
        return;
    }
    // A frame in flight may still sample or write the old images: the token ends first, so a draw
    // still naming it is skipped, and the device defers the images' destruction past those frames,
    // so a resize (frequent while the dock layout settles, spec 0012 T003) waits for nothing.
    if (texture_id_ != ui::kNoImage) {
        images_.remove(texture_id_);
        texture_id_ = ui::kNoImage;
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

    texture_id_ = images_.add({.image = color_image_});

    width_ = width;
    height_ = height;
    images_written_ = false;
    ++image_generation_;
}

namespace {

// Drawn, not a widget, so the timings neither resize the render target nor claim
// pointer input from the viewport. The caller already clips to the image.
void draw_gpu_timings(const ViewportImageRegion& image, std::span<const rhi::GpuPassTiming> rows) {
    if (rows.empty()) {
        return;
    }
    const kit::Style& look = kit::style();
    const float line = kit::line_pitch();
    const float pad = look.padding;
    const float right = image.max.x - (2.0F * pad);
    const float left = right - kit::text_size("Multiple scattering    000.000").x;
    float y = image.min.y + (2.0F * pad);
    const float bottom = y + (line * (static_cast<float>(rows.size()) + 1.0F));
    kit::card({.min_x = left - pad, .min_y = y - pad, .max_x = right + pad, .max_y = bottom + pad});
    const auto row = [&](std::string_view name, std::string_view value, kit::Color color) {
        kit::draw_text({.x = left, .y = y}, name, color);
        kit::draw_text({.x = right - kit::text_size(value).x, .y = y}, value, color);
        y += line;
    };
    row("GPU pass", "mean ms", look.text_muted);
    for (const auto& pass : rows) {
        row(pass.name, gpu_duration(pass), look.text);
    }
}

constexpr float kMarkerRadius = 9.0F;
constexpr kit::Color kMarkerGround{.r = 110, .g = 220, .b = 130};
constexpr kit::Color kMarkerAir{.r = 240, .g = 190, .b = 90};
constexpr kit::Color kMarkerNone{.r = 235, .g = 100, .b = 90};

// The hover marker of a dragged mesh (ADR-0022 section 5): a ring at the cursor, which is where
// the drop ray passes, coloured by the branch of the rule that decides the position, with the
// position as text. No ghost mesh.
void draw_drop_marker(ViewportPoint cursor, const std::optional<DropPoint>& drop) {
    const kit::Vec2 center{.x = cursor.x, .y = cursor.y};
    const kit::Color color = !drop ? kMarkerNone : (drop->on_ground ? kMarkerGround : kMarkerAir);
    kit::draw_circle(center, kMarkerRadius, color, 2.0F);
    kit::fill_circle(center, 2.0F, color);
    const std::string text =
        !drop ? std::string("cannot place here")
              : std::format("{} ({:.2f}, {:.2f}, {:.2f})", drop->on_ground ? "ground" : "in air",
                            drop->position.x, drop->position.y, drop->position.z);
    kit::draw_text({.x = center.x + kMarkerRadius + 4.0F, .y = center.y - (2.0F * kMarkerRadius)},
                   text, color);
}

constexpr kit::Color kColliderEligible{.r = 80, .g = 220, .b = 120};
// The terrain brush outline (0037:T003a).
constexpr kit::Color kTerrainBrushColor{.r = 255, .g = 255, .b = 255, .a = 220};
constexpr float kTerrainBrushThickness = 2.0F;
constexpr kit::Color kColliderIneligible{.r = 255, .g = 176, .b = 40};
constexpr float kColliderLineThickness = 1.5F;
constexpr kit::Color kLightOutlineColor{.r = 255, .g = 226, .b = 120};
constexpr float kLightLineThickness = 1.5F;

void draw_segment(const WorldSegment& segment, const core::Mat4& view, const core::Mat4& projection,
                  const OutlineRect& rect, kit::Color color, float thickness) {
    if (const auto line = project_outline_segment(segment, view, projection, rect)) {
        kit::draw_line({.x = line->ax, .y = line->ay}, {.x = line->bx, .y = line->by}, color,
                       thickness);
    }
}

constexpr std::uint8_t kOtherBoxAlpha = 150; // of the selected entities but the main one
constexpr float kSelectionLineThickness = 1.5F;

void draw_selection_box(const BoxCorners& corners, const core::Mat4& view,
                        const core::Mat4& projection, const OutlineRect& rect, kit::Color color) {
    for (std::size_t i = 0; i < corners.size(); ++i) {
        for (const std::size_t side : {1U, 2U, 4U}) {
            if ((i & side) == 0) { // each edge once
                draw_segment({.a = corners[i], .b = corners[i | side]}, view, projection, rect,
                             color, kSelectionLineThickness);
            }
        }
    }
}

// One collider's outline on the image: green when the entity becomes a physics body, amber when
// it does not (the Inspector says why). No depth test (ADR-0025 section 8).
void draw_collider_outline(ecs::Registry& registry, ecs::Entity entity, const core::Mat4& view,
                           const core::Mat4& projection, const OutlineRect& rect) {
    if (!registry.valid(entity) || !registry.has<world::Collider>(entity) ||
        !registry.has<world::WorldTransform>(entity)) {
        return;
    }
    const ColliderPose pose = collider_pose(registry.get<world::WorldTransform>(entity).matrix);
    const kit::Color color =
        world::classify_physics_body(registry, entity) ? kColliderEligible : kColliderIneligible;
    for (const WorldSegment& segment :
         collider_outline_segments(registry.get<world::Collider>(entity), pose)) {
        draw_segment(segment, view, projection, rect, color, kColliderLineThickness);
    }
}

// The character's capsule outline (ADR-0028 section 4), beside the collider outlines and with
// their colours: green for the character Play uses, amber when Play does not use it (the
// Inspector says why). Upright at the entity's world position, which is the feet.
void draw_character_outline(ecs::Registry& registry, ecs::Entity entity, const core::Mat4& view,
                            const core::Mat4& projection, const OutlineRect& rect) {
    if (!registry.valid(entity) || !registry.has<world::CharacterController>(entity) ||
        !registry.has<world::WorldTransform>(entity)) {
        return;
    }
    const core::Vec3 feet =
        collider_pose(registry.get<world::WorldTransform>(entity).matrix).position;
    const kit::Color color = character_status_message(registry, entity).has_value()
                                 ? kColliderIneligible
                                 : kColliderEligible;
    for (const WorldSegment& segment :
         character_outline_segments(registry.get<world::CharacterController>(entity), feet)) {
        draw_segment(segment, view, projection, rect, color, kColliderLineThickness);
    }
}

// The cone of a selected spot (ADR-0058 Decision 7), without a depth test like the others.
void draw_light_outline(ecs::Registry& registry, ecs::Entity entity, const core::Mat4& view,
                        const core::Mat4& projection, const OutlineRect& rect) {
    if (!registry.valid(entity) || !registry.has<world::Light>(entity) ||
        !registry.has<world::WorldTransform>(entity)) {
        return;
    }
    for (const WorldSegment& segment :
         spot_outline_segments(registry.get<world::Light>(entity),
                               registry.get<world::WorldTransform>(entity).matrix)) {
        draw_segment(segment, view, projection, rect, kLightOutlineColor, kLightLineThickness);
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
    const kit::Scope target = kit::drop_target();
    if (!target) {
        return;
    }
    // Peek at the payload while it hovers (the marker) and take it on the release; accepting
    // only a mesh or material by value keeps a texture payload undelivered.
    const std::optional<AssetPayload> asset = kit::dragged<AssetPayload>(kAssetPayloadType);
    if (!asset || !viewport_accepts_asset(asset->kind)) {
        return;
    }
    const kit::Vec2 position = kit::mouse().position;
    const ViewportPoint cursor{.x = position.x, .y = position.y};
    const kit::Drop drop = kit::drop(kAssetPayloadType, false);
    if (drop == kit::Drop::Released) {
        drop_request_ = AssetDropRequest{.id = asset->id, .kind = asset->kind, .cursor = cursor};
    } else if (drop == kit::Drop::Over && asset->kind == assets::AssetKind::Mesh) {
        draw_drop_marker(cursor, drop_point_at(cursor));
    }
}

void ViewportPanel::draw_panel(scene_io::Scene& current_scene, const SelectionView& selected,
                               const core::Mat4& view, const core::Mat4& projection,
                               EditHistory& history, bool show_all_colliders, EditorMode mode,
                               const TerrainToolView& terrain_tool,
                               const kit::GizmoOptions& gizmo) {
    pick_request_.reset();
    drop_request_.reset();
    terrain_pointer_.reset();
    if (!terrain_tool.active) {
        terrain_drag_ = false;
    }
    const kit::Scope window = kit::window(kViewWindow, {.size = kViewWindowSize});
    if (!window) {
        is_hovered_ = false;
        terrain_drag_ = false;
        invalidate_picking();
        return;
    }
    // While a payload is dragged the source row is the active item, which blocks the default
    // window hover; the drop target must still make this view the one that renders.
    const bool asset_drag = kit::dragged<AssetPayload>(kAssetPayloadType).has_value();
    is_hovered_ = kit::window_hovered(asset_drag);

    const kit::Vec2 room = kit::available();
    // Read each frame: a window that moves to another display gets targets of the new density.
    const float density = viewport_density(kit::density(), half_resolution_);
    const auto layout = viewport_layout({room.x, room.y}, render_size_, density);
    if (!layout) {
        is_hovered_ = false;
        terrain_drag_ = false;
        invalidate_picking();
        return;
    }
    if (layout->render.width != width_ || layout->render.height != height_) {
        recreate_images(layout->render.width, layout->render.height);
    }

    if (texture_id_ != ui::kNoImage) {
        if (render_size_) {
            const kit::Vec2 origin = kit::cursor();
            kit::set_cursor({.x = origin.x + layout->offset.x, .y = origin.y + layout->offset.y});
        }
        kit::image(texture_id_, {.x = layout->display.x, .y = layout->display.y});

        const kit::Rect area = kit::item_rect();
        ViewportImageRegion image{
            .min = {.x = area.min_x, .y = area.min_y},
            .max = {.x = area.max_x, .y = area.max_y},
            .width = static_cast<std::uint32_t>(width_),
            .height = static_cast<std::uint32_t>(height_),
            .visible = kit::item_visible(),
        };
        if (!viewport_image_available(image)) {
            image.visible = false;
        }
        // The default hover keeps the popup, active-widget (including resize
        // grips/splitters) and overlapping-window blocking; read it directly after
        // the image item and before the gizmo adds anything.
        const bool image_item_hovered = image.visible && kit::item_hovered();
        if (render_size_) {
            // Exclude the margins from camera input without taking ownership
            // of hover from a dragged asset.
            is_hovered_ = is_hovered_ && image.visible && kit::item_hovered(asset_drag);
        }
        if (!image.visible || !same_viewport_image(image_region_, image)) {
            invalidate_picking();
        }
        image_region_ = image;
        // The asset drop target comes right after the image item, before the gizmo adds items.
        if (image.visible) {
            handle_asset_drop();
        }

        // The collider and character outlines: lines only (no widget), below the gizmo and
        // clipped to the image, so hover, picking and the drop target are unchanged.
        if (image.visible) {
            const OutlineRect rect{.x = area.min_x,
                                   .y = area.min_y,
                                   .width = area.max_x - area.min_x,
                                   .height = area.max_y - area.min_y};
            const kit::Scope clip = kit::clip(area);
            ecs::Registry& registry = current_scene.registry();
            if (show_all_colliders) {
                for (const auto& [entity, collider] : ecs::View<world::Collider>(registry)) {
                    static_cast<void>(collider);
                    draw_collider_outline(registry, entity, view, projection, rect);
                }
                for (const auto& [entity, controller] :
                     ecs::View<world::CharacterController>(registry)) {
                    static_cast<void>(controller);
                    draw_character_outline(registry, entity, view, projection, rect);
                }
            } else {
                for (const ecs::Entity entity : selected.all) {
                    draw_collider_outline(registry, entity, view, projection, rect);
                    draw_character_outline(registry, entity, view, projection, rect);
                }
            }
            for (const ecs::Entity entity : selected.all) {
                draw_light_outline(registry, entity, view, projection, rect);
            }
            for (std::size_t i = 0; i < selected.boxes.size(); ++i) {
                const bool main = i + 1 == selected.boxes.size();
                draw_selection_box(selected.boxes[i], view, projection, rect,
                                   kit::style().accent.with_alpha(main ? 255 : kOtherBoxAlpha));
            }
            // The terrain brush outline (0037:T003a): drawn only, like the outlines.
            if (terrain_tool.active) {
                for (std::size_t i = 0; i + 1 < terrain_tool.brush_ring.size(); ++i) {
                    const WorldSegment segment{.a = terrain_tool.brush_ring[i],
                                               .b = terrain_tool.brush_ring[i + 1]};
                    draw_segment(segment, view, projection, rect, kTerrainBrushColor,
                                 kTerrainBrushThickness);
                }
            }
            // The Play indication: drawn only, like the outlines.
            if (const char* label = editor_mode_label(mode)) {
                const kit::Color color =
                    mode == EditorMode::Paused ? kit::style().warning : kit::style().good;
                constexpr float kBorder = 3.0F;
                constexpr float kInset = kBorder * 0.5F;
                constexpr float kLabelMargin = 8.0F;
                kit::draw_rect({.min_x = area.min_x + kInset,
                                .min_y = area.min_y + kInset,
                                .max_x = area.max_x - kInset,
                                .max_y = area.max_y - kInset},
                               color, kBorder);
                kit::draw_text({.x = area.min_x + kLabelMargin, .y = area.min_y + kLabelMargin},
                               label, color);
            }
            if (mode_ == ViewMode::Lit && submitted_frame_) {
                gpu_timings_.add_frame(device_.gpu_timings());
                draw_gpu_timings(image, gpu_timings_.rows());
            }
        }

        // The gizmo is drawn into the current window, over the image and not the whole panel.
        bool gizmo_owns_pointer = false;
        if (image.visible && !terrain_tool.active) {
            gizmo_owns_pointer = draw_viewport_gizmo(current_scene, selected.all, view, projection,
                                                     area, gizmo, history);
        }

        const kit::Mouse mouse = kit::mouse();
        pick_request_ = admit_viewport_pick(
            image, ViewportPickInput{
                       .left_pressed = mouse.left_pressed,
                       .press_position = {.x = mouse.pressed_at.x, .y = mouse.pressed_at.y},
                       .image_item_hovered = image_item_hovered,
                       .drag_drop_active = kit::dragging(),
                       .right_down = mouse.right_down,
                       .middle_down = mouse.middle_down,
                       .wheel_active = mouse.wheel,
                       .gizmo_owns_pointer = gizmo_owns_pointer,
                   });
        // The terrain tool takes the admitted press instead of a pick (0037:T003a).
        if (terrain_tool.active) {
            const bool pressed = pick_request_.has_value();
            pick_request_.reset();
            terrain_drag_ = pressed || (terrain_drag_ && mouse.left_down);
            std::optional<CursorRay> ray;
            if (image.visible && (image_item_hovered || terrain_drag_)) {
                ray = cursor_ray(image, ViewportPoint{.x = mouse.position.x, .y = mouse.position.y},
                                 view, projection);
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
}

void ViewportPanel::render(rhi::CommandList& cmd, render_graph::TransientPool& transients,
                           scene_renderer::SceneRenderer* renderer, const core::Mat4& view,
                           const core::Mat4& projection, std::uint64_t scene_epoch,
                           float orbit_distance) {
    // The previous snapshot cannot describe pixels after this pass overwrites
    // them, even while this new recording is not yet a submitted frame.
    submitted_frame_.reset();
    candidate_frame_.reset();
    if (!viewport_image_available(image_region_) || !color_image_.valid() || !id_image_.valid()) {
        return;
    }

    // The colour rests where ImGui samples it, the ids where picking reads them back.
    render_graph::RenderGraph graph(transients);
    const auto import_view_image = [&](const char* name, rhi::ImageHandle image,
                                       rhi::ResourceState rest) {
        return graph.import_image(
            name, {.image = image,
                   .initial_state = images_written_ ? rest : rhi::ResourceState::Undefined,
                   .final_state = rest});
    };
    const render_graph::GraphImageHandle color =
        import_view_image("view color", color_image_, rhi::ResourceState::ShaderReadOnly);
    const render_graph::GraphImageHandle ids =
        import_view_image("view ids", id_image_, rhi::ResourceState::ColorAttachmentWrite);
    const std::array<std::uint32_t, 4> id_clear = {ecs::kNullEntity.index,
                                                   ecs::kNullEntity.generation, 0, 0};
    if (renderer != nullptr) {
        renderer->add_passes(graph, {.color = color,
                                     .entity_id = ids,
                                     .entity_id_clear = id_clear,
                                     .prepasses = mode_ == ViewMode::Lit});
    } else {
        constexpr std::array<float, 3> kClearColor = scene_renderer::kDefaultClearColor;
        graph.add_pass(
            {.name = "View clear",
             .color = {{.image = color,
                        .clear = {kClearColor[0], kClearColor[1], kClearColor[2], 1.0F}}},
             .auxiliary = {{.image = ids, .clear = id_clear}}});
    }
    graph.compile();
    graph.execute(cmd);
    images_written_ = true;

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
