// Hidden: it needs a real GPU and its validation, which CI does not have (KI-0001).
// Run it with `aurore_ui_tests "[gpu]"`. The editor's ImGui renderer (ADR-0047 Decision 3,
// 0047:T012) read back from the GPU: a display origin and a 2x framebuffer, straight alpha, clip
// rectangles, more than 65535 vertices, a view image registered by token, a stale token, an atlas
// rebuild, frames recorded without readback in between, and a real ImGui frame.

#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <imgui.h>
#include <memory>
#include <string>
#include <vector>

#include "../editor/ui/ui_renderer.hpp"
#include "log_capture.hpp"

using namespace aurore;
using editor::ui::ImageToken;
using editor::ui::UiRenderer;

namespace {

constexpr std::uint32_t kSize = 32;
using Rgba = std::array<std::uint8_t, 4>;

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

std::uint8_t unorm(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}
// What an sRGB attachment stores for a linear colour.
Rgba srgb(float r, float g, float b, float a) {
    const auto encode = [](float c) {
        return unorm(c <= 0.0031308F ? c * 12.92F : (1.055F * std::pow(c, 1.0F / 2.4F)) - 0.055F);
    };
    return {encode(r), encode(g), encode(b), unorm(a)};
}
bool near(const Rgba& actual, const Rgba& expected) {
    for (std::size_t c = 0; c < 4; ++c) {
        if (std::abs(int{actual[c]} - int{expected[c]}) > 1) {
            return false;
        }
    }
    return true;
}

ImDrawVert vertex(float x, float y, ImU32 color) {
    ImDrawVert result{};
    result.pos = ImVec2(x, y);
    result.uv = ImVec2(0.5F, 0.5F);
    result.col = color;
    return result;
}

// A quad in display coordinates at vertex `first` of the list's vertices, `index_base` subtracted
// from its indices (the command's VtxOffset).
void add_quad(ImDrawList& list, ImVec4 rect, ImU32 color, unsigned index_base = 0) {
    const auto first = static_cast<unsigned>(list.VtxBuffer.Size) - index_base;
    list.VtxBuffer.push_back(vertex(rect.x, rect.y, color));
    list.VtxBuffer.push_back(vertex(rect.z, rect.y, color));
    list.VtxBuffer.push_back(vertex(rect.x, rect.w, color));
    list.VtxBuffer.push_back(vertex(rect.z, rect.w, color));
    for (const unsigned index : {0U, 1U, 2U, 2U, 1U, 3U}) {
        list.IdxBuffer.push_back(static_cast<ImDrawIdx>(first + index));
    }
}

ImDrawCmd command(ImVec4 clip, ImTextureRef texture, unsigned first_index,
                  unsigned vertex_offset = 0) {
    ImDrawCmd result;
    result.ClipRect = clip;
    result.TexRef = texture;
    result.IdxOffset = first_index;
    result.ElemCount = 6;
    result.VtxOffset = vertex_offset;
    return result;
}

ImTextureRef user_image(ImageToken token) {
    ImTextureRef ref;
    ref._TexID = token;
    return ref;
}

void fill(ImTextureData& texture, Rgba texel) {
    for (int i = 0; i < texture.Width * texture.Height; ++i) {
        std::ranges::copy(texel, texture.Pixels + (std::ptrdiff_t{i} * 4));
    }
}

} // namespace

TEST_CASE("the editor's ImGui renderer draws, clips and samples on the GPU",
          "[.][gpu][editor][ui]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    const test::LogCapture rhi_log("RHI");
    const test::LogCapture ui_log("EditorUI");
    const Context context;
    platform::InputSystem input;
    const std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 320, .height = 180, .hidden = true}, input);
    {
        const std::unique_ptr<rhi::Device> device =
            rhi::Device::create({.window = window->native_window(),
                                 .width = window->pixel_size().width,
                                 .height = window->pixel_size().height,
                                 .enable_validation = true});
        editor::ui::UiRendererDesc desc;
        desc.color_format = rhi::Format::R8G8B8A8_SRGB;
        auto renderer = std::make_unique<UiRenderer>(*device, desc);

        const auto create_target = [&](std::uint32_t size) {
            return device->create_image({.width = size,
                                         .height = size,
                                         .format = rhi::Format::R8G8B8A8_SRGB,
                                         .usage = rhi::ImageUsage::ColorAttachment |
                                                  rhi::ImageUsage::Sampled |
                                                  rhi::ImageUsage::TransferSrc});
        };
        // A panel's view: rendered green earlier in each frame, sampled through its token.
        const rhi::ImageHandle view = create_target(4);
        const ImageToken view_token = renderer->images().add({.image = view});
        const ImageToken stale = renderer->images().add({.image = view});
        renderer->images().remove(stale);

        // ImGui's texture: white, later rebuilt black.
        ImTextureData texture;
        texture.Create(ImTextureFormat_RGBA32, 2, 2);
        fill(texture, {255, 255, 255, 255});
        ImVector<ImTextureData*> textures;
        textures.push_back(&texture);

        // The display starts at (100, 100) and spans 16 x 16 points of 2 x 2 pixels.
        const ImVec4 whole(100.0F, 100.0F, 116.0F, 116.0F);
        ImDrawList blend(ImGui::GetDrawListSharedData());
        add_quad(blend, whole, IM_COL32(255, 0, 0, 128));
        blend.CmdBuffer.push_back(command(whole, texture.GetTexRef(), 0));
        ImDrawList clipped(ImGui::GetDrawListSharedData());
        add_quad(clipped, whole, IM_COL32_WHITE);
        clipped.CmdBuffer.push_back(
            command(ImVec4(104.0F, 104.0F, 108.0F, 108.0F), user_image(view_token), 0));
        // A stale token over everything: skipped.
        add_quad(clipped, whole, IM_COL32_BLACK);
        clipped.CmdBuffer.push_back(command(whole, user_image(stale), 6));
        // Beyond 65535 vertices: an opaque yellow quad at the end, through VtxOffset.
        constexpr unsigned kVertices = 70000;
        constexpr unsigned kOffset = 65536;
        ImDrawList far(ImGui::GetDrawListSharedData());
        far.VtxBuffer.resize(static_cast<int>(kVertices - 4), vertex(0.0F, 0.0F, IM_COL32_BLACK));
        add_quad(far, ImVec4(110.0F, 100.0F, 116.0F, 104.0F), IM_COL32(255, 255, 0, 255), kOffset);
        far.CmdBuffer.push_back(command(whole, texture.GetTexRef(), 0, kOffset));

        ImDrawData data;
        data.Valid = true;
        data.DisplayPos = ImVec2(100.0F, 100.0F);
        data.DisplaySize = ImVec2(16.0F, 16.0F);
        data.FramebufferScale = ImVec2(2.0F, 2.0F);
        for (ImDrawList* list : {&blend, &clipped, &far}) {
            data.CmdLists.push_back(list);
        }
        data.CmdListsCount = data.CmdLists.Size;
        data.Textures = &textures;

        constexpr std::array<float, 4> kBlue{0.0F, 0.0F, 1.0F, 1.0F};
        constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};
        // One frame: the view, then the UI over a blue target.
        const auto render = [&](rhi::ImageHandle target) {
            return device->render_frame([&](rhi::CommandList& cmd) {
                cmd.transition_image(view, rhi::ResourceState::Undefined,
                                     rhi::ResourceState::ColorAttachmentWrite);
                cmd.begin_offscreen_rendering({.color_image = view, .clear_color = kGreen});
                cmd.end_rendering();
                cmd.transition_image(view, rhi::ResourceState::ColorAttachmentWrite,
                                     rhi::ResourceState::ShaderReadOnly);
                cmd.transition_image(target, rhi::ResourceState::Undefined,
                                     rhi::ResourceState::ColorAttachmentWrite);
                cmd.begin_offscreen_rendering({.color_image = target, .clear_color = kBlue});
                renderer->record(cmd);
                cmd.end_rendering();
                cmd.transition_image(target, rhi::ResourceState::ColorAttachmentWrite,
                                     rhi::ResourceState::ShaderReadOnly);
            });
        };
        const auto mismatches =
            [&](rhi::ImageHandle image,
                const std::function<Rgba(std::uint32_t, std::uint32_t)>& expected) {
                const std::vector<std::uint8_t> read =
                    device->read_image_rgba8_sync(image, 0, 0, kSize, kSize).value_or({});
                REQUIRE(read.size() == std::size_t{kSize} * kSize * 4);
                std::vector<std::string> wrong;
                for (std::uint32_t y = 0; y < kSize; ++y) {
                    for (std::uint32_t x = 0; x < kSize; ++x) {
                        const std::size_t at = ((std::size_t{y} * kSize) + x) * 4;
                        const Rgba actual{read[at], read[at + 1], read[at + 2], read[at + 3]};
                        if (!near(actual, expected(x, y))) {
                            wrong.push_back(
                                std::to_string(x) + "," + std::to_string(y) + "=" +
                                std::to_string(actual[0]) + "/" + std::to_string(actual[1]) + "/" +
                                std::to_string(actual[2]) + "/" + std::to_string(actual[3]));
                        }
                    }
                }
                return wrong;
            };
        // The vertex colour's alpha, 128 of 255, straight over opaque blue in linear space.
        const float alpha = 128.0F / 255.0F;
        const Rgba green = srgb(0.0F, 1.0F, 0.0F, 1.0F);
        const Rgba yellow = srgb(1.0F, 1.0F, 0.0F, 1.0F);
        // The view's clip (104..108 in points) is pixels 8..15; the yellow quad pixels 20..31 x
        // 0..7.
        // `corner` is the yellow quad times the texture.
        const auto expected = [&](const Rgba& blended, const Rgba& corner) {
            return [&, blended, corner](std::uint32_t x, std::uint32_t y) {
                if (x >= 8 && x < 16 && y >= 8 && y < 16) {
                    return green;
                }
                if (x >= 20 && y < 8) {
                    return corner;
                }
                return blended;
            };
        };

        const rhi::ImageHandle target = create_target(kSize);
        REQUIRE(renderer->prepare(data));
        REQUIRE(render(target));
        CHECK(mismatches(target, expected(srgb(alpha, 0.0F, 1.0F - alpha, 1.0F), yellow)).empty());
        CHECK(renderer->stats().draws == 3);
        CHECK(renderer->stats().missing_images == 1);

        // New pixels rebuild the texture under the same token: red times black, half over blue,
        // and the yellow quad black.
        const ImTextureID token = texture.TexID;
        fill(texture, {0, 0, 0, 255});
        texture.Status = ImTextureStatus_WantUpdates;
        REQUIRE(renderer->prepare(data));
        CHECK(texture.TexID == token);
        REQUIRE(render(target));
        CHECK(mismatches(target, expected(srgb(0.0F, 0.0F, 1.0F - alpha, 1.0F),
                                          srgb(0.0F, 0.0F, 0.0F, 1.0F)))
                  .empty());

        // Frames recorded back to back, each into its own image and with its own colour, read back
        // only at the end: no frame overwrote the vertices of one still on the GPU.
        constexpr std::size_t kFrames = 6;
        std::vector<rhi::ImageHandle> images;
        fill(texture, {255, 255, 255, 255});
        texture.Status = ImTextureStatus_WantUpdates;
        const auto shade = [](std::size_t frame) {
            return static_cast<std::uint8_t>(40 * (frame + 1));
        };
        for (std::size_t frame = 0; frame < kFrames; ++frame) {
            for (ImDrawVert& corner : blend.VtxBuffer) {
                corner.col = IM_COL32(shade(frame), 0, 0, 255);
            }
            images.push_back(create_target(kSize));
            REQUIRE(renderer->prepare(data));
            REQUIRE(render(images.back()));
        }
        for (std::size_t frame = 0; frame < kFrames; ++frame) {
            // A vertex colour is sRGB: an opaque one is stored as written.
            const Rgba red{shade(frame), 0, 0, 255};
            CAPTURE(frame);
            CHECK(mismatches(images[frame], expected(red, yellow)).empty());
            device->destroy_image(images[frame]);
        }

        // A real ImGui frame: its font atlas is created on demand; nothing is skipped.
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(static_cast<float>(kSize), static_cast<float>(kSize));
        io.DeltaTime = 1.0F / 60.0F;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        // A window of a given size, which ImGui shows from its first frame.
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(kSize), static_cast<float>(kSize)));
        ImGui::Begin("UI");
        ImGui::TextUnformatted("Aurore");
        ImGui::End();
        ImGui::Render();
        REQUIRE(renderer->prepare(*ImGui::GetDrawData()));
        REQUIRE(render(target));
        CHECK(renderer->stats().draws > 0);
        CHECK(renderer->stats().missing_images == 0);

        // An empty display draws nothing and needs no buffer.
        data.DisplaySize = ImVec2(0.0F, 0.0F);
        CHECK_FALSE(renderer->prepare(data));

        // A renderer of the window captures the same draws: every pixel as in the target, in
        // framebuffer pixels, as often as asked. The view's image still rests in ShaderReadOnly.
        data.DisplaySize = ImVec2(16.0F, 16.0F);
        texture.Status = ImTextureStatus_WantUpdates;
        REQUIRE(renderer->prepare(data));
        REQUIRE(render(target));
        const std::vector<std::uint8_t> drawn =
            device->read_image_rgba8_sync(target, 0, 0, kSize, kSize).value_or({});
        REQUIRE(drawn.size() == std::size_t{kSize} * kSize * 4);
        renderer.reset();
        renderer = std::make_unique<UiRenderer>(*device);
        clipped.CmdBuffer[0].TexRef = user_image(renderer->images().add({.image = view}));
        const ImageToken removed = renderer->images().add({.image = view});
        renderer->images().remove(removed);
        clipped.CmdBuffer[1].TexRef = user_image(removed);
        texture.Status = ImTextureStatus_WantCreate;
        for (int round = 0; round < 2; ++round) {
            const auto captured = renderer->capture(data, kBlue);
            REQUIRE(captured);
            CHECK(captured->width == kSize);
            CHECK(captured->height == kSize);
            CHECK(captured->rgba == drawn);
        }

        renderer.reset();
        device->destroy_image(target);
        device->destroy_image(view);
        device->wait_idle();
    }
    CHECK(rhi_log.count("validation=true") == 1);
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
    CHECK(ui_log.count("[error]") == 0);
}

TEST_CASE("shapes have clean edges at densities 1 and 2", "[.][gpu][editor][ui]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    const test::LogCapture ui_log("EditorUI");
    const Context context;
    platform::InputSystem input;
    const std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 320, .height = 180, .hidden = true}, input);
    {
        const std::unique_ptr<rhi::Device> device =
            rhi::Device::create({.window = window->native_window(),
                                 .width = window->pixel_size().width,
                                 .height = window->pixel_size().height,
                                 .enable_validation = true});
        UiRenderer renderer(*device);
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(64.0F, 64.0F);
        io.DeltaTime = 1.0F / 60.0F;

        const Rgba fill{63, 125, 235, 255};
        const Rgba border{228, 230, 234, 255};
        const Rgba lower{20, 60, 90, 255};
        const Rgba white{255, 255, 255, 255};
        for (const std::uint32_t density : {1U, 2U}) {
            CAPTURE(density);
            io.DisplayFramebufferScale =
                ImVec2(static_cast<float>(density), static_cast<float>(density));
            ImGui::NewFrame();
            ImDrawList& list = *ImGui::GetBackgroundDrawList();
            // A border of one point and round corners, on whole points.
            editor::ui::add_shape(list, {.rect = {8.0F, 8.0F, 40.0F, 24.0F},
                                         .radii = {6.0F, 6.0F, 6.0F, 0.0F},
                                         .border_width = 1.0F,
                                         .fill_top = IM_COL32(63, 125, 235, 255),
                                         .fill_bottom = IM_COL32(63, 125, 235, 255),
                                         .border = IM_COL32(228, 230, 234, 255)});
            // A gradient with a shadow below.
            editor::ui::add_shape(list, {.rect = {8.0F, 36.0F, 40.0F, 48.0F},
                                         .shadow_size = 6.0F,
                                         .shadow_offset = 2.0F,
                                         .fill_top = IM_COL32(63, 125, 235, 255),
                                         .fill_bottom = IM_COL32(20, 60, 90, 255),
                                         .shadow = IM_COL32(0, 0, 0, 255)});
            // Clipped to its left half, and covered by a rectangle of ImGui's added after it.
            list.PushClipRect(ImVec2(48.0F, 8.0F), ImVec2(52.0F, 40.0F));
            editor::ui::add_shape(list, {.rect = {48.0F, 8.0F, 56.0F, 24.0F},
                                         .fill_top = IM_COL32(63, 125, 235, 255),
                                         .fill_bottom = IM_COL32(63, 125, 235, 255)});
            list.AddRectFilled(ImVec2(48.0F, 16.0F), ImVec2(56.0F, 24.0F),
                               IM_COL32(20, 60, 90, 255));
            list.PopClipRect();
            ImGui::Render();

            const auto image = renderer.capture(*ImGui::GetDrawData(), {1.0F, 1.0F, 1.0F, 1.0F});
            REQUIRE(image);
            REQUIRE(image->width == 64 * density);
            // The first (or last) pixel of the point at (x, y).
            const auto pixel = [&](std::uint32_t x, std::uint32_t y, bool last = false) {
                const std::uint32_t inner = last ? density - 1 : 0;
                const std::size_t at =
                    (((std::size_t{y} * density) + inner) * image->width + (x * density) + inner) *
                    4;
                return Rgba{image->rgba[at], image->rgba[at + 1], image->rgba[at + 2],
                            image->rgba[at + 3]};
            };
            // Straight edges fall on whole pixels: nothing outside, the whole border, the fill.
            CHECK(near(pixel(7, 16, true), white));
            CHECK(near(pixel(8, 16), border));
            CHECK(near(pixel(8, 16, true), border));
            CHECK(near(pixel(9, 16), fill));
            CHECK(near(pixel(38, 16, true), fill));
            CHECK(near(pixel(39, 16), border));
            CHECK(near(pixel(40, 16), white));
            CHECK(near(pixel(24, 7, true), white));
            CHECK(near(pixel(24, 8), border));
            // Three round corners, and the square one at the bottom left.
            CHECK(near(pixel(8, 8), white));
            CHECK(near(pixel(39, 8, true), white));
            CHECK(near(pixel(39, 23, true), white));
            CHECK(near(pixel(8, 23, true), border));

            CHECK(pixel(24, 37)[2] > pixel(24, 46)[2]);
            CHECK(std::abs(int{pixel(24, 47, true)[2]} - int{lower[2]}) < 12);
            // The shadow fades with the distance, reaches further below than above, and ends.
            CHECK(pixel(24, 48)[0] < pixel(24, 50)[0]);
            CHECK(pixel(24, 50)[0] < pixel(24, 53)[0]);
            CHECK(pixel(24, 49)[0] < pixel(24, 34)[0]);
            CHECK(near(pixel(24, 57), white));

            CHECK(near(pixel(51, 10, true), fill));
            CHECK(near(pixel(52, 10), white));
            CHECK(near(pixel(50, 20), lower));
        }
        device->wait_idle();
    }
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
    CHECK(ui_log.count("[error]") == 0);
}
