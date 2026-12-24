#pragma once

// The editor's ImGui renderer over the RHI (ADR-0047 Decision 3, 0047:T012): Slang shaders, one
// straight-alpha pipeline for its draws and one for our own shapes (shape.hpp), ImGui's textures
// (the font atlas, rebuilt whole when glyphs are added) and the images the panels register, each
// named by an ImageToken. Per frame, prepare() then record(): the vertices and indices go to
// buffers of the frame's slot (CommandList::frame_slot), so a frame never writes what a frame still
// on the GPU reads.

#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <imgui.h>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "draw_translation.hpp"
#include "image_registry.hpp"

namespace aurore::editor::ui {

struct UiRendererDesc {
    // Where the shaders' manifest is; empty for the one the build compiled.
    std::filesystem::path shader_directory;
    // The format of the rendering record() draws into; Undefined for the swapchain's.
    rhi::Format color_format = rhi::Format::Undefined;
};

// What the last prepare() and record() did, and the totals since creation.
struct UiRenderStats {
    std::uint32_t draws = 0;
    std::uint32_t shapes = 0;
    // Draws skipped: no image, a token that is not live, or an image the device refused to bind.
    std::uint32_t missing_images = 0;
    std::uint32_t clipped = 0;
    std::uint32_t invalid = 0;
    std::uint32_t callbacks = 0;
    std::size_t vertices = 0;
    std::size_t indices = 0;
    // Vertex, index and shape buffer bytes over every frame slot.
    std::size_t buffer_bytes = 0;
    // Since creation: ImGui textures created or rebuilt, and creations the device refused.
    std::uint32_t texture_uploads = 0;
    std::uint32_t texture_failures = 0;
};

// What a draw callback may use, at ImGui::GetPlatformIO().Renderer_RenderState while record()
// calls it. A callback that binds anything else adds a DrawCallback_ResetRenderState command
// after it, like with ImGui's own renderers.
struct UiRenderState {
    rhi::CommandList* commands = nullptr;
    rhi::PipelineHandle pipeline{};
};

// The interface as an image: tightly packed sRGB RGBA8 rows, the top one first.
struct UiCapture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

class UiRenderer {
public:
    // Becomes the renderer backend of the current ImGui context, which must have none and must
    // outlive this object. Render thread only. Throws std::logic_error without a context or with
    // another backend, std::runtime_error for a shader the build did not compile, and what pipeline
    // creation throws.
    UiRenderer(rhi::Device& device, const UiRendererDesc& desc = {});
    // Destroys ImGui's textures (marked Destroyed, so another backend can create them again), the
    // buffers and the pipeline; the device defers what a frame may still read.
    ~UiRenderer();

    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;
    UiRenderer(UiRenderer&&) = delete;
    UiRenderer& operator=(UiRenderer&&) = delete;

    // The tokens the panels give ImGui::Image. A texture of ImGui's own has one too.
    [[nodiscard]] ImageRegistry& images() noexcept {
        return images_;
    }

    // After ImGui::Render(), on the render thread before Device::render_frame: creates, rebuilds
    // and destroys ImGui's textures as `data` asks, translates the draw lists and sizes the buffers
    // of every frame slot. A texture the device refuses is logged, keeps its status and is tried
    // again next time; its draws are skipped. Returns whether the next record() draws: false for
    // an empty display, no command, or buffers that could not grow (logged; nothing is drawn).
    bool prepare(ImDrawData& data);

    // The same for the frame the current context ended last.
    bool prepare();

    // Inside the rendering the UI covers (normally the swapchain's, whose extent is the
    // framebuffer prepare() saw): writes this frame slot's buffers and records the draws and
    // callbacks of the last prepare(), then restores the whole render area as the scissor.
    // Records nothing when prepare() returned false. Call it at most once per prepare().
    void record(rhi::CommandList& commands);

    // Draws `data` once more, into an image of the framebuffer's size, and reads it back. Presents
    // one frame with the same interface (so record() must draw to the swapchain: no color_format
    // in the desc). Call it between frames: after the render_frame that
    // drew `data` and before the next ImGui::NewFrame. Blocks until the GPU has finished. Returns
    // nothing when there is nothing to draw, the frame was skipped or the image is beyond the
    // device's readback limit (64 MiB). Throws what image and pipeline creation throw.
    [[nodiscard]] std::optional<UiCapture> capture(ImDrawData& data,
                                                   const std::array<float, 4>& clear_color);
    // The same for the frame the current context ended last; nothing before the first one.
    [[nodiscard]] std::optional<UiCapture> capture(const std::array<float, 4>& clear_color);

    [[nodiscard]] const UiRenderStats& stats() const noexcept {
        return stats_;
    }
    [[nodiscard]] rhi::PipelineHandle pipeline() const noexcept {
        return pipelines_.draws;
    }

private:
    struct Texture {
        rhi::Texture texture;
        ImageToken token = kNoImage;
    };
    // The two pipelines of one attachment format.
    struct Pipelines {
        rhi::PipelineHandle draws{};
        rhi::PipelineHandle shapes{};
    };
    struct SlotBuffers {
        rhi::BufferHandle vertices{};
        rhi::BufferHandle indices{};
        rhi::BufferHandle shapes{};
        std::size_t vertex_capacity = 0;
        std::size_t index_capacity = 0;
        std::size_t shape_capacity = 0;
    };

    void update_texture(ImTextureData& texture);
    void destroy_texture(ImTextureData& texture);
    [[nodiscard]] bool reserve(std::size_t vertex_bytes, std::size_t index_bytes,
                               std::size_t shape_bytes);
    [[nodiscard]] Pipelines create_pipelines(rhi::Format color_format) const;
    void destroy_pipelines(const Pipelines& pipelines);
    void draw(rhi::CommandList& commands, const Pipelines& pipelines);
    void draw_shapes(rhi::CommandList& commands, rhi::PipelineHandle pipeline,
                     const SlotBuffers& buffers, const UiShapes& shapes) const;
    void bind_state(rhi::CommandList& commands, rhi::PipelineHandle pipeline,
                    const SlotBuffers& buffers) const;

    rhi::Device& device_;
    ImGuiIO* io_ = nullptr;
    ImGuiPlatformIO* platform_ = nullptr;
    std::filesystem::path shader_directory_;
    Pipelines pipelines_;
    // For the readback's format, created by the first capture().
    Pipelines capture_pipelines_;
    ImageRegistry images_;
    std::unordered_map<const ImTextureData*, Texture> textures_;
    // Textures whose creation failed, logged once until it succeeds.
    std::unordered_set<const ImTextureData*> failed_;
    std::vector<SlotBuffers> slots_;
    UiFrame frame_;
    bool ready_ = false;
    // A failed buffer growth, logged once until one succeeds.
    bool growth_failed_ = false;
    UiRenderStats stats_;
};

} // namespace aurore::editor::ui
