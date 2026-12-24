#pragma once

// Asset previews of the editor (0023:T003, ADR-0022 sections 2-4): rendered thumbnails and one
// larger preview pane for the Assets window. It owns a second, preview-only SceneRenderer (no
// entity-id target, no light culling, never shadowed, a fixed light rig selected by an instance
// flag), the pooled colour images the thumbnails are rendered into and the UI image token of every
// image (ADR-0047 Decision 3). The pure parts live elsewhere and are tested on the
// CPU: the cache bookkeeping (thumbnail_cache.*), the model planning (model_preview.*), the
// sphere and quad geometry (preview_geometry.*) and the framing (fit_sphere).
//
// Per frame, on the main thread: begin_frame() and the thumbnail()/pane() lookups while the
// panels are built, prepare_frame() before Device::render_frame (CPU: picks at most ONE request,
// asks the residency manager for its asset and, once that is loaded, queues the preview draw),
// record() inside the render_frame callback BEFORE the panels' own passes, finish_frame() after
// render_frame returns (completes the request and lets go of the asset, which stays loaded until
// its space is needed). Each image is the output of its own
// render graph and is only shown once its first render is submitted: a pending or failed preview
// is a placeholder, never stale.

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/render_graph/transient_pool.hpp>
#include <aurore/residency/residency_manager.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <cstdint>
#include <imgui.h>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "preview_state.hpp"
#include "scene_draws.hpp"
#include "thumbnail_cache.hpp"
#include "ui/image_registry.hpp"

namespace aurore::editor {

// What the UI can show for one preview: an ImGui texture once the preview was rendered, else the
// state that selects the placeholder.
struct PreviewImage {
    ImTextureID texture = 0;
    ThumbnailState state = ThumbnailState::Pending;
};

class AssetPreview {
public:
    // In pixels: enough for a row of the list at 200%, where it shows 96.
    static constexpr std::uint32_t kThumbnailSize = 128;
    // In ImGui units: the pane's image has that many times the display's scale in pixels.
    static constexpr std::uint32_t kPaneSize = 256;
    // `plain_material` shades meshes and textures (the editor's default material slot and white
    // texture). `images` names the images for the UI and must outlive this object. Throws when the
    // preview renderer cannot be created (the shaders are missing).
    AssetPreview(rhi::Device& device, residency::ResidencyManager& residency,
                 const DrawMaterial& plain_material, ui::ImageRegistry& images);
    // Removes every image token and releases the images (the device defers their destruction past
    // the frames that sample them). Destroy before the residency manager and the device.
    ~AssetPreview();

    AssetPreview(const AssetPreview&) = delete;
    AssetPreview& operator=(const AssetPreview&) = delete;
    AssetPreview(AssetPreview&&) = delete;
    AssetPreview& operator=(AssetPreview&&) = delete;

    // ---- While the panels are built ----

    // Starts a frame: ends the visibility of every key, drops the previews of assets that left
    // the catalog and invalidates those of materials edited since the last frame.
    void begin_frame(const assets::AssetCatalog& catalog);
    // The thumbnail of `key`, marking it visible (only visible previews are rendered, one per
    // frame, oldest first).
    [[nodiscard]] PreviewImage thumbnail(const PreviewKey& key);
    // The preview pane for `key` (nullopt: nothing selected). A changed key shows the
    // placeholder until the new preview is rendered. The pane is rendered before any thumbnail.
    // `framebuffer_scale` is ImGui's; another one than last frame's draws the pane again.
    [[nodiscard]] PreviewImage pane(const std::optional<PreviewKey>& key, float framebuffer_scale);

    // ---- Around Device::render_frame ----

    void prepare_frame();
    void record(rhi::CommandList& cmd, render_graph::TransientPool& transients);
    // `submitted` is Device::render_frame's result.
    void finish_frame(bool submitted);

    // Drops every preview and releases the images (a project change): their tokens end at once,
    // the images go through the device's deferred destruction.
    void clear();

    // For the tests and the live checks: cached entries and the images that exist.
    [[nodiscard]] std::size_t cached_entries() const noexcept {
        return state_.cache().size();
    }

private:
    // A pooled colour image sampled by the UI.
    struct Target {
        rhi::ImageHandle image{};
        ui::ImageToken token = ui::kNoImage;
        // False until the first render left ResourceState::Undefined.
        bool rendered = false;
    };
    struct Job {
        PreviewKey key;
        bool is_pane = false;
        Target* target = nullptr;
        std::uint32_t extent = 0;
        bool recorded = false;
    };
    enum class Build : std::uint8_t { Ready, Loading, Failed };

    [[nodiscard]] bool ensure_target(Target& target, std::uint32_t extent);
    void retire(Target& target);
    // Asks for the asset of `key`; once it is loaded, fills draws_ and camera_.
    [[nodiscard]] Build build(const PreviewKey& key);
    void mark_failed(const Job& job);
    void let_go();
    [[nodiscard]] PreviewImage image_of(const Target& target, ThumbnailState state) const;

    rhi::Device& device_;
    residency::ResidencyManager& residency_;
    ui::ImageRegistry& images_;
    DrawMaterial plain_material_;
    std::unique_ptr<scene_renderer::SceneRenderer> renderer_;

    // The policy: the cache and the pane state, which preview renders next and the invalidation
    // (device-free, CPU-tested).
    PreviewState state_;
    std::vector<Target> thumbnails_;
    Target pane_target_;
    std::uint32_t pane_extent_ = kPaneSize; // in pixels

    // The asset being loaded or drawn: at most one at a time.
    std::optional<PreviewKey> held_key_;
    std::variant<std::monostate, residency::TextureHandle, residency::MeshHandle,
                 residency::MaterialHandle>
        held_;
    std::optional<Job> job_;
    std::vector<scene_renderer::Draw> draws_;
    core::Camera camera_;
};

} // namespace aurore::editor
