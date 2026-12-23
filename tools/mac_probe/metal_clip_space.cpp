// Where Vulkan's clip space lands on Metal, and which winding is the front face (0048:T004). Three
// ways to draw the same y-down quad: as it is, with a viewport of negative height, and with y
// negated in the vertex shader.

#include <array>

#include "metal_probe.hpp"

namespace probe {
namespace {

constexpr std::uint32_t kSize = 16;

constexpr std::string_view kShader = R"(
#include <metal_stdlib>
using namespace metal;
struct Constants { float y_sign; };
struct Fragment { float4 position [[position]]; float2 clip; };
struct Targets { float4 placed [[color(0)]]; float4 slopes [[color(1)]]; };
vertex Fragment vertex_main(uint id [[vertex_id]], constant packed_float2* positions [[buffer(1)]],
                            constant Constants& constants [[buffer(0)]]) {
    const float2 clip = positions[id];
    return {float4(clip.x, clip.y * constants.y_sign, 0.25, 1.0), clip};
}
fragment Targets fragment_main(Fragment in [[stage_in]], bool front [[front_facing]]) {
    return {float4(in.position.xyz, front ? 1.0 : 2.0), float4(dfdx(in.clip), dfdy(in.clip))};
}
)";

struct Method {
    std::string_view name;
    bool flipped_viewport;
    float y_sign;
};
constexpr std::array kMethods{Method{"viewport of positive height", false, 1.0F},
                              Method{"viewport of negative height", true, 1.0F},
                              Method{"y negated in the vertex shader", false, -1.0F}};

// The clip coordinate of the edge before a pixel.
constexpr float edge(float pixel) {
    return pixel / (static_cast<float>(kSize) / 2.0F) - 1.0F;
}

// Columns 2 to 6 and rows 3 to 11 from the top left with +y down, as in the engine's conformance
// case. The first six vertices wind clockwise in that space, the next six the other way.
constexpr auto kPositions = [] {
    constexpr std::array<float, 2> tl{edge(2), edge(3)};
    constexpr std::array<float, 2> tr{edge(7), edge(3)};
    constexpr std::array<float, 2> br{edge(7), edge(12)};
    constexpr std::array<float, 2> bl{edge(2), edge(12)};
    return std::array{tl, tr, br, tl, br, bl, tl, br, tr, tl, bl, br};
}();

struct Picture {
    std::uint32_t top = kSize; // rows
    std::uint32_t bottom = 0;
    std::uint32_t covered = 0;
    std::uint32_t front = 0; // pixels
    bool consistent = true;  // position, depth and x are the pixel's own
    float clip_y_step = 0.0F;
};

class Drawing {
public:
    explicit Drawing(Gpu& gpu)
        : gpu_(gpu), table_(gpu.argument_table()),
          positions_(gpu.buffer(std::span<const std::array<float, 2>>(kPositions))) {
        const auto library = gpu.library(kShader);
        const auto vertex = Gpu::function(library.get(), "vertex_main");
        const auto fragment = Gpu::function(library.get(), "fragment_main");
        const auto desc = make<MTL4::RenderPipelineDescriptor>();
        desc->setVertexFunctionDescriptor(vertex.get());
        desc->setFragmentFunctionDescriptor(fragment.get());
        const auto format =
            texture_2d(MTL::PixelFormatRGBA32Float, kSize, MTL::TextureUsageRenderTarget);
        for (std::size_t target = 0; target < targets_.size(); ++target) {
            desc->colorAttachments()->object(target)->setPixelFormat(MTL::PixelFormatRGBA32Float);
            targets_[target] = gpu.texture(format.get());
            pixels_[target] = gpu.buffer(kSize * kSize * sizeof(Pixel));
        }
        pipeline_ = gpu.render(desc.get());
    }

    Picture draw(const Method& method, bool clockwise, MTL::Winding winding, MTL::CullMode cull,
                 std::uint32_t scissor_rows = kSize) {
        const auto constants = gpu_.buffer(std::span<const float>(&method.y_sign, 1));
        gpu_.run([&](MTL4::CommandBuffer& commands) {
            const auto pass = make<MTL4::RenderPassDescriptor>();
            for (std::size_t target = 0; target < targets_.size(); ++target) {
                auto* const attachment = pass->colorAttachments()->object(target);
                attachment->setTexture(targets_[target].get());
                attachment->setLoadAction(MTL::LoadActionClear);
                attachment->setStoreAction(MTL::StoreActionStore);
                attachment->setClearColor(MTL::ClearColor(0.0, 0.0, 0.0, 0.0));
            }
            MTL4::RenderCommandEncoder& encoder = *commands.renderCommandEncoder(pass.get());
            constexpr double kExtent = kSize;
            encoder.setViewport(method.flipped_viewport
                                    ? MTL::Viewport{0.0, kExtent, kExtent, -kExtent, 0.0, 1.0}
                                    : MTL::Viewport{0.0, 0.0, kExtent, kExtent, 0.0, 1.0});
            encoder.setScissorRect({0, 0, kSize, scissor_rows});
            encoder.setRenderPipelineState(pipeline_.get());
            encoder.setFrontFacingWinding(winding);
            encoder.setCullMode(cull);
            table_->setAddress(constants->gpuAddress(), 0);
            table_->setAddress(positions_->gpuAddress(), 1);
            encoder.setArgumentTable(table_.get(), MTL::RenderStageVertex);
            encoder.drawPrimitives(MTL::PrimitiveTypeTriangle, NS::UInteger(clockwise ? 0 : 6),
                                   NS::UInteger(6));
            encoder.endEncoding();
            for (std::size_t target = 0; target < targets_.size(); ++target) {
                copy_to_buffer(commands, targets_[target].get(), pixels_[target].get(),
                               sizeof(Pixel));
            }
        });
        return read();
    }

private:
    using Pixel = std::array<float, 4>;

    Picture read() const {
        Picture picture;
        const auto placed = contents<Pixel>(pixels_[0]);
        const auto slopes = contents<Pixel>(pixels_[1]);
        for (std::uint32_t y = 0; y < kSize; ++y) {
            for (std::uint32_t x = 0; x < kSize; ++x) {
                const Pixel& pixel = placed[y * kSize + x];
                if (pixel[3] == 0.0F) {
                    continue;
                }
                ++picture.covered;
                picture.top = std::min(picture.top, y);
                picture.bottom = std::max(picture.bottom, y);
                picture.front += pixel[3] == 1.0F ? 1 : 0;
                picture.clip_y_step = slopes[y * kSize + x][3];
                picture.consistent = picture.consistent && x >= 2 && x < 7 &&
                                     pixel[0] == static_cast<float>(x) + 0.5F &&
                                     pixel[1] == static_cast<float>(y) + 0.5F && pixel[2] == 0.25F;
            }
        }
        return picture;
    }

    Gpu& gpu_;
    Ref<MTL4::ArgumentTable> table_;
    Ref<MTL::Buffer> positions_;
    Ref<MTL::RenderPipelineState> pipeline_;
    std::array<Ref<MTL::Texture>, 2> targets_;
    std::array<Ref<MTL::Buffer>, 2> pixels_;
};

} // namespace

void clip_space(Gpu& gpu) {
    Drawing drawing(gpu);
    constexpr std::uint32_t kPixels = 5 * 9;
    for (const Method& method : kMethods) {
        const Picture picture =
            drawing.draw(method, true, MTL::WindingClockwise, MTL::CullModeNone);
        require(picture.covered == kPixels && picture.consistent,
                "the quad, its fragment positions or its depth are wrong");
        const bool upright = picture.top == 3 && picture.bottom == 11;
        require(upright || (picture.top == 4 && picture.bottom == 12),
                "neither upright nor mirrored");
        // A mirrored picture also reverses how the quad winds on the screen.
        const bool screen_clockwise = upright;
        const bool front_as_seen = (picture.front == kPixels) == screen_clockwise;
        measured("{}: rows {} to {} ({}), dfdy of clip y {:+}, the front face winds as named {}",
                 method.name, picture.top, picture.bottom, upright ? "as Vulkan" : "mirrored",
                 picture.clip_y_step,
                 front_as_seen ? "on the screen" : "in clip space with y up, not on the screen");

        for (const bool clockwise : {true, false}) {
            for (const MTL::Winding winding :
                 {MTL::WindingClockwise, MTL::WindingCounterClockwise}) {
                const Picture seen = drawing.draw(method, clockwise, winding, MTL::CullModeNone);
                const bool front = seen.front == kPixels;
                require(front || seen.front == 0, "one quad has both faces");
                const bool named = (clockwise == upright) == (winding == MTL::WindingClockwise);
                require((front == named) == front_as_seen, "the two windings follow other rules");
                for (const MTL::CullMode cull : {MTL::CullModeFront, MTL::CullModeBack}) {
                    const bool culled = cull == (front ? MTL::CullModeFront : MTL::CullModeBack);
                    require(drawing.draw(method, clockwise, winding, cull).covered ==
                                (culled ? 0 : kPixels),
                            "culling does not follow the front face");
                }
            }
        }

        const Picture cut = drawing.draw(method, true, MTL::WindingClockwise, MTL::CullModeNone, 8);
        require(cut.top == picture.top && cut.bottom == 7,
                "the scissor does not count from the top");
    }
    measured(
        "culling agrees with the front face in 24 combinations, the scissor counts from the top");
}

} // namespace probe
