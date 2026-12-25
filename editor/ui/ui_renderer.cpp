#include "ui_renderer.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <cstddef>
#include <exception>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace aurore::editor::ui {

namespace {

constexpr const char* kImageGroup = "ui_image";
// Room for a typical editor frame from the start (about 4000 vertices); a growth at least doubles.
constexpr std::size_t kMinimumBufferBytes = std::size_t{64} * 1024;

// ImGuiPlatformIO::DrawCallback_ResetRenderState: an identifier, never called.
void reset_render_state(const ImDrawList* /*list*/, const ImDrawCmd* /*command*/) {}

[[nodiscard]] std::size_t grown(std::size_t capacity, std::size_t needed) {
    return std::max({needed, capacity * 2, kMinimumBufferBytes});
}

constexpr std::size_t kRgbaBytes = 4;
constexpr std::byte kFullChannel{0xFF};

// A whole RGBA8 texture of `texture`'s pixels, or an invalid one with `reason`. Alpha8 coverage
// becomes white with that alpha, as ImGui's own renderers sample it.
[[nodiscard]] rhi::Texture create_texture_from(rhi::Device& device, const ImTextureData& texture,
                                               std::string& reason) {
    if (texture.Pixels == nullptr || texture.Width <= 0 || texture.Height <= 0) {
        reason = "no pixels";
        return {};
    }
    const rhi::TextureDesc desc{.width = static_cast<std::uint32_t>(texture.Width),
                                .height = static_cast<std::uint32_t>(texture.Height),
                                .format = rhi::Format::R8G8B8A8_UNORM};
    const std::size_t texels = std::size_t{desc.width} * desc.height;
    std::vector<std::byte> expanded;
    std::span<const std::byte> pixels;
    if (texture.Format == ImTextureFormat_Alpha8) {
        expanded.assign(texels * kRgbaBytes, kFullChannel);
        for (std::size_t i = 0; i < texels; ++i) {
            expanded[(i * kRgbaBytes) + 3] = static_cast<std::byte>(texture.Pixels[i]);
        }
        pixels = expanded;
    } else {
        pixels = std::as_bytes(std::span(texture.Pixels, texels * kRgbaBytes));
    }
    try {
        rhi::Texture created = device.create_texture(desc, pixels);
        if (!created.valid()) {
            reason = "refused by the device";
        }
        return created;
    } catch (const std::exception& error) {
        reason = error.what();
        return {};
    }
}

} // namespace

UiRenderer::UiRenderer(rhi::Device& device, const UiRendererDesc& desc)
    : device_(device), shader_directory_(desc.shader_directory.empty()
                                             ? std::filesystem::path(AURORE_EDITOR_UI_SHADERS_DIR)
                                             : desc.shader_directory) {
    if (ImGui::GetCurrentContext() == nullptr) {
        throw std::logic_error("UiRenderer: no current ImGui context");
    }
    io_ = &ImGui::GetIO();
    platform_ = &ImGui::GetPlatformIO();
    if (io_->BackendRendererUserData != nullptr) {
        throw std::logic_error("UiRenderer: the ImGui context already has a renderer backend");
    }

    pipelines_ = create_pipelines(desc.color_format);
    slots_.resize(std::max(device.frames_in_flight(), 1U));

    io_->BackendRendererUserData = this;
    io_->BackendRendererName = "aurore_ui_rhi";
    // Draws address vertices beyond 65535 through ImDrawCmd::VtxOffset, and the textures ImGui
    // creates and grows (the font atlas) come here.
    io_->BackendFlags |=
        ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
    platform_->Renderer_TextureMaxWidth = static_cast<int>(rhi::kMaxTextureExtent);
    platform_->Renderer_TextureMaxHeight = static_cast<int>(rhi::kMaxTextureExtent);
    platform_->DrawCallback_ResetRenderState = reset_render_state;
}

UiRenderer::Pipelines UiRenderer::create_pipelines(rhi::Format color_format) const {
    shader_system::ShaderLibrary library(shader_directory_, device_.capabilities().shader_format);
    rhi::GraphicsPipelineDesc pipeline{};
    pipeline.vertex_shader = library.load("ui.vert");
    pipeline.fragment_shader = library.load("ui.frag");
    pipeline.vertex_input = {.bindings = {{.binding = 0, .stride = sizeof(ImDrawVert)}},
                             .attributes = {{.location = 0,
                                             .format = rhi::Format::R32G32_SFLOAT,
                                             .offset = offsetof(ImDrawVert, pos)},
                                            {.location = 1,
                                             .format = rhi::Format::R32G32_SFLOAT,
                                             .offset = offsetof(ImDrawVert, uv)},
                                            {.location = 2,
                                             .format = rhi::Format::R8G8B8A8_UNORM,
                                             .offset = offsetof(ImDrawVert, col)}}};
    pipeline.color_attachment_format = color_format;
    pipeline.blend = rhi::BlendMode::StraightAlpha;
    pipeline.push_constant_size = sizeof(gpu_layouts::UiPushConstants);
    Pipelines created;
    created.draws = device_.create_graphics_pipeline(pipeline);

    pipeline.vertex_shader = library.load("ui_shape.vert");
    pipeline.fragment_shader = library.load("ui_shape.frag");
    pipeline.vertex_input = {.bindings = {{.binding = 0,
                                           .stride = sizeof(UiShape),
                                           .input_rate = rhi::VertexInputRate::Instance}},
                             .attributes = {}};
    const auto attribute = [&](rhi::Format format, std::size_t offset) {
        pipeline.vertex_input.attributes.push_back(
            {.location = static_cast<std::uint32_t>(pipeline.vertex_input.attributes.size()),
             .format = format,
             .offset = static_cast<std::uint32_t>(offset)});
    };
    attribute(rhi::Format::R32G32B32A32_SFLOAT, offsetof(UiShape, rect));
    attribute(rhi::Format::R32G32B32A32_SFLOAT, offsetof(UiShape, radii));
    attribute(rhi::Format::R32G32B32A32_SFLOAT, offsetof(UiShape, border_width));
    attribute(rhi::Format::R8G8B8A8_UNORM, offsetof(UiShape, fill_top));
    attribute(rhi::Format::R8G8B8A8_UNORM, offsetof(UiShape, fill_bottom));
    attribute(rhi::Format::R8G8B8A8_UNORM, offsetof(UiShape, border));
    attribute(rhi::Format::R8G8B8A8_UNORM, offsetof(UiShape, shadow));
    try {
        created.shapes = device_.create_graphics_pipeline(pipeline);
    } catch (...) {
        device_.destroy_pipeline(created.draws);
        throw;
    }
    return created;
}

void UiRenderer::destroy_pipelines(const Pipelines& pipelines) {
    for (const rhi::PipelineHandle pipeline : {pipelines.draws, pipelines.shapes}) {
        if (pipeline.valid()) {
            device_.destroy_pipeline(pipeline);
        }
    }
}

UiRenderer::~UiRenderer() {
    for (ImTextureData* texture : platform_->Textures) {
        if (textures_.contains(texture)) {
            destroy_texture(*texture);
        }
    }
    io_->BackendRendererUserData = nullptr;
    io_->BackendRendererName = nullptr;
    io_->BackendFlags &=
        ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);
    platform_->ClearRendererHandlers();

    // Textures ImGui no longer lists.
    for (const auto& [data, texture] : textures_) {
        device_.destroy_texture(texture.texture);
    }
    for (const SlotBuffers& slot : slots_) {
        for (const rhi::BufferHandle buffer : {slot.vertices, slot.indices, slot.shapes}) {
            if (buffer.valid()) {
                device_.destroy_buffer(buffer);
            }
        }
    }
    destroy_pipelines(capture_pipelines_);
    destroy_pipelines(pipelines_);
}

void UiRenderer::destroy_texture(ImTextureData& texture) {
    if (const auto it = textures_.find(&texture); it != textures_.end()) {
        device_.destroy_texture(it->second.texture);
        images_.remove(it->second.token);
        textures_.erase(it);
    }
    failed_.erase(&texture);
    texture.SetTexID(ImTextureID_Invalid);
    texture.SetStatus(ImTextureStatus_Destroyed);
}

void UiRenderer::update_texture(ImTextureData& texture) {
    if (texture.Status == ImTextureStatus_WantDestroy) {
        destroy_texture(texture);
        return;
    }
    if (texture.Status != ImTextureStatus_WantCreate &&
        texture.Status != ImTextureStatus_WantUpdates) {
        return;
    }
    // The RHI uploads whole textures, so an update (new glyphs) rebuilds it: the atlas grows rarely
    // and is small. The old texture stays until the frames that sample it have completed.
    std::string reason;
    const rhi::Texture created = create_texture_from(device_, texture, reason);
    if (!created.valid()) {
        ++stats_.texture_failures;
        if (failed_.insert(&texture).second) {
            AURORE_LOG_ERROR("EditorUI",
                             "ImGui texture {} ({}x{}) could not be created ({}); its draws are "
                             "skipped until it is.",
                             texture.UniqueID, texture.Width, texture.Height, reason);
        }
        return;
    }
    failed_.erase(&texture);
    ++stats_.texture_uploads;
    const rhi::SampledTextureView view{.image = created.image};
    if (const auto it = textures_.find(&texture); it != textures_.end()) {
        device_.destroy_texture(it->second.texture);
        it->second.texture = created;
        images_.update(it->second.token, view);
        texture.SetTexID(it->second.token);
    } else {
        const ImageToken token = images_.add(view);
        textures_.emplace(&texture, Texture{.texture = created, .token = token});
        texture.SetTexID(token);
    }
    texture.SetStatus(ImTextureStatus_OK);
}

bool UiRenderer::reserve(std::size_t vertex_bytes, std::size_t index_bytes,
                         std::size_t shape_bytes) {
    // A buffer always exists, even for a frame of callbacks only.
    vertex_bytes = std::max<std::size_t>(vertex_bytes, 1);
    index_bytes = std::max<std::size_t>(index_bytes, 1);
    // Replaces a buffer smaller than `needed`; the device keeps the old one until the frames that
    // read it have completed. Throws what create_buffer throws, the buffer unchanged.
    const auto grow = [this](rhi::BufferHandle& buffer, std::size_t& capacity, std::size_t needed,
                             rhi::BufferUsage usage) {
        if (capacity >= needed) {
            return;
        }
        const std::size_t size = grown(capacity, needed);
        const rhi::BufferHandle created = device_.create_buffer(
            {.size = size, .usage = usage, .memory = rhi::MemoryUsage::CpuToGpu});
        if (buffer.valid()) {
            device_.destroy_buffer(buffer);
        }
        buffer = created;
        capacity = size;
    };
    try {
        for (SlotBuffers& slot : slots_) {
            grow(slot.vertices, slot.vertex_capacity, vertex_bytes, rhi::BufferUsage::VertexBuffer);
            grow(slot.indices, slot.index_capacity, index_bytes, rhi::BufferUsage::IndexBuffer);
            // Only once there are shapes: 0 bytes need no buffer.
            grow(slot.shapes, slot.shape_capacity, shape_bytes, rhi::BufferUsage::VertexBuffer);
        }
    } catch (const std::exception& error) {
        if (!std::exchange(growth_failed_, true)) {
            AURORE_LOG_ERROR(
                "EditorUI",
                "The UI buffers could not grow to {} vertex, {} index and {} shape bytes ({}); "
                "the UI is not drawn until they can.",
                vertex_bytes, index_bytes, shape_bytes, error.what());
        }
        return false;
    }
    growth_failed_ = false;
    stats_.buffer_bytes = 0;
    for (const SlotBuffers& slot : slots_) {
        stats_.buffer_bytes += slot.vertex_capacity + slot.index_capacity + slot.shape_capacity;
    }
    return true;
}

bool UiRenderer::prepare(ImDrawData& data) {
    ready_ = false;
    stats_.draws = 0;
    stats_.missing_images = 0;
    stats_.callbacks = 0;
    if (data.Textures != nullptr) {
        for (ImTextureData* texture : *data.Textures) {
            if (texture->Status != ImTextureStatus_OK) {
                update_texture(*texture);
            }
        }
    }
    translate_draw_data(data, reset_render_state, frame_);
    stats_.shapes = static_cast<std::uint32_t>(frame_.shapes.size());
    stats_.clipped = frame_.clipped;
    stats_.invalid = frame_.invalid;
    stats_.vertices = frame_.vertices.size();
    stats_.indices = frame_.indices.size();
    if (frame_.width == 0 || frame_.commands.empty()) {
        return false;
    }
    if (!reserve(frame_.vertices.size() * sizeof(ImDrawVert),
                 frame_.indices.size() * sizeof(std::uint32_t),
                 frame_.shapes.size() * sizeof(UiShape))) {
        return false;
    }
    ready_ = true;
    return true;
}

void UiRenderer::bind_state(rhi::CommandList& commands, rhi::PipelineHandle pipeline,
                            const SlotBuffers& buffers) const {
    commands.bind_pipeline(pipeline);
    commands.push_constants(pipeline, &frame_.constants, sizeof(frame_.constants));
    const std::uint64_t offset = 0;
    commands.bind_vertex_buffers(0, {&buffers.vertices, 1}, {&offset, 1});
    commands.bind_index_buffer(buffers.indices);
}

void UiRenderer::record(rhi::CommandList& commands) {
    stats_.draws = 0;
    stats_.missing_images = 0;
    stats_.callbacks = 0;
    if (std::exchange(ready_, false)) {
        draw(commands, pipelines_);
    }
}

bool UiRenderer::prepare() {
    return prepare(*ImGui::GetDrawData());
}

std::optional<UiCapture> UiRenderer::capture(const std::array<float, 4>& clear_color) {
    ImDrawData* const data = ImGui::GetDrawData();
    return data != nullptr ? capture(*data, clear_color) : std::nullopt;
}

std::optional<UiCapture> UiRenderer::capture(ImDrawData& data,
                                             const std::array<float, 4>& clear_color) {
    if (!prepare(data)) {
        return std::nullopt;
    }
    constexpr rhi::Format kFormat = rhi::Format::R8G8B8A8_SRGB; // what the readback takes
    if (!capture_pipelines_.draws.valid()) {
        capture_pipelines_ = create_pipelines(kFormat);
    }
    struct Target {
        rhi::Device& device;
        rhi::ImageHandle image;
        Target(rhi::Device& owner, rhi::ImageHandle created) : device(owner), image(created) {}
        Target(const Target&) = delete;
        Target& operator=(const Target&) = delete;
        Target(Target&&) = delete;
        Target& operator=(Target&&) = delete;
        ~Target() {
            if (image.valid()) {
                device.destroy_image(image);
            }
        }
    };
    UiCapture result{.width = frame_.width, .height = frame_.height, .rgba = {}};
    const Target target(device_, device_.create_image({.width = result.width,
                                                       .height = result.height,
                                                       .format = kFormat,
                                                       .usage = rhi::ImageUsage::ColorAttachment |
                                                                rhi::ImageUsage::Sampled |
                                                                rhi::ImageUsage::TransferSrc}));
    if (!target.image.valid()) {
        return std::nullopt;
    }
    const bool submitted = device_.render_frame([&](rhi::CommandList& commands) {
        render_graph::TransientPool transients(device_);
        render_graph::RenderGraph graph(transients);
        graph.add_pass(
            {.name = "Window capture",
             .color = {{.image = graph.import_image("window capture", {.image = target.image}),
                        .clear = clear_color}},
             .execute = [&](rhi::CommandList& pass) { draw(pass, capture_pipelines_); }});
        // The window shows this frame too.
        graph.add_pass({.name = "Window",
                        .color = {{.image = graph.import_swapchain_image(), .clear = clear_color}},
                        .execute = [&](rhi::CommandList& pass) { record(pass); }});
        graph.compile();
        graph.execute(commands);
    });
    if (!submitted) {
        return std::nullopt;
    }
    auto rgba = device_.read_image_rgba8_sync(target.image, 0, 0, result.width, result.height);
    if (!rgba) {
        return std::nullopt;
    }
    result.rgba = std::move(*rgba);
    return result;
}

void UiRenderer::draw_shapes(rhi::CommandList& commands, rhi::PipelineHandle pipeline,
                             const SlotBuffers& buffers, const UiShapes& shapes) const {
    commands.bind_pipeline(pipeline);
    commands.push_constants(pipeline, &frame_.constants, sizeof(frame_.constants));
    const std::uint64_t offset = 0;
    commands.bind_vertex_buffers(0, {&buffers.shapes, 1}, {&offset, 1});
    commands.set_scissor(shapes.scissor);
    commands.draw_indexed(6, frame_.shape_indices, shapes.count, shapes.first);
}

void UiRenderer::draw(rhi::CommandList& commands, const Pipelines& pipelines) {
    const rhi::PipelineHandle pipeline = pipelines.draws;
    // The slot's previous frame has completed, so nothing on the GPU reads these buffers.
    const SlotBuffers& buffers = slots_.at(commands.frame_slot());
    device_.upload_buffer_data(buffers.vertices, 0, frame_.vertices.data(),
                               frame_.vertices.size() * sizeof(ImDrawVert));
    device_.upload_buffer_data(buffers.indices, 0, frame_.indices.data(),
                               frame_.indices.size() * sizeof(std::uint32_t));
    if (!frame_.shapes.empty()) {
        device_.upload_buffer_data(buffers.shapes, 0, frame_.shapes.data(),
                                   frame_.shapes.size() * sizeof(UiShape));
    }

    UiRenderState state{.commands = &commands, .pipeline = pipeline};
    struct StateScope {
        ImGuiPlatformIO& platform;
        explicit StateScope(ImGuiPlatformIO& io) : platform(io) {}
        StateScope(const StateScope&) = delete;
        StateScope& operator=(const StateScope&) = delete;
        StateScope(StateScope&&) = delete;
        StateScope& operator=(StateScope&&) = delete;
        ~StateScope() {
            platform.Renderer_RenderState = nullptr;
        }
    } scope{*platform_};
    platform_->Renderer_RenderState = &state;

    bind_state(commands, pipeline, buffers);
    ImageToken bound = kNoImage;
    for (const UiCommand& command : frame_.commands) {
        if (const auto* draw = std::get_if<UiDraw>(&command)) {
            const std::optional<rhi::SampledTextureView> view = images_.find(draw->image);
            if (!view) {
                ++stats_.missing_images;
                continue;
            }
            if (draw->image != bound) {
                try {
                    commands.bind_group(
                        pipeline, kImageGroup,
                        {{.name = "image", .value = *view},
                         {.name = "linear_clamp", .value = rhi::StaticSampler::LinearClamp}});
                } catch (const std::invalid_argument&) {
                    // The device logged it: an image destroyed before its token was removed.
                    ++stats_.missing_images;
                    bound = kNoImage;
                    continue;
                }
                bound = draw->image;
            }
            commands.set_scissor(draw->scissor);
            commands.draw_indexed(draw->index_count, draw->first_index);
            ++stats_.draws;
        } else if (const auto* shapes = std::get_if<UiShapes>(&command)) {
            draw_shapes(commands, pipelines.shapes, buffers, *shapes);
            bind_state(commands, pipeline, buffers);
            bound = kNoImage;
        } else if (const auto* callback = std::get_if<UiCallback>(&command)) {
            callback->command->UserCallback(callback->list, callback->command);
            ++stats_.callbacks;
        } else {
            bind_state(commands, pipeline, buffers);
            bound = kNoImage;
        }
    }
    commands.set_scissor(rhi::kWholeRenderArea);
}

} // namespace aurore::editor::ui
