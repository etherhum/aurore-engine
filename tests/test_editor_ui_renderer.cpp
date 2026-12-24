// The editor's ImGui renderer on the fake device (ADR-0047 Decision 3, 0047:T012): draw data
// translated to absolute 32-bit indices and framebuffer scissors, ImGui's textures created,
// rebuilt and destroyed, the buffers of each frame slot, callbacks, refused resources and
// teardown. The GPU readback is test_gpu_editor_ui.cpp.

#include <aurore/gpu_layouts/ui.hpp>
#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <imgui.h>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../editor/ui/draw_translation.hpp"
#include "../editor/ui/ui_renderer.hpp"
#include "counting_device.hpp"
#include "log_capture.hpp"

using namespace aurore;
using editor::ui::ImageToken;
using editor::ui::kNoImage;
using editor::ui::UiCallback;
using editor::ui::UiDraw;
using editor::ui::UiFrame;
using editor::ui::UiRenderer;
using editor::ui::UiRenderState;
using editor::ui::UiResetState;
using editor::ui::UiShape;
using editor::ui::UiShapes;
using rhi::ScissorRect;

namespace {

// The current ImGui context of a test, which writes no file.
class Context {
public:
    Context() : context_(ImGui::CreateContext()) {
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().LogFilename = nullptr;
    }
    ~Context() {
        ImGui::DestroyContext(context_);
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    Context(Context&&) = delete;
    Context& operator=(Context&&) = delete;

private:
    ImGuiContext* context_;
};

ImDrawVert vertex(float x, float y, ImU32 color = IM_COL32_WHITE) {
    ImDrawVert result{};
    result.pos = ImVec2(x, y);
    result.uv = ImVec2(0.0F, 0.0F);
    result.col = color;
    return result;
}

constexpr std::array<unsigned, 6> kQuad{0, 1, 2, 2, 1, 3};

// Four vertices and six indices that start at vertex `first`.
void add_quad(ImDrawList& list, ImVec4 rect, unsigned first, ImU32 color = IM_COL32_WHITE) {
    list.VtxBuffer.push_back(vertex(rect.x, rect.y, color));
    list.VtxBuffer.push_back(vertex(rect.z, rect.y, color));
    list.VtxBuffer.push_back(vertex(rect.x, rect.w, color));
    list.VtxBuffer.push_back(vertex(rect.z, rect.w, color));
    for (const unsigned index : kQuad) {
        list.IdxBuffer.push_back(static_cast<ImDrawIdx>(first + index));
    }
}

ImDrawCmd command(ImVec4 clip, ImTextureID texture, unsigned first_index, unsigned count,
                  unsigned vertex_offset = 0) {
    ImDrawCmd result;
    result.ClipRect = clip;
    result.TexRef._TexID = texture;
    result.IdxOffset = first_index;
    result.ElemCount = count;
    result.VtxOffset = vertex_offset;
    return result;
}

ImDrawCmd command(ImVec4 clip, ImTextureData& texture, unsigned first_index, unsigned count) {
    ImDrawCmd result = command(clip, ImTextureID_Invalid, first_index, count);
    result.TexRef._TexData = &texture;
    return result;
}

ImDrawData draw_data(ImVec2 position, ImVec2 size, ImVec2 scale,
                     std::initializer_list<ImDrawList*> lists) {
    ImDrawData data;
    data.Valid = true;
    data.DisplayPos = position;
    data.DisplaySize = size;
    data.FramebufferScale = scale;
    for (ImDrawList* list : lists) {
        data.CmdLists.push_back(list);
        data.TotalVtxCount += list->VtxBuffer.Size;
        data.TotalIdxCount += list->IdxBuffer.Size;
    }
    data.CmdListsCount = data.CmdLists.Size;
    return data;
}

// What a callback saw, through ImDrawCmd::UserCallbackData.
struct CallbackLog {
    int calls = 0;
    const ImDrawList* list = nullptr;
    UiRenderState state;
};

void record_callback(const ImDrawList* list, const ImDrawCmd* command) {
    auto* log = static_cast<CallbackLog*>(command->UserCallbackData);
    ++log->calls;
    log->list = list;
    if (const auto* state =
            static_cast<const UiRenderState*>(ImGui::GetPlatformIO().Renderer_RenderState)) {
        log->state = *state;
    }
}

// The translation's reset request when no renderer installed its own; never called.
void reset_identifier(const ImDrawList* /*list*/, const ImDrawCmd* /*command*/) {}

ImDrawCmd callback_command(ImDrawCallback callback, CallbackLog* log = nullptr) {
    ImDrawCmd result;
    result.UserCallback = callback;
    result.UserCallbackData = log;
    return result;
}

void fill(ImTextureData& texture, std::uint8_t first) {
    for (int i = 0; i < texture.GetSizeInBytes(); ++i) {
        texture.Pixels[i] = static_cast<unsigned char>(first + i);
    }
}

std::vector<std::uint8_t> pixels_of(const test::CountingDevice& device, rhi::ImageHandle image) {
    const std::vector<std::byte>& held = device.texture_pixels(rhi::Texture{.image = image});
    std::vector<std::uint8_t> bytes(held.size());
    std::memcpy(bytes.data(), held.data(), held.size());
    return bytes;
}

} // namespace

TEST_CASE("ImGui draw data becomes absolute 32-bit indices and framebuffer scissors",
          "[editor][ui]") {
    const Context context;
    ImDrawList first(ImGui::GetDrawListSharedData());
    ImDrawList second(ImGui::GetDrawListSharedData());
    CallbackLog log;

    // The display starts at (100, 50) and spans 64 x 32 points of 2 x 2 pixels each.
    add_quad(first, ImVec4(100.0F, 50.0F, 164.0F, 82.0F), 0);
    first.CmdBuffer.push_back(command(ImVec4(100.0F, 50.0F, 132.0F, 66.0F), 7, 0, 6));
    first.CmdBuffer.push_back(command(ImVec4(200.0F, 50.0F, 210.0F, 60.0F), 7, 0, 6)); // outside
    first.CmdBuffer.push_back(command(ImVec4(90.0F, 40.0F, 110.0F, 60.0F), 8, 0, 6));  // clamped
    first.CmdBuffer.push_back(callback_command(record_callback, &log));
    first.CmdBuffer.push_back(callback_command(reset_identifier));
    first.CmdBuffer.push_back(command(ImVec4(100.0F, 50.0F, 164.0F, 82.0F), 7, 6, 6)); // no indices
    first.CmdBuffer.push_back(command(ImVec4(100.0F, 50.0F, 164.0F, 82.0F), 7, 0, 0)); // empty

    // More vertices than 16-bit indices reach: the last quad through VtxOffset 65536.
    constexpr unsigned kVertices = 70000;
    constexpr unsigned kOffset = 65536;
    second.VtxBuffer.resize(static_cast<int>(kVertices), vertex(0.0F, 0.0F));
    for (const unsigned index : kQuad) {
        second.IdxBuffer.push_back(static_cast<ImDrawIdx>(kVertices - 4 - kOffset + index));
    }
    second.IdxBuffer.push_back(static_cast<ImDrawIdx>(kVertices - kOffset)); // one past the end
    second.CmdBuffer.push_back(command(ImVec4(100.0F, 50.0F, 164.0F, 82.0F), 9, 0, 6, kOffset));
    second.CmdBuffer.push_back(command(ImVec4(100.0F, 50.0F, 164.0F, 82.0F), 9, 6, 1, kOffset));

    const ImDrawData data = draw_data(ImVec2(100.0F, 50.0F), ImVec2(64.0F, 32.0F),
                                      ImVec2(2.0F, 2.0F), {&first, &second});
    UiFrame frame;
    editor::ui::translate_draw_data(data, reset_identifier, frame);

    CHECK(frame.width == 128);
    CHECK(frame.height == 64);
    CHECK(frame.constants.scale[0] == 2.0F / 64.0F);
    CHECK(frame.constants.scale[1] == 2.0F / 32.0F);
    CHECK(frame.constants.translate[0] == -1.0F - (100.0F * 2.0F / 64.0F));
    CHECK(frame.constants.translate[1] == -1.0F - (50.0F * 2.0F / 32.0F));
    CHECK(frame.vertices.size() == 4 + kVertices);
    CHECK(frame.clipped == 1);
    CHECK(frame.invalid == 2);

    REQUIRE(frame.commands.size() == 5);
    const auto& whole = std::get<UiDraw>(frame.commands[0]);
    CHECK(whole.image == 7);
    CHECK(whole.scissor == ScissorRect{0, 0, 64, 32});
    CHECK(whole.first_index == 0);
    CHECK(whole.index_count == 6);
    const auto& clamped = std::get<UiDraw>(frame.commands[1]);
    CHECK(clamped.image == 8);
    CHECK(clamped.scissor == ScissorRect{0, 0, 20, 20});
    CHECK(clamped.first_index == 6);
    const auto& called = std::get<UiCallback>(frame.commands[2]);
    CHECK(called.list == &first);
    CHECK(called.command == &first.CmdBuffer[3]);
    CHECK(std::holds_alternative<UiResetState>(frame.commands[3]));
    const auto& far = std::get<UiDraw>(frame.commands[4]);
    CHECK(far.image == 9);
    CHECK(far.scissor == ScissorRect{0, 0, 128, 64});
    CHECK(far.first_index == 12);

    REQUIRE(frame.indices.size() == 18);
    for (std::size_t i = 0; i < kQuad.size(); ++i) {
        CHECK(frame.indices[i] == kQuad[i]);
        CHECK(frame.indices[6 + i] == kQuad[i]);
        // The second list starts after the first one's 4 vertices.
        CHECK(frame.indices[12 + i] == 4 + kVertices - 4 + kQuad[i]);
    }
    CHECK(frame.indices[12] > std::numeric_limits<std::uint16_t>::max());
}

TEST_CASE("shapes keep their place in the draw order and join when they follow each other",
          "[editor][ui]") {
    const Context context;
    test::CountingDevice device;
    device.enable_frames(true);
    UiRenderer renderer(device);
    const ImageToken view =
        renderer.images().add({.image = device.create_image({.width = 8,
                                                             .height = 8,
                                                             .format = rhi::Format::R8G8B8A8_SRGB,
                                                             .usage = rhi::ImageUsage::Sampled})});

    ImDrawList list(ImGui::GetDrawListSharedData());
    const auto add = [&list](ImVec4 clip, float left) {
        UiShape shape{.rect = {left, 0.0F, left + 4.0F, 4.0F}};
        ImDrawCmd stored = callback_command(editor::ui::shape_callback);
        stored.ClipRect = clip;
        stored.UserCallbackData = &shape;
        stored.UserCallbackDataSize = sizeof(shape);
        // As ImGui stores it: the bytes live in the list.
        stored.UserCallbackDataOffset = list._CallbacksDataBuf.Size;
        list._CallbacksDataBuf.resize(list._CallbacksDataBuf.Size + int{sizeof(shape)});
        std::memcpy(list._CallbacksDataBuf.Data + stored.UserCallbackDataOffset, &shape,
                    sizeof(shape));
        list.CmdBuffer.push_back(stored);
    };
    const ImVec4 whole(0.0F, 0.0F, 16.0F, 16.0F);
    const ImVec4 half(0.0F, 0.0F, 8.0F, 16.0F);
    add_quad(list, whole, 0);
    add(whole, 1.0F);
    add(whole, 2.0F);
    add(half, 3.0F);
    add(ImVec4(20.0F, 0.0F, 30.0F, 16.0F), 4.0F); // outside
    list.CmdBuffer.push_back(command(whole, view, 0, 6));
    add(half, 5.0F);
    for (ImDrawCmd& stored : list.CmdBuffer) {
        if (stored.UserCallback == editor::ui::shape_callback) {
            stored.UserCallbackData = list._CallbacksDataBuf.Data + stored.UserCallbackDataOffset;
        }
    }
    ImDrawData data =
        draw_data(ImVec2(0.0F, 0.0F), ImVec2(16.0F, 16.0F), ImVec2(1.0F, 1.0F), {&list});

    UiFrame frame;
    editor::ui::translate_draw_data(data, reset_identifier, frame);
    CHECK(frame.clipped == 1);
    CHECK(frame.invalid == 0);
    REQUIRE(frame.shapes.size() == 4);
    CHECK(frame.shapes[3].rect.x == 5.0F);
    REQUIRE(frame.commands.size() == 4);
    const auto& joined = std::get<UiShapes>(frame.commands[0]);
    CHECK(joined.first == 0);
    CHECK(joined.count == 2);
    CHECK(std::get<UiShapes>(frame.commands[1]).scissor == ScissorRect{0, 0, 8, 16});
    CHECK(std::holds_alternative<UiDraw>(frame.commands[2]));
    CHECK(std::get<UiShapes>(frame.commands[3]).first == 3);
    // The corners of a shape follow the indices of the lists.
    REQUIRE(frame.shape_indices == 6);
    REQUIRE(frame.indices.size() == 12);
    CHECK(std::equal(kQuad.begin(), kQuad.end(), frame.indices.begin() + 6));

    REQUIRE(renderer.prepare(data));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
    CHECK(renderer.stats().shapes == 4);
    CHECK(renderer.stats().draws == 1);
    const auto& draws = device.last_frame().indexed_draws;
    REQUIRE(draws.size() == 4);
    CHECK(draws[0].first_index == 6);
    CHECK(draws[0].instance_count == 2);
    CHECK(draws[1].first_instance == 2);
    CHECK(draws[2].first_index == 0);
    CHECK(draws[3].first_instance == 3);
    // The draw after shapes has its own pipeline and image again.
    CHECK(device.last_frame().bound_pipelines.size() == 7);
    CHECK(device.last_frame().group_binds.size() == 1);
}

TEST_CASE("an empty or corrupt display translates to nothing", "[editor][ui]") {
    const Context context;
    ImDrawList list(ImGui::GetDrawListSharedData());
    add_quad(list, ImVec4(0.0F, 0.0F, 8.0F, 8.0F), 0);
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 8.0F, 8.0F), 1, 0, 6));
    UiFrame frame;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const auto& [size, scale] : std::initializer_list<std::pair<ImVec2, ImVec2>>{
             {ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F)},
             {ImVec2(8.0F, 8.0F), ImVec2(0.0F, 1.0F)},
             {ImVec2(nan, 8.0F), ImVec2(1.0F, 1.0F)},
             {ImVec2(8.0F, 8.0F), ImVec2(1.0F, -2.0F)},
             {ImVec2(0.5F, 8.0F), ImVec2(1.0F, 1.0F)}}) {
        editor::ui::translate_draw_data(draw_data(ImVec2(0.0F, 0.0F), size, scale, {&list}),
                                        nullptr, frame);
        CHECK(frame.width == 0);
        CHECK(frame.commands.empty());
        CHECK(frame.vertices.empty());
    }
    // A texture ImGui owns gives its current TexID; one never uploaded gives no image.
    ImTextureData uploaded;
    uploaded.SetTexID(42);
    ImTextureData pending;
    list.CmdBuffer.clear();
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 8.0F, 8.0F), uploaded, 0, 6));
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 8.0F, 8.0F), pending, 0, 6));
    editor::ui::translate_draw_data(
        draw_data(ImVec2(0.0F, 0.0F), ImVec2(8.0F, 8.0F), ImVec2(1.0F, 1.0F), {&list}), nullptr,
        frame);
    REQUIRE(frame.commands.size() == 2);
    CHECK(std::get<UiDraw>(frame.commands[0]).image == 42);
    CHECK(std::get<UiDraw>(frame.commands[1]).image == kNoImage);
}

TEST_CASE("the UI renderer creates, rebuilds and destroys ImGui's textures", "[editor][ui]") {
    const Context context;
    test::CountingDevice device;
    const test::LogCapture log("EditorUI");
    UiRenderer renderer(device);

    ImTextureData atlas;
    atlas.Create(ImTextureFormat_RGBA32, 4, 2);
    fill(atlas, 1);
    ImTextureData coverage;
    coverage.Create(ImTextureFormat_Alpha8, 2, 2);
    fill(coverage, 60);
    ImVector<ImTextureData*> textures;
    textures.push_back(&atlas);
    textures.push_back(&coverage);
    // A minimized display draws nothing, but the requests are honoured.
    ImDrawData data = draw_data(ImVec2(0.0F, 0.0F), ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F), {});
    data.Textures = &textures;
    CHECK_FALSE(renderer.prepare(data));

    CHECK(atlas.Status == ImTextureStatus_OK);
    CHECK(coverage.Status == ImTextureStatus_OK);
    const auto token = static_cast<ImageToken>(atlas.TexID);
    REQUIRE(renderer.images().find(token));
    const rhi::ImageHandle first_image = renderer.images().find(token)->image;
    CHECK(pixels_of(device, first_image) ==
          std::vector<std::uint8_t>(atlas.Pixels, atlas.Pixels + atlas.GetSizeInBytes()));
    const rhi::TextureDesc* desc = device.texture_desc(rhi::Texture{.image = first_image});
    REQUIRE(desc != nullptr);
    CHECK(desc->format == rhi::Format::R8G8B8A8_UNORM);
    CHECK(desc->width == 4);
    CHECK(desc->height == 2);
    // Coverage becomes white with that alpha.
    const rhi::ImageHandle coverage_image =
        renderer.images().find(static_cast<ImageToken>(coverage.TexID))->image;
    CHECK(pixels_of(device, coverage_image) ==
          std::vector<std::uint8_t>{255, 255, 255, 60, 255, 255, 255, 61, 255, 255, 255, 62, 255,
                                    255, 255, 63});
    CHECK(renderer.stats().texture_uploads == 2);

    // New glyphs: a whole rebuild under the same token; the old texture is released.
    atlas.Pixels[0] = 200;
    atlas.Status = ImTextureStatus_WantUpdates;
    CHECK_FALSE(renderer.prepare(data));
    CHECK(atlas.Status == ImTextureStatus_OK);
    CHECK(static_cast<ImageToken>(atlas.TexID) == token);
    const rhi::ImageHandle rebuilt = renderer.images().find(token)->image;
    CHECK(rebuilt != first_image);
    CHECK(pixels_of(device, rebuilt)[0] == 200);
    CHECK(device.textures_destroyed() == 1);

    // A refused rebuild keeps the previous texture and is tried again, logged once.
    device.throw_texture_creation(true);
    atlas.Status = ImTextureStatus_WantUpdates;
    CHECK_FALSE(renderer.prepare(data));
    CHECK_FALSE(renderer.prepare(data));
    CHECK(atlas.Status == ImTextureStatus_WantUpdates);
    CHECK(renderer.images().find(token)->image == rebuilt);
    CHECK(renderer.stats().texture_failures == 2);
    CHECK(log.count("could not be created") == 1);
    device.throw_texture_creation(false);
    CHECK_FALSE(renderer.prepare(data));
    CHECK(atlas.Status == ImTextureStatus_OK);
    CHECK(renderer.stats().texture_uploads == 4);

    // A destroy request ends the texture and its token.
    const auto coverage_token = static_cast<ImageToken>(coverage.TexID);
    coverage.WantDestroyNextFrame = true;
    coverage.Status = ImTextureStatus_WantDestroy;
    CHECK_FALSE(renderer.prepare(data));
    CHECK(coverage.Status == ImTextureStatus_Destroyed);
    CHECK(coverage.TexID == ImTextureID_Invalid);
    CHECK_FALSE(renderer.images().find(coverage_token));
    CHECK(device.live_textures() == 1);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("a capture without an image releases its target", "[editor][ui]") {
    const Context context;
    test::CountingDevice device;
    UiRenderer renderer(device);
    constexpr std::array<float, 4> kBlack{0.0F, 0.0F, 0.0F, 1.0F};
    ImDrawData empty = draw_data(ImVec2(0.0F, 0.0F), ImVec2(0.0F, 0.0F), ImVec2(1.0F, 1.0F), {});
    CHECK_FALSE(renderer.capture(empty, kBlack));
    CHECK(device.images_created() == 0);

    ImDrawList list(ImGui::GetDrawListSharedData());
    add_quad(list, ImVec4(0.0F, 0.0F, 8.0F, 8.0F), 0);
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 8.0F, 8.0F), 1, 0, 6));
    ImDrawData data =
        draw_data(ImVec2(0.0F, 0.0F), ImVec2(8.0F, 8.0F), ImVec2(2.0F, 2.0F), {&list});
    CHECK_FALSE(renderer.capture(data, kBlack)); // the device skips the frame
    device.enable_frames(true);
    CHECK_FALSE(renderer.capture(data, kBlack)); // no readback
    CHECK(device.images_created() == 2);
    CHECK(device.live_images() == 0);
}

TEST_CASE("the UI renderer writes the frame slot's buffers and records its draws in order",
          "[editor][ui]") {
    const Context context;
    test::CountingDevice device;
    device.enable_frames(true);
    UiRenderer renderer(device);

    ImTextureData atlas;
    atlas.Create(ImTextureFormat_RGBA32, 2, 2);
    ImVector<ImTextureData*> textures;
    textures.push_back(&atlas);
    // A view's colour image, registered by its panel, and a token removed since.
    const rhi::ImageHandle view =
        device.create_image({.width = 8,
                             .height = 8,
                             .format = rhi::Format::R8G8B8A8_SRGB,
                             .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled});
    const ImageToken view_token = renderer.images().add({.image = view});
    const ImageToken stale = renderer.images().add({.image = view});
    renderer.images().remove(stale);

    CallbackLog log;
    ImDrawList list(ImGui::GetDrawListSharedData());
    add_quad(list, ImVec4(0.0F, 0.0F, 16.0F, 16.0F), 0);
    add_quad(list, ImVec4(0.0F, 0.0F, 8.0F, 8.0F), 4, IM_COL32(255, 0, 0, 255));
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 16.0F, 16.0F), atlas, 0, 6));
    list.CmdBuffer.push_back(command(ImVec4(4.0F, 4.0F, 12.0F, 12.0F), view_token, 6, 6));
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 16.0F, 16.0F), stale, 0, 6));
    list.CmdBuffer.push_back(callback_command(record_callback, &log));
    list.CmdBuffer.push_back(
        callback_command(ImGui::GetPlatformIO().DrawCallback_ResetRenderState));
    list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 16.0F, 16.0F), atlas, 0, 6));
    ImDrawData data =
        draw_data(ImVec2(0.0F, 0.0F), ImVec2(16.0F, 16.0F), ImVec2(1.0F, 1.0F), {&list});
    data.Textures = &textures;

    REQUIRE(renderer.prepare(data));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
    const test::CountingDevice::FrameCommandList& frame = device.last_frame();
    const rhi::ImageHandle atlas_image =
        renderer.images().find(static_cast<ImageToken>(atlas.TexID))->image;

    // The reset binds the pipeline, the push constants and the buffers again.
    CHECK(frame.bound_pipelines ==
          std::vector<rhi::PipelineHandle>{renderer.pipeline(), renderer.pipeline()});
    REQUIRE(frame.push_constant_log.size() == 2);
    gpu_layouts::UiPushConstants constants{};
    std::memcpy(&constants, frame.push_constant_log[0].second.data(), sizeof(constants));
    CHECK(constants.scale[0] == 2.0F / 16.0F);
    CHECK(constants.translate[0] == -1.0F);
    REQUIRE(frame.group_binds.size() == 3);
    CHECK(frame.group_binds[0].group == "ui_image");
    CHECK(frame.group_binds[0].sampled("image") == atlas_image);
    CHECK(frame.group_binds[1].sampled("image") == view);
    CHECK(frame.group_binds[2].sampled("image") == atlas_image);
    CHECK(frame.scissors ==
          std::vector<ScissorRect>{
              {0, 0, 16, 16}, {4, 4, 8, 8}, {0, 0, 16, 16}, rhi::kWholeRenderArea});
    REQUIRE(frame.indexed_draws.size() == 3);
    CHECK(frame.indexed_draws[1].first_index == 6);
    CHECK(frame.indexed_draws[1].index_count == 6);
    CHECK(renderer.stats().draws == 3);
    CHECK(renderer.stats().missing_images == 1);
    CHECK(renderer.stats().callbacks == 1);
    CHECK(log.calls == 1);
    CHECK(log.list == &list);
    CHECK(log.state.commands != nullptr);
    CHECK(log.state.pipeline == renderer.pipeline());
    CHECK(ImGui::GetPlatformIO().Renderer_RenderState == nullptr);

    // This slot's buffers hold the frame's vertices and absolute indices.
    REQUIRE(frame.vertex_buffers.size() == 2);
    const rhi::BufferHandle first_vertices = frame.vertex_buffers[0];
    const std::vector<ImDrawVert> vertices = device.read_as<ImDrawVert>(first_vertices);
    REQUIRE(vertices.size() >= 8);
    CHECK(vertices[5].pos.x == 8.0F);
    CHECK(vertices[5].col == IM_COL32(255, 0, 0, 255));
    const std::vector<std::uint32_t> indices =
        device.read_as<std::uint32_t>(frame.index_buffers[0]);
    REQUIRE(indices.size() >= 12);
    CHECK(indices[6] == 4);
    CHECK(indices[11] == 7);

    // The next frame records into the other slot's buffers, the third into the first ones again.
    REQUIRE(renderer.prepare(data));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
    const rhi::BufferHandle second_vertices = device.last_frame().vertex_buffers.at(0);
    CHECK(second_vertices != first_vertices);
    REQUIRE(renderer.prepare(data));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
    CHECK(device.last_frame().vertex_buffers.at(0) == first_vertices);

    // A record without a prepare draws nothing.
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
    CHECK(device.last_frame().indexed_draws.empty());
    CHECK(device.last_frame().scissors.empty());
}

TEST_CASE("the UI buffers grow in every slot and a refused growth draws nothing", "[editor][ui]") {
    const Context context;
    test::CountingDevice device;
    device.enable_frames(true);
    const test::LogCapture log("EditorUI");
    UiRenderer renderer(device);
    const ImageToken image =
        renderer.images().add({.image = device.create_image({.width = 1,
                                                             .height = 1,
                                                             .format = rhi::Format::R8G8B8A8_UNORM,
                                                             .usage = rhi::ImageUsage::Sampled})});
    const auto frame_with = [&](ImDrawList& list, unsigned vertices) {
        list.VtxBuffer.resize(static_cast<int>(vertices), vertex(0.0F, 0.0F));
        list.IdxBuffer.resize(0);
        list.CmdBuffer.resize(0);
        // A quad at the end, through VtxOffset as ImGui does beyond 65535 vertices.
        const unsigned offset = vertices - 4;
        for (const unsigned index : kQuad) {
            list.IdxBuffer.push_back(static_cast<ImDrawIdx>(index));
        }
        list.CmdBuffer.push_back(command(ImVec4(0.0F, 0.0F, 8.0F, 8.0F), image, 0, 6, offset));
        return draw_data(ImVec2(0.0F, 0.0F), ImVec2(8.0F, 8.0F), ImVec2(1.0F, 1.0F), {&list});
    };
    const auto draws = [&] {
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
        return device.last_frame().indexed_draws.size();
    };

    ImDrawList list(ImGui::GetDrawListSharedData());
    ImDrawData data = frame_with(list, 4);
    REQUIRE(renderer.prepare(data));
    CHECK(draws() == 1);
    // A vertex and an index buffer for each of the two slots, at the starting capacity.
    CHECK(device.buffers_created() == 4);
    CHECK(renderer.stats().buffer_bytes == std::size_t{4} * 64 * 1024);

    // 70000 vertices: both slots' vertex buffers are replaced; the indices still fit.
    data = frame_with(list, 70000);
    REQUIRE(renderer.prepare(data));
    CHECK(device.buffers_created() == 6);
    CHECK(device.buffers_destroyed() == 2);
    CHECK(device.live_buffers() == 4);
    CHECK(draws() == 1);
    CHECK(device.read_as<std::uint32_t>(device.last_frame().index_buffers.at(0))[0] == 69996);

    // A refused growth: nothing is drawn, the old buffers stay, the failure is logged once.
    device.fail_creation_at(device.buffers_created() + 1);
    data = frame_with(list, 200000);
    CHECK_FALSE(renderer.prepare(data));
    CHECK(draws() == 0);
    CHECK(device.live_buffers() == 4);
    CHECK(log.count("could not grow") == 1);
    // The next attempt succeeds.
    REQUIRE(renderer.prepare(data));
    CHECK(draws() == 1);
    CHECK(device.live_buffers() == 4);
    CHECK(device.invalid_destroys() == 0);
}

TEST_CASE("the UI renderer is the context's renderer backend until it is destroyed",
          "[editor][ui]") {
    test::CountingDevice device;
    device.enable_frames(true);
    CHECK_THROWS_AS(UiRenderer(device), std::logic_error); // no context

    const Context context;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(320.0F, 180.0F);
    io.DeltaTime = 1.0F / 60.0F;
    const auto frame = [&](float font_size, const char* text) {
        ImGui::NewFrame();
        // A window of a given size, which ImGui shows from its first frame.
        ImGui::SetNextWindowSize(ImVec2(300.0F, 160.0F));
        ImGui::Begin("Window");
        ImGui::PushFont(nullptr, font_size);
        ImGui::TextUnformatted(text);
        ImGui::PopFont();
        ImGui::End();
        ImGui::Render();
    };
    {
        UiRenderer renderer(device);
        CHECK((io.BackendFlags & ImGuiBackendFlags_RendererHasTextures) != 0);
        CHECK((io.BackendFlags & ImGuiBackendFlags_RendererHasVtxOffset) != 0);
        CHECK(std::string_view(io.BackendRendererName) == "aurore_ui_rhi");
        CHECK_THROWS_AS(UiRenderer(device), std::logic_error); // a second backend

        // A real ImGui frame: the font atlas is created on demand and the text sampled from it.
        frame(13.0F, "Aurore");
        REQUIRE(renderer.prepare(*ImGui::GetDrawData()));
        ImTextureData* atlas = io.Fonts->TexData;
        CHECK(atlas->Status == ImTextureStatus_OK);
        CHECK(renderer.images().find(static_cast<ImageToken>(atlas->TexID)));
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
        CHECK(renderer.stats().draws > 0);
        CHECK(renderer.stats().missing_images == 0);

        // Glyphs at a new size are added to the atlas, which is rebuilt or replaced.
        const std::uint32_t uploads = renderer.stats().texture_uploads;
        frame(48.0F, "Zephyr 0123456789");
        REQUIRE(renderer.prepare(*ImGui::GetDrawData()));
        CHECK(renderer.stats().texture_uploads > uploads);
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.record(cmd); }));
        CHECK(renderer.stats().draws > 0);
        CHECK(renderer.stats().missing_images == 0);
    }
    // Everything is released, and ImGui may hand its textures to another backend.
    CHECK(device.live_textures() == 0);
    CHECK(device.live_buffers() == 0);
    CHECK(device.invalid_destroys() == 0);
    CHECK(io.BackendRendererUserData == nullptr);
    CHECK(io.BackendRendererName == nullptr);
    CHECK((io.BackendFlags & ImGuiBackendFlags_RendererHasTextures) == 0);
    const bool reset_cleared = ImGui::GetPlatformIO().DrawCallback_ResetRenderState == nullptr;
    CHECK(reset_cleared);
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        CHECK(texture->TexID == ImTextureID_Invalid);
        CHECK(texture->Status != ImTextureStatus_OK);
    }
}
