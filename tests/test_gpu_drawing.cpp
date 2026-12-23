// The conventions of drawing on a real GPU: where a vertex lands, which side of a triangle is its
// front, what a depth test keeps, and what each draw reads and writes. Hidden (gpu_bench.hpp);
// run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using rhi::ResourceState;
using test::color_quad;
using test::ColorQuad;
using test::Rgba;

namespace {

constexpr std::uint32_t kSize = 16;
constexpr std::array<float, 4> kBlue{0.0F, 0.0F, 1.0F, 1.0F};
constexpr std::array<float, 4> kRed{1.0F, 0.0F, 0.0F, 1.0F};
constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};
constexpr std::array<float, 4> kWhite{1.0F, 1.0F, 1.0F, 1.0F};

// The clip-space coordinate of the edge before pixel `pixel`.
constexpr float edge(std::uint32_t pixel) {
    return static_cast<float>(pixel) / (static_cast<float>(kSize) / 2.0F) - 1.0F;
}

// Quads and the pipelines that draw them.
class Quads {
public:
    Quads(test::GpuBench& bench, std::span<const ColorQuad> quads)
        : bench_(bench),
          vertices_(bench.buffer(std::as_bytes(quads), rhi::BufferUsage::VertexBuffer)),
          indices_(bench.buffer(std::as_bytes(std::span(test::kQuadIndices)),
                                rhi::BufferUsage::IndexBuffer)) {}
    ~Quads() {
        for (const rhi::BufferHandle buffer : {vertices_, indices_}) {
            bench_.device().destroy_buffer(buffer);
        }
    }
    Quads(const Quads&) = delete;
    Quads& operator=(const Quads&) = delete;
    Quads(Quads&&) = delete;
    Quads& operator=(Quads&&) = delete;

    void draw(rhi::CommandList& cmd, rhi::PipelineHandle pipeline, std::size_t quad) const {
        const std::uint64_t offset = quad * sizeof(ColorQuad);
        cmd.bind_pipeline(pipeline);
        cmd.bind_vertex_buffers(0, {&vertices_, 1}, {&offset, 1});
        cmd.bind_index_buffer(indices_);
        cmd.draw_indexed(static_cast<std::uint32_t>(test::kQuadIndices.size()));
    }

private:
    test::GpuBench& bench_;
    rhi::BufferHandle vertices_;
    rhi::BufferHandle indices_;
};

} // namespace

TEST_CASE("clip space, fragment positions and depth have one orientation", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // Columns 2 to 6 and rows 3 to 11 from the top-left corner: no flip or exchange of the axes
        // gives the same picture. +y points down.
        const std::array<ColorQuad, 1> quads{
            color_quad(edge(2), edge(3), edge(7), edge(12), kWhite, 0.25F)};
        const Quads mesh(bench, quads);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, R"(
[shader("fragment")] float4 main(float4 position : SV_Position, float4 color : COLOR0) : SV_Target {
    return float4(position.xy / 16.0, position.z, 1.0) * color;
}
)");
        const rhi::PipelineHandle pipeline =
            device.create_graphics_pipeline(test::color_pipeline(vertex, fragment));
        const rhi::ImageHandle target = bench.target(kSize);
        REQUIRE(bench.draw_into({.color_image = target, .clear_color = kBlue},
                                [&](rhi::CommandList& cmd) { mesh.draw(cmd, pipeline, 0); }));
        CHECK(bench.mismatches(target, kSize, [](std::uint32_t x, std::uint32_t y) {
            // A fragment is at the centre of its pixel, from the top left.
            return x >= 2 && x < 7 && y >= 3 && y < 12
                       ? test::srgb({(static_cast<float>(x) + 0.5F) / 16.0F,
                                     (static_cast<float>(y) + 0.5F) / 16.0F, 0.25F, 1.0F})
                       : test::srgb(kBlue);
        }) == "none");
        // The comparison itself can fail.
        CHECK(bench
                  .mismatches(target, kSize,
                              [](std::uint32_t, std::uint32_t) { return test::srgb(kBlue); })
                  .starts_with("45 pixels differ: 2,3="));
        device.destroy_image(target);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}

TEST_CASE("the front face is the one that winds as named on the screen", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // The left quad winds clockwise as seen on the screen, the right one the other way: its
        // left and right corners are exchanged.
        const std::array<ColorQuad, 2> quads{color_quad(-1.0F, -1.0F, 0.0F, 1.0F, kWhite),
                                             color_quad(1.0F, -1.0F, 0.0F, 1.0F, kWhite)};
        const Quads mesh(bench, quads);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, R"(
[shader("fragment")] float4 main(float4 color : COLOR0, bool front : SV_IsFrontFace) : SV_Target {
    return front ? float4(0.0, 1.0, 0.0, 1.0) : float4(1.0, 0.0, 0.0, 1.0);
}
)");
        const rhi::ImageHandle target = bench.target(kSize);
        for (const rhi::FrontFace face :
             {rhi::FrontFace::Clockwise, rhi::FrontFace::CounterClockwise}) {
            for (const rhi::CullMode cull :
                 {rhi::CullMode::None, rhi::CullMode::Front, rhi::CullMode::Back}) {
                CAPTURE(static_cast<int>(face), static_cast<int>(cull));
                rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
                desc.front_face = face;
                desc.cull_mode = cull;
                const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
                REQUIRE(bench.draw_into({.color_image = target, .clear_color = kBlue},
                                        [&](rhi::CommandList& cmd) {
                                            mesh.draw(cmd, pipeline, 0);
                                            mesh.draw(cmd, pipeline, 1);
                                        }));
                CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t) {
                    const bool front = (x < kSize / 2) == (face == rhi::FrontFace::Clockwise);
                    const bool culled =
                        cull == (front ? rhi::CullMode::Front : rhi::CullMode::Back);
                    return test::srgb(culled ? kBlue : front ? kGreen : kRed);
                }) == "none");
                device.destroy_pipeline(pipeline);
            }
        }
        device.destroy_image(target);
    }
    log.check_clean();
}

TEST_CASE("a depth test keeps what its comparison names", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // Four columns: nearer than, at and beyond the cleared depth, then two draws on each other
        // whose result shows whether the first one wrote its depth.
        const std::array<ColorQuad, 5> quads{
            color_quad(edge(0), -1.0F, edge(4), 1.0F, kGreen, 0.25F),
            color_quad(edge(4), -1.0F, edge(8), 1.0F, kGreen, 0.5F),
            color_quad(edge(8), -1.0F, edge(12), 1.0F, kGreen, 0.75F),
            color_quad(edge(12), -1.0F, edge(16), 1.0F, kGreen, 0.125F),
            color_quad(edge(12), -1.0F, edge(16), 1.0F, kRed, 0.375F)};
        const Quads mesh(bench, quads);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        const rhi::ImageHandle target = bench.target(kSize);
        const rhi::ImageHandle depth =
            device.create_image({.width = kSize,
                                 .height = kSize,
                                 .format = rhi::Format::D32_SFLOAT,
                                 .usage = rhi::ImageUsage::DepthStencilAttachment});
        struct Comparison {
            rhi::CompareOp compare;
            std::array<bool, 3> passes; // a depth of 0.25, 0.5 and 0.75 against 0.5
        };
        constexpr std::array<Comparison, 4> kComparisons{
            {{rhi::CompareOp::Less, {true, false, false}},
             {rhi::CompareOp::LessOrEqual, {true, true, false}},
             {rhi::CompareOp::Greater, {false, false, true}},
             {rhi::CompareOp::GreaterOrEqual, {false, true, true}}}};
        for (const Comparison& comparison : kComparisons) {
            for (const bool write : {true, false}) {
                CAPTURE(static_cast<int>(comparison.compare), write);
                rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
                desc.depth_test_enable = true;
                desc.depth_write_enable = write;
                desc.depth_attachment_format = rhi::Format::D32_SFLOAT;
                desc.depth_compare = comparison.compare;
                const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
                REQUIRE(bench.draw_into({.color_image = target,
                                         .depth_image = depth,
                                         .clear_color = kBlue,
                                         .clear_depth = 0.5F},
                                        [&](rhi::CommandList& cmd) {
                                            for (std::size_t quad = 0; quad < quads.size();
                                                 ++quad) {
                                                mesh.draw(cmd, pipeline, quad);
                                            }
                                        }));
                // Both depths of the last column are nearer than the cleared one. Behind the first
                // draw, the second passes only against the cleared depth.
                const bool nearer = comparison.passes[0];
                const std::array<float, 4> last = nearer ? (write ? kGreen : kRed) : kBlue;
                CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t) {
                    const std::size_t column = x / 4;
                    return test::srgb(column == 3                    ? last
                                      : comparison.passes.at(column) ? kGreen
                                                                     : kBlue);
                }) == "none");
                device.destroy_pipeline(pipeline);
            }
        }
        device.destroy_image(depth);
        device.destroy_image(target);
    }
    log.check_clean();
}

TEST_CASE("indirect draws read every record of their buffer", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // One column per quad.
        const std::array<ColorQuad, 4> quads{color_quad(edge(0), -1.0F, edge(4), 1.0F, kGreen),
                                             color_quad(edge(4), -1.0F, edge(8), 1.0F, kRed),
                                             color_quad(edge(8), -1.0F, edge(12), 1.0F, kWhite),
                                             color_quad(edge(12), -1.0F, edge(16), 1.0F, kRed)};
        const rhi::BufferHandle vertices =
            bench.buffer(std::as_bytes(std::span(quads)), rhi::BufferUsage::VertexBuffer);
        // The quad at index 0, then the one after it at index 6.
        const std::array<std::uint32_t, 12> index_data{0, 1, 2, 2, 1, 3, 4, 5, 6, 6, 5, 7};
        const rhi::BufferHandle indices =
            bench.buffer(std::as_bytes(std::span(index_data)), rhi::BufferUsage::IndexBuffer);

        // Records 32 bytes apart, 16 bytes into the buffer, with words between them that would
        // draw something else: the first quad; the second without an instance; the third, through
        // the second half of the indices; the last one, which the draw count leaves out.
        constexpr std::uint32_t kJunk = 3;
        const std::array<std::uint32_t, 36> records{
            kJunk, kJunk, kJunk, kJunk,                         //
            6,     1,     0,     0,     0, kJunk, kJunk, kJunk, //
            6,     0,     0,     4,     0, kJunk, kJunk, kJunk, //
            6,     1,     6,     4,     0, kJunk, kJunk, kJunk, //
            6,     1,     0,     12,    0, kJunk, kJunk, kJunk};
        const rhi::BufferHandle arguments =
            bench.buffer(std::as_bytes(std::span(records)), rhi::BufferUsage::IndirectBuffer);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        const rhi::PipelineHandle pipeline =
            device.create_graphics_pipeline(test::color_pipeline(vertex, fragment));
        const rhi::ImageHandle target = bench.target(kSize);
        REQUIRE(bench.draw_into({.color_image = target, .clear_color = kBlue},
                                [&](rhi::CommandList& cmd) {
                                    cmd.bind_pipeline(pipeline);
                                    cmd.bind_vertex_buffer(vertices);
                                    cmd.bind_index_buffer(indices);
                                    cmd.draw_indexed_indirect(arguments, 16, 3, 32);
                                    cmd.draw_indexed_indirect(arguments, 112, 0, 32);
                                    CHECK_THROWS_AS(cmd.draw_indexed_indirect(arguments, 18, 1, 32),
                                                    std::invalid_argument);
                                    CHECK_THROWS_AS(cmd.draw_indexed_indirect(arguments, 16, 2, 16),
                                                    std::invalid_argument);
                                }));
        const std::array<Rgba, 4> expected{test::srgb(kGreen), test::srgb(kBlue),
                                           test::srgb(kWhite), test::srgb(kBlue)};
        CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t) {
            return expected.at(x / 4);
        }) == "none");
        for (const rhi::BufferHandle buffer : {vertices, indices, arguments}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_image(target);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}

TEST_CASE("each draw keeps the push constants of its time", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // One pixel per draw. The vertex stage reads the first 16 bytes, the fragment stage the
        // last 16.
        constexpr std::uint32_t kPixels = 32;
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, R"(
struct Constants { float4 rectangle; float4 unused[6]; float4 color; };
[[vk::push_constant]] Constants pc;
[shader("vertex")] float4 main(uint id : SV_VulkanVertexID) : SV_Position {
    const float2 corner = float2(id & 1, id >> 1);
    return float4(lerp(pc.rectangle.xy, pc.rectangle.zw, corner), 0.0, 1.0);
}
)");
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, R"(
struct Constants { float4 rectangle; float4 unused[6]; float4 color; };
[[vk::push_constant]] Constants pc;
[shader("fragment")] float4 main() : SV_Target { return pc.color; }
)");
        using Constants = std::array<std::array<float, 4>, 8>;
        rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
        desc.vertex_input = {};
        desc.topology = rhi::PrimitiveTopology::TriangleStrip;
        desc.push_constant_size = sizeof(Constants);
        const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
        const rhi::ImageHandle target = bench.target(kPixels);
        const auto color_of = [](std::uint32_t x, std::uint32_t y) {
            return std::array<float, 4>{static_cast<float>(x) / kPixels,
                                        static_cast<float>(y) / kPixels, 0.5F, 1.0F};
        };
        REQUIRE(bench.draw_into(
            {.color_image = target, .clear_color = kBlue}, [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(pipeline);
                const auto at = [](std::uint32_t pixel) {
                    return static_cast<float>(pixel) / (kPixels / 2.0F) - 1.0F;
                };
                for (std::uint32_t y = 0; y < kPixels; ++y) {
                    for (std::uint32_t x = 0; x < kPixels; ++x) {
                        Constants constants{};
                        constants.front() = {at(x), at(y), at(x + 1), at(y + 1)};
                        constants.back() = color_of(x, y);
                        // An odd column pushes its place alone and keeps the colour before it.
                        cmd.push_constants(pipeline, constants.data(),
                                           x % 2 == 0 ? sizeof(constants)
                                                      : sizeof(constants.front()));
                        cmd.draw(4);
                    }
                }
            }));
        CHECK(bench.mismatches(target, kPixels, [&](std::uint32_t x, std::uint32_t y) {
            return test::srgb(color_of(x - x % 2, y));
        }) == "none");
        device.destroy_image(target);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}

TEST_CASE("frames in flight keep their own push constants", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const auto vertex =
            bench.compile_file(rhi::ShaderStage::Vertex, "environment_background.vert.slang");
        // Slow enough for the next frame to be recorded meanwhile.
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, R"(
struct Constants { float4 color; };
[[vk::push_constant]] Constants pc;
[shader("fragment")] float4 main(float4 position : SV_Position) : SV_Target {
    float x = position.x;
    for (int i = 0; i < 4000; ++i) {
        x = frac(sin(x + position.y) * 43758.5);
    }
    return x < 2.0 ? pc.color : float4(0.0);
}
)");
        rhi::GraphicsPipelineDesc desc{};
        desc.vertex_shader = vertex.module_desc();
        desc.fragment_shader = fragment.module_desc();
        desc.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
        desc.push_constant_size = 16;
        const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
        constexpr std::uint32_t kLarge = 512;
        std::array<rhi::ImageHandle, 8> images{};
        const auto color_of = [](std::size_t frame) {
            return std::array<float, 4>{static_cast<float>(frame) / 8.0F, 0.5F, 0.0F, 1.0F};
        };
        // Nothing is read before the last frame.
        for (std::size_t frame = 0; frame < images.size(); ++frame) {
            images.at(frame) = bench.target(kLarge);
            REQUIRE(bench.draw_into({.color_image = images.at(frame), .clear_color = kBlue},
                                    [&](rhi::CommandList& cmd) {
                                        const std::array<float, 4> color = color_of(frame);
                                        cmd.bind_pipeline(pipeline);
                                        cmd.push_constants(pipeline, color.data(), sizeof(color));
                                        cmd.draw(3);
                                    }));
        }
        for (std::size_t frame = 0; frame < images.size(); ++frame) {
            CAPTURE(frame);
            const Rgba expected = test::srgb(color_of(frame));
            CHECK(bench.mismatches(images.at(frame), kLarge, [&](std::uint32_t, std::uint32_t) {
                return expected;
            }) == "none");
            device.destroy_image(images.at(frame));
        }
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}

TEST_CASE("vertex streams step per vertex or per instance from their offsets", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        // The corners of a column 4 pixels wide, after one that must not be read.
        const std::array<std::array<float, 2>, 5> corners{
            {{9.0F, 9.0F}, {0.0F, -1.0F}, {0.5F, -1.0F}, {0.0F, 1.0F}, {0.5F, 1.0F}}};
        struct Instance {
            float x;
            std::array<std::uint8_t, 4> color; // RGBA8, linear
        };
        constexpr std::array<std::uint8_t, 4> kUnread{255, 255, 255, 255};
        const std::array<Instance, 6> instances{{{0.0F, kUnread},
                                                 {0.0F, kUnread},
                                                 {-1.0F, {255, 0, 0, 255}},
                                                 {-0.5F, {0, 255, 0, 255}},
                                                 {0.5F, {0, 128, 255, 255}},
                                                 {0.0F, kUnread}}};
        const rhi::BufferHandle corner_buffer =
            bench.buffer(std::as_bytes(std::span(corners)), rhi::BufferUsage::VertexBuffer);
        const rhi::BufferHandle instance_buffer =
            bench.buffer(std::as_bytes(std::span(instances)), rhi::BufferUsage::VertexBuffer);
        // The quad comes after three indices that draw nothing.
        const std::array<std::uint32_t, 9> index_data{0, 0, 0, 0, 1, 2, 2, 1, 3};
        const rhi::BufferHandle indices =
            bench.buffer(std::as_bytes(std::span(index_data)), rhi::BufferUsage::IndexBuffer);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, R"(
struct VertexOutput {
    float4 position : SV_Position;
    float4 color : COLOR0;
};
[shader("vertex")] VertexOutput main(float2 corner : POSITION, float x : TEXCOORD0, float4 color : COLOR0) {
    VertexOutput output;
    output.position = float4(corner.x + x, corner.y, 0.0, 1.0);
    output.color = color;
    return output;
}
)");
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
        // The instance stream comes first and leaves a gap.
        desc.vertex_input = {
            .bindings = {{.binding = 0,
                          .stride = sizeof(Instance),
                          .input_rate = rhi::VertexInputRate::Instance},
                         {.binding = 2, .stride = sizeof(corners.front())}},
            .attributes = {{.location = 0, .binding = 2, .format = rhi::Format::R32G32_SFLOAT},
                           {.location = 1, .binding = 0, .format = rhi::Format::R32G32_SFLOAT},
                           {.location = 2,
                            .binding = 0,
                            .format = rhi::Format::R8G8B8A8_UNORM,
                            .offset = offsetof(Instance, color)}}};
        const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
        const rhi::ImageHandle target = bench.target(kSize);
        REQUIRE(bench.draw_into(
            {.color_image = target, .clear_color = kBlue}, [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(pipeline);
                constexpr std::uint64_t kFirstInstance = sizeof(Instance);
                constexpr std::uint64_t kFirstCorner = sizeof(corners.front());
                cmd.bind_vertex_buffers(0, {&instance_buffer, 1}, {&kFirstInstance, 1});
                cmd.bind_vertex_buffers(2, {&corner_buffer, 1}, {&kFirstCorner, 1});
                cmd.bind_index_buffer(indices);
                cmd.draw_indexed(6, 3, 3, 1);
                cmd.draw_indexed(6, 3, 0, 0);

                // Refused, so the bindings stay for the last draw, over what is there.
                const std::array<rhi::BufferHandle, 2> wrong{corner_buffer, {}};
                const std::array<std::uint64_t, 2> offsets{};
                CHECK_THROWS_AS(cmd.bind_vertex_buffers(0, wrong, offsets), std::invalid_argument);
                CHECK_THROWS_AS(cmd.bind_vertex_buffers(0, wrong, {}), std::invalid_argument);
                CHECK_THROWS_AS(cmd.bind_vertex_buffers(15, wrong, offsets), std::invalid_argument);
                CHECK_THROWS_AS(cmd.bind_vertex_buffers(0, {}, {}), std::invalid_argument);
                CHECK_THROWS_AS(cmd.draw_indexed(6, 3, 2, ~0U), std::invalid_argument);
                cmd.draw_indexed(6, 3, 1, 1);
            }));
        const std::array<Rgba, 4> expected{test::srgb(kRed), test::srgb(kGreen), test::srgb(kBlue),
                                           test::srgb({0.0F, 128.0F / 255.0F, 1.0F, 1.0F})};
        CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t) {
            return expected.at(x / 4);
        }) == "none");
        for (const rhi::BufferHandle buffer : {corner_buffer, instance_buffer, indices}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_image(target);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}

TEST_CASE("depth-only passes write the layer they name and later passes load it", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const std::array<ColorQuad, 3> quads{color_quad(-1.0F, -1.0F, 0.0F, 1.0F, kWhite, 0.25F),
                                             color_quad(0.0F, -1.0F, 1.0F, 1.0F, kWhite, 0.25F),
                                             color_quad(-1.0F, -1.0F, 1.0F, 1.0F, kGreen, 0.375F)};
        const Quads mesh(bench, quads);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
        desc.depth_attachment_format = rhi::Format::D32_SFLOAT;
        desc.depth_test_enable = true;
        const rhi::PipelineHandle compare = device.create_graphics_pipeline(desc);
        // No fragment stage at all.
        desc.fragment_shader = {};
        desc.color_attachment_format = rhi::Format::Undefined;
        desc.depth_write_enable = true;
        desc.depth_only = true;
        const rhi::PipelineHandle fill = device.create_graphics_pipeline(desc);

        const rhi::ImageHandle depth =
            device.create_image({.width = kSize,
                                 .height = kSize,
                                 .format = rhi::Format::D32_SFLOAT,
                                 .usage = rhi::ImageUsage::DepthStencilAttachment,
                                 .array_layers = 2});
        const std::array<rhi::ImageHandle, 2> targets{bench.target(kSize), bench.target(kSize)};
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
            const auto depth_barrier = [&](ResourceState before) {
                cmd.transition_image(depth, before, ResourceState::DepthAttachmentWrite);
            };
            // The left half of layer 1, then the right half of layer 0.
            depth_barrier(ResourceState::Undefined);
            cmd.begin_shadow_rendering(depth, 1, kSize, 1.0F);
            mesh.draw(cmd, fill, 0);
            cmd.end_rendering();
            depth_barrier(ResourceState::DepthAttachmentWrite);
            cmd.begin_offscreen_rendering(
                {.depth_image = depth, .clear_depth = 0.5F, .depth_layer = 0});
            mesh.draw(cmd, fill, 1);
            cmd.end_rendering();
            // Draws where the layer holds a greater depth.
            for (std::uint32_t layer = 0; layer < targets.size(); ++layer) {
                const rhi::ImageHandle target = targets.at(layer);
                depth_barrier(ResourceState::DepthAttachmentWrite);
                cmd.transition_image(target, ResourceState::Undefined,
                                     ResourceState::ColorAttachmentWrite);
                cmd.begin_offscreen_rendering({.color_image = target,
                                               .depth_image = depth,
                                               .clear_color = kBlue,
                                               .depth_ops = {.load = rhi::LoadOp::Load},
                                               .depth_layer = layer});
                mesh.draw(cmd, compare, 2);
                cmd.end_rendering();
                cmd.transition_image(target, ResourceState::ColorAttachmentWrite,
                                     ResourceState::ShaderReadOnly);
            }
        }));
        for (std::uint32_t layer = 0; layer < targets.size(); ++layer) {
            CAPTURE(layer);
            CHECK(bench.mismatches(targets.at(layer), kSize, [&](std::uint32_t x, std::uint32_t) {
                return test::srgb((x < kSize / 2) == (layer == 0) ? kGreen : kBlue);
            }) == "none");
            device.destroy_image(targets.at(layer));
        }
        device.destroy_image(depth);
        device.destroy_pipeline(fill);
        device.destroy_pipeline(compare);
    }
    log.check_clean();
}

TEST_CASE("the auxiliary attachment clears, takes and keeps unsigned words", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const std::array<ColorQuad, 2> quads{color_quad(-1.0F, -1.0F, 0.0F, 0.0F, kGreen),
                                             color_quad(0.0F, 0.0F, 1.0F, 1.0F, kRed)};
        const Quads mesh(bench, quads);
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, R"(
struct Output { float4 color : SV_Target0; uint2 words : SV_Target1; };
[shader("fragment")] Output main(float4 position : SV_Position, float4 color : COLOR0) {
    Output output;
    output.color = color;
    output.words = uint2(0xFFFFFFFEu, uint(position.x));
    return output;
}
)");
        rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
        desc.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
        const rhi::ImageHandle target = bench.target(kSize);
        const rhi::ImageHandle words = device.create_image(
            {.width = kSize,
             .height = kSize,
             .format = rhi::Format::R32G32_UINT,
             .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc});
        // No float holds these words.
        constexpr std::array<std::uint32_t, 2> kCleared{0xFFFFFFFF, 0x01020305};
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
            const auto draw = [&](std::size_t quad, ResourceState before, rhi::LoadOp load) {
                for (const rhi::ImageHandle image : {target, words}) {
                    cmd.transition_image(image, before, ResourceState::ColorAttachmentWrite);
                }
                cmd.begin_offscreen_rendering(
                    {.color_image = target,
                     .clear_color = kBlue,
                     .auxiliary_color_image = words,
                     .auxiliary_clear_color = {kCleared[0], kCleared[1], 0, 0},
                     .color_ops = {.load = load},
                     .auxiliary_ops = {.load = load}});
                mesh.draw(cmd, pipeline, quad);
                cmd.end_rendering();
            };
            draw(0, ResourceState::Undefined, rhi::LoadOp::Clear);
            draw(1, ResourceState::ColorAttachmentWrite, rhi::LoadOp::Load);
            cmd.transition_image(target, ResourceState::ColorAttachmentWrite,
                                 ResourceState::ShaderReadOnly);
        }));
        const auto half = [](std::uint32_t pixel) { return pixel / (kSize / 2); };
        CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t y) {
            return test::srgb(half(x) != half(y) ? kBlue : half(x) == 0 ? kGreen : kRed);
        }) == "none");
        for (const auto& [x, y] : {std::array{3U, 4U}, std::array{7U, 7U}, std::array{8U, 8U},
                                   std::array{13U, 9U}, std::array{8U, 7U}, std::array{2U, 15U}}) {
            CAPTURE(x, y);
            const auto expected =
                half(x) == half(y) ? std::array<std::uint32_t, 2>{0xFFFFFFFE, x} : kCleared;
            CHECK(device.read_image_pixel_uint2_sync(words, x, y) == expected);
        }
        device.destroy_image(words);
        device.destroy_image(target);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}
