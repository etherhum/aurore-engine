#pragma once

// Asset previews of the editor (0023:T003, ADR-0022 sections 2-4): rendered thumbnails and one
// larger preview pane for the Assets window. It owns a second, preview-only SceneRenderer (no
// entity-id target, no light culling, never shadowed, a fixed light rig selected by an instance
// flag), the pooled colour images the thumbnails are rendered into and the ImGui descriptor set
// of every image. The pure parts live elsewhere and are tested on the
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
#include <vulkan/vulkan.h>

#include "preview_state.hpp"
#include "scene_draws.hpp"
#include "thumbnail_cache.hpp"

namespace aurore::editor {

// What the UI can show for one preview: an ImGui texture once the preview was rendered, else the
// state that selects the placeholder.
struct PreviewImage {
    ImTextureID texture = 0;
    ThumbnailState state = ThumbnailState::Pending;
};

class AssetPreview {
public:
    static constexpr std::uint32_t kThumbnailSize = 128;
    static constexpr std::uint32_t kPaneSize = 256;
    // ImGui descriptor sets this owner may hold at once (every cached thumbnail and the pane):
    // the host adds them to its own sets when it sizes ImGui's pool.
    static constexpr std::uint32_t kImGuiDescriptorSets =
        static_cast<std::uint32_t>(ThumbnailCache::kDefaultCapacity) + 1;
    // A removed descriptor set is released only after this many submitted frames, the frames in
    // flight that may still sample it.
    static constexpr std::uint64_t kRemovalDelayFrames = PreviewState::kRemovalDelayFrames;

    // `plain_material` shades meshes and textures (the editor's default material slot and white
    // texture). Throws when the preview renderer cannot be created (the shaders are missing).
    AssetPreview(rhi::Device& device, residency::ResidencyManager& residency,
                 const DrawMaterial& plain_material);
    // Waits for the device, then releases every image and descriptor set. Destroy before ImGui's
    // Vulkan backend is shut down and before the residency manager and the device.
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
    [[nodiscard]] PreviewImage pane(const std::optional<PreviewKey>& key);

    // ---- Around Device::render_frame ----

    void prepare_frame();
    void record(rhi::CommandList& cmd, render_graph::TransientPool& transients);
    // `submitted` is Device::render_frame's result.
    void finish_frame(bool submitted);

    // Drops every preview and releases the images (a project change): the descriptor sets go
    // through the deferred removal, the images through the device's deferred destruction.
    void clear();

    // For the tests and the live checks: cached entries and the images that exist.
    [[nodiscard]] std::size_t cached_entries() const noexcept {
        return state_.cache().size();
    }

private:
    // A pooled colour image sampled by ImGui.
    struct Target {
        rhi::ImageHandle image{};
        VkDescriptorSet set = VK_NULL_HANDLE;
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
    void release_retired(bool everything);
    // Asks for the asset of `key`; once it is loaded, fills draws_ and camera_.
    [[nodiscard]] Build build(const PreviewKey& key);
    void mark_failed(const Job& job);
    void let_go();
    [[nodiscard]] PreviewImage image_of(const Target& target, ThumbnailState state) const;

    rhi::Device& device_;
    residency::ResidencyManager& residency_;
    DrawMaterial plain_material_;
    std::unique_ptr<scene_renderer::SceneRenderer> renderer_;

    // The policy: the cache and the pane state, which preview renders next, the invalidation and
    // the delayed release of retired descriptor sets (device-free, CPU-tested).
    PreviewState state_;
    std::vector<Target> thumbnails_;
    Target pane_target_;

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
