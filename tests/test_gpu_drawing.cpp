// The conventions of drawing on a real GPU: where a vertex lands, which side of a triangle is its
// front, what a depth test keeps, and draws whose arguments the GPU wrote. Hidden (gpu_bench.hpp);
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

TEST_CASE("indirect draws read the arguments a shader wrote", "[.][gpu][rhi]") {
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
        const rhi::BufferHandle source = bench.buffer(std::as_bytes(std::span(records)));
        const rhi::BufferHandle arguments =
            bench.buffer(sizeof(records), rhi::BufferUsage::IndirectBuffer);
        const rhi::PipelineHandle copy = bench.compute_pipeline(R"(
struct PassResources { StructuredBuffer<uint> source; RWStructuredBuffer<uint> arguments; };
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(36, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    pass.arguments[id.x] = pass.source[id.x];
}
)");
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        const rhi::PipelineHandle pipeline =
            device.create_graphics_pipeline(test::color_pipeline(vertex, fragment));
        const rhi::ImageHandle target = bench.target(kSize);
        REQUIRE(bench.draw_into(
            {.color_image = target, .clear_color = kBlue},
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
            },
            [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(copy);
                cmd.bind_group(copy, "pass",
                               {{"source", rhi::BufferRange{.buffer = source}},
                                {"arguments", rhi::BufferRange{.buffer = arguments}}});
                cmd.dispatch(1, 1, 1);
                cmd.memory_barrier(ResourceState::ComputeWrite,
                                   ResourceState::IndirectArgumentRead);
            }));
        const std::array<Rgba, 4> expected{test::srgb(kGreen), test::srgb(kBlue),
                                           test::srgb(kWhite), test::srgb(kBlue)};
        CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t) {
            return expected.at(x / 4);
        }) == "none");
        for (const rhi::BufferHandle buffer : {vertices, indices, source, arguments}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_image(target);
        device.destroy_pipeline(copy);
        device.destroy_pipeline(pipeline);
    }
    log.check_clean();
}
