#pragma once

#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene/scene.hpp>

#include <cstdint>
#include <imgui.h>
#include <optional>
#include <vulkan/vulkan.h>

#include "viewport_pick.hpp"

namespace aurore::editor {

// Local-only, not-registered-for-serialization render color (mirrors
// samples/scene_demo's identical DemoColor - deliberately duplicated
// rather than shared, neither module links against the other and this
// is a ~5-line struct, not worth a shared sample-utility dependency,
// same reasoning M5/M6's samples already documented for their own
// small duplicated helpers).
struct DemoColor {
    float r = 1.0F;
    float g = 1.0F;
    float b = 1.0F;
};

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
};

// Owns matching color, depth and full-Entity ID images. The same explicit
// viewport pass writes color/IDs with identical geometry and depth coverage;
// color is then sampled by ImGui. ADR-0017 defines the bounded readback and
// submitted-frame exception to the render graph's normal ownership.
class ViewportPanel {
public:
    // `asset_manager` is a non-owning reference - owned by the caller
    // (editor/main.cpp), which also drives asset loading; this panel
    // only ever reads it (AssetManager::find()) to resolve each
    // entity's MeshRenderer::mesh to actual GPU buffers immediately
    // before binding/drawing (spec 0014-asset-pipeline-foundation T007
    // - replaces the fixed single vertex/index buffer pair this
    // constructor previously took, since entities can now reference
    // different mesh assets, not just one hardcoded cube).
    ViewportPanel(rhi::Device& device, rhi::PipelineHandle pipeline,
                  assets::AssetManager& asset_manager);
    ~ViewportPanel();

    ViewportPanel(const ViewportPanel&) = delete;
    ViewportPanel& operator=(const ViewportPanel&) = delete;

    // Captures this frame's actual ImGui image item before drawing its gizmo.
    // Hidden/collapsed/clipped/zero-area or changed image facts invalidate old
    // picking admission. A fresh image-local left press that no UI, camera
    // gesture or gizmo owns records one texel request, evaluated after the gizmo's
    // current submission. Call between ImGui::NewFrame() and ImGui::Render().
    void draw_panel(scene::Scene& current_scene, ecs::Entity selected, const core::Mat4& view,
                    const core::Mat4& projection);

    // Hands this frame's admitted click to Main exactly once. Call right after
    // draw_panel(), before Hierarchy/Inspector and the frame's render; an
    // unconsumed request never survives into a later frame.
    [[nodiscard]] std::optional<ViewportTexel> take_pick_request() noexcept {
        const std::optional<ViewportTexel> request = pick_request_;
        pick_request_.reset();
        return request;
    }

    // Records the same-draw color/depth/ID pass and a value-only candidate using
    // the actual scene epoch and camera. Invalidates old admission before any
    // ID overwrite. Call in Device::render_frame(), before the ImGui pass.
    void render(rhi::CommandList& cmd, scene::Scene& current_scene, const core::Mat4& view,
                const core::Mat4& projection, std::uint64_t scene_epoch);

    // Call immediately after Device::render_frame(). Only a submitted frame
    // whose viewport actually rendered may publish its recorded candidate.
    void finish_frame(bool submitted);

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

    // Whether the "Viewport" window was hovered as of the last
    // draw_panel() call (spec 0013 T004b - the editor's orbit camera
    // controller reads this, one-frame-latency, so mouse-driven camera
    // input only applies while actually over the 3D view and not, e.g.,
    // while dragging an Inspector field). Matches this class's existing
    // one-frame-latency precedent for width()/height() above.
    [[nodiscard]] bool is_hovered() const noexcept {
        return is_hovered_;
    }

private:
    void recreate_images(int width, int height);
    void destroy_images();

    rhi::Device& device_;
    rhi::PipelineHandle pipeline_;
    assets::AssetManager& asset_manager_;

    rhi::ImageHandle color_image_{};
    rhi::ImageHandle depth_image_{};
    rhi::ImageHandle id_image_{};
    VkDescriptorSet texture_id_ = VK_NULL_HANDLE;
    bool images_need_initial_transition_ = true;
    int width_ = 0;
    int height_ = 0;
    bool is_hovered_ = false;
    std::uint64_t image_generation_ = 0;
    std::uint64_t frame_serial_ = 0;
    ViewportImageRegion image_region_{};
    std::optional<ViewportFrame> candidate_frame_;
    std::optional<ViewportFrame> submitted_frame_;
    std::optional<ViewportTexel> pick_request_;
};

} // namespace aurore::editor
