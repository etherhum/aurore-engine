#pragma once

#include <aurore/core/camera.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene/scene.hpp>

#include <imgui.h>
#include <vulkan/vulkan.h>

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

// Owns the color+depth image pair the editor's 3D viewport renders
// into, recreated whenever the docked "Viewport" panel's available
// content region size changes (spec 0012-editor-shell T003, R2/R6).
// Renders via CommandList::begin_offscreen_rendering (spec 0012 T003's
// human-approved RHI addition) - a single explicit pass, not routed
// through engine/render_graph (spec.md R7 - no new render_graph API;
// a single pass with one straightforward attachment-then-sample
// dependency does not need the render graph's automatic multi-pass
// dependency derivation).
class ViewportPanel {
public:
    ViewportPanel(rhi::Device& device, rhi::PipelineHandle pipeline,
                  rhi::BufferHandle vertex_buffer, rhi::BufferHandle index_buffer);
    ~ViewportPanel();

    ViewportPanel(const ViewportPanel&) = delete;
    ViewportPanel& operator=(const ViewportPanel&) = delete;

    // Draws the docked "Viewport" ImGui panel: measures the panel's
    // current available content region, recreates the owned images (and
    // re-registers the Dear ImGui texture) if that size changed, then
    // displays the most recently rendered frame via ImGui::Image(). Call
    // once per frame, between ImGui::NewFrame() and ImGui::Render().
    void draw_panel();

    // Records the offscreen color+depth pass rendering `current_scene`'s
    // Transform+MeshRenderer+DemoColor-shaped entities into this
    // viewport's owned color image, using `view_projection`. Call once
    // per frame inside Device::render_frame()'s callback, before any
    // pass that renders Dear ImGui's own draw data into the swapchain
    // (so the newly-rendered viewport image is ready to be sampled by
    // this frame's ImGui::Image() call - a one-frame-latency read of
    // "last frame's" panel size is acceptable and matches how every
    // ImGui-Vulkan integration handles panel-driven render targets).
    void render(rhi::CommandList& cmd, scene::Scene& current_scene,
                const core::Mat4& view_projection);

    [[nodiscard]] int width() const noexcept {
        return width_;
    }
    [[nodiscard]] int height() const noexcept {
        return height_;
    }

private:
    void recreate_images(int width, int height);
    void destroy_images();

    rhi::Device& device_;
    rhi::PipelineHandle pipeline_;
    rhi::BufferHandle vertex_buffer_;
    rhi::BufferHandle index_buffer_;

    rhi::ImageHandle color_image_;
    rhi::ImageHandle depth_image_;
    VkDescriptorSet texture_id_ = VK_NULL_HANDLE;
    bool color_needs_attachment_transition_ = true;
    int width_ = 0;
    int height_ = 0;
};

} // namespace aurore::editor
