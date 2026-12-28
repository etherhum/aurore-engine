#pragma once

#include <aurore/core/camera.hpp>
#include <aurore/render_graph/transient_pool.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/world/components.hpp>

#include <cstdint>
#include <optional>
#include <span>

#include "asset_payload.hpp"
#include "frame_options.hpp"
#include "frame_selection.hpp"
#include "gpu_timing.hpp"
#include "menu_bar.hpp"
#include "placement.hpp"
#include "scene_draws.hpp"
#include "session_commands.hpp"
#include "ui/image_registry.hpp"
#include "viewport_pick.hpp"

namespace aurore::editor {

class EditHistory;

// Short-lived value observations of the current image item and last submitted
// logical frame (ViewportImageRegion, viewport_pick.hpp). They never retain
// Scene/Registry/component/asset observers.
struct ViewportFrame {
    std::uint64_t scene_epoch = 0;
    std::uint64_t image_generation = 0;
    std::uint64_t serial = 0;
    ViewportImageRegion image;
    core::Mat4 view{1.0F};
    core::Mat4 projection{1.0F};
    // The camera-to-orbit-target distance of the frame, the fallback of the drop rule (taken
    // with the camera the image was rendered with, not a later one).
    float orbit_distance = 0.0F;
};

// One browser asset released over the image (0023:T004): the payload's id and kind by value and
// the screen position of the cursor at the release. Main handles it after the panels.
struct AssetDropRequest {
    core::AssetId id = core::AssetId::null();
    assets::AssetKind kind = assets::AssetKind::Mesh;
    ViewportPoint cursor{};
};

// The terrain tool's pointer over a view this frame (0037:T003a): while the tool is on, a left
// press on the image that a pick would have taken (no UI, camera gesture or drag owns it) is the
// tool's, and the gizmo is not drawn.
struct TerrainToolPointer {
    std::optional<CursorRay> ray; // the cursor ray, nullopt off the image
    bool pressed = false;         // a fresh left press on the image
    bool down = false;            // the button held since such a press
};

// The selection as a view shows it.
struct SelectionView {
    std::span<const ecs::Entity> all; // the main one last: the handles stand on it
    // Marks the entities of a group (selection_box); the last one is the main one's. Empty for a
    // single entity: its handles mark it.
    std::span<const BoxCorners> boxes;
};

// What the tool shows on a view: whether it is on, and the brush outline (a closed loop of world
// points; fewer than two draw nothing).
struct TerrainToolView {
    bool active = false;
    std::span<const core::Vec3> brush_ring;
};
// The color image format of the view. An sRGB target stores the encoded value (8-bit
// precision where the eye needs it); the UI's sampling decodes it and the sRGB swapchain
// encodes the final pixel once, so the shaders keep writing linear radiance (the output
// convention decided in 0021:T002; neither the UI nor the swapchain changes).
inline constexpr rhi::Format kViewportColorFormat = rhi::Format::R8G8B8A8_SRGB;

// Owns the color and full-Entity ID images of the docked 3D view, lit or unlit. The view's render
// graph imports both: the scene pass writes the IDs with the geometry and depth coverage the color
// shows, and the UI samples the color (ADR-0020, ADR-0044). Picking reads the IDs back outside the
// graph (ADR-0017).
class ViewportPanel {
public:
    // `images` names the color image for the UI and must outlive the panel.
    ViewportPanel(rhi::Device& device, ui::ImageRegistry& images,
                  std::optional<RenderSize> render_size = std::nullopt);
    ~ViewportPanel();

    ViewportPanel(const ViewportPanel&) = delete;
    ViewportPanel& operator=(const ViewportPanel&) = delete;

    // Captures this frame's actual image widget before drawing its gizmo.
    // Hidden/collapsed/clipped/zero-area or changed image facts invalidate old
    // picking admission. A fresh image-local left press that no UI, camera
    // gesture or gizmo owns records one texel request, evaluated after the gizmo's
    // current submission. Call between kit::begin_frame() and kit::end_frame().
    // The image is also the drop target of the browser's asset payload (submitted right after the
    // image and before the gizmo): while a mesh or material payload hovers it, a marker previews
    // the drop point; the release records one AssetDropRequest. A texture payload is not accepted.
    // The collider outlines (ADR-0025 section 8) and the character capsule outlines (ADR-0028
    // section 4) are drawn on the image: those of the selected entities always, every one when
    // `show_all_colliders`. The cones of the selected spots (ADR-0058) and the boxes of `selected`
    // are drawn too. They are only drawn, so they
    // never change picking, selection or the entity-id target. Outside edit mode, `mode` draws the
    // Play indication on the image (ADR-0026 section 5): a coloured border and "PLAYING"/"PAUSED".
    void draw_panel(scene_io::Scene& current_scene, const SelectionView& selected,
                    const core::Mat4& view, const core::Mat4& projection, EditHistory& history,
                    bool show_all_colliders, EditorMode mode, const TerrainToolView& terrain_tool,
                    const kit::GizmoOptions& gizmo);

    // Lit at first. Lit mode adds the passes before the scene (shadows, light culling, sky, fog,
    // plants). From the next frame on.
    void set_mode(ViewMode mode) noexcept {
        mode_ = mode;
    }

    // Half of the display's pixels in each direction, from the next draw_panel() on (0049 D4). An
    // explicit render size ignores it.
    void set_half_resolution(bool half) noexcept {
        half_resolution_ = half;
    }

    // Hands this frame's admitted click to Main exactly once. Call right after
    // draw_panel(), before Hierarchy/Inspector and the frame's render; an
    // unconsumed request never survives into a later frame.
    [[nodiscard]] std::optional<ViewportTexel> take_pick_request() noexcept {
        const std::optional<ViewportTexel> request = pick_request_;
        pick_request_.reset();
        return request;
    }

    // The terrain tool's pointer this frame, while the tool is on and the cursor is over the image
    // or a stroke's button is held; taken once like the pick.
    [[nodiscard]] std::optional<TerrainToolPointer> take_terrain_pointer() noexcept {
        std::optional<TerrainToolPointer> pointer = terrain_pointer_;
        terrain_pointer_.reset();
        return pointer;
    }

    // Hands this frame's asset drop to Main exactly once (the same deferred-action pattern as
    // take_pick_request; an unconsumed request never survives into a later frame).
    [[nodiscard]] std::optional<AssetDropRequest> take_drop_request() noexcept {
        const std::optional<AssetDropRequest> request = drop_request_;
        drop_request_.reset();
        return request;
    }

    // The drop rule's result for `cursor` through the last submitted frame (the image the user
    // sees), nullopt when that frame is unavailable or no longer matches the displayed image
    // (moved, resized) or the cursor is outside it.
    [[nodiscard]] std::optional<DropPoint> drop_point_at(ViewportPoint cursor) const noexcept;

    // Builds and executes the view's frame graph, with transient targets from `transients`, and
    // keeps a value-only candidate using the actual scene epoch and camera. Invalidates old
    // admission before any ID overwrite. Call in Device::render_frame(), before the UI pass.
    // `renderer` non-null: this view is the frame's rendered one - the caller has
    // called renderer->begin_frame() for it.
    // `renderer` null: nothing is drawn this frame; the image is only cleared (a defined layout
    // for the UI to sample) and no pick candidate exists. A view without an available image records
    // nothing.
    void render(rhi::CommandList& cmd, render_graph::TransientPool& transients,
                scene_renderer::SceneRenderer* renderer, const core::Mat4& view,
                const core::Mat4& projection, std::uint64_t scene_epoch, float orbit_distance);

    // Call immediately after Device::render_frame(). Only a submitted frame
    // whose viewport actually rendered may publish its recorded candidate.
    void finish_frame(bool submitted);

    [[nodiscard]] std::optional<CapturedView> capture_view() const;

    // Call before swapchain resize/minimize or image teardown. Admission remains
    // unavailable until a matching visible image frame is submitted again.
    void invalidate_picking() noexcept;

    // Outside frame recording, read the last submitted ID pixels before the
    // next render overwrites them. nullopt is unavailable, kNullEntity is genuine
    // background; Main's SelectionState validates full handles and intent.
    [[nodiscard]] std::optional<ecs::Entity> read_pixel(std::uint32_t x, std::uint32_t y,
                                                        std::uint64_t current_scene_epoch);

    [[nodiscard]] const ViewportImageRegion& image_region() const noexcept {
        return image_region_;
    }
    [[nodiscard]] const std::optional<ViewportFrame>& submitted_frame() const noexcept {
        return submitted_frame_;
    }

    [[nodiscard]] int width() const noexcept {
        return width_;
    }
    [[nodiscard]] int height() const noexcept {
        return height_;
    }

    [[nodiscard]] ViewMode mode() const noexcept {
        return mode_;
    }
    // Whether the window showed an image of nonzero extent in the last draw_panel() call
    // (false while its tab is hidden or the window is collapsed or too small).
    [[nodiscard]] bool is_visible() const noexcept {
        return viewport_image_available(image_region_);
    }

    // Whether this window was hovered as of the last draw_panel() call (spec 0013 T004b -
    // the editor's orbit camera controller reads this, one-frame-latency, so mouse-driven
    // camera input only applies while actually over the 3D view and not, e.g., while
    // dragging an Inspector field). Matches this class's existing one-frame-latency
    // precedent for width()/height() above.
    [[nodiscard]] bool is_hovered() const noexcept {
        return is_hovered_;
    }

private:
    void recreate_images(int width, int height);
    void handle_asset_drop();
    void destroy_images();

    rhi::Device& device_;
    ui::ImageRegistry& images_;
    ViewMode mode_ = ViewMode::Lit;
    std::optional<RenderSize> render_size_;
    bool half_resolution_ = false;

    rhi::ImageHandle color_image_{};
    rhi::ImageHandle id_image_{};
    // The color image's UI token (ADR-0047 Decision 3).
    ui::ImageToken texture_id_ = ui::kNoImage;
    bool images_written_ = false; // a frame has been recorded into the images
    int width_ = 0;
    int height_ = 0;
    bool is_hovered_ = false;
    GpuTimingRows gpu_timings_;
    std::uint64_t image_generation_ = 0;
    std::uint64_t frame_serial_ = 0;
    ViewportImageRegion image_region_{};
    std::optional<ViewportFrame> candidate_frame_;
    std::optional<ViewportFrame> submitted_frame_;
    std::optional<ViewportTexel> pick_request_;
    std::optional<AssetDropRequest> drop_request_;
    std::optional<TerrainToolPointer> terrain_pointer_;
    bool terrain_drag_ = false; // a tool press is held
};

} // namespace aurore::editor
