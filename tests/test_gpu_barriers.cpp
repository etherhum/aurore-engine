// What a barrier orders on a real GPU. The work ahead of each barrier is slow, so a missing one
// lets the reader see what was there before. Hidden (gpu_bench.hpp); run it with `aurore_gpu_tests
// "[gpu]"`.

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using State = rhi::ResourceState;
using test::Bytes;

namespace {

constexpr std::uint32_t kSize = 16;
constexpr std::uint32_t kPixels = kSize * kSize;
constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};
constexpr std::array<float, 4> kBlue{0.0F, 0.0F, 1.0F, 1.0F};
constexpr std::array<float, 4> kRed{1.0F, 0.0F, 0.0F, 1.0F};

// Copies words plus a number, long after it began.
constexpr const char* kSlowCopy = R"(
struct PassResources { StructuredBuffer<uint> source; RWStructuredBuffer<uint> destination; };
ParameterBlock<PassResources> pass;
struct Constants { uint count; uint rounds; uint add; };
[[vk::push_constant]] Constants pc;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= pc.count) {
        return;
    }
    float x = float(id.x);
    for (uint i = 0; i < pc.rounds; ++i) {
        x = sin(x) * 1.5 + 0.1;
    }
    pass.destination[id.x] = pass.source[id.x] + pc.add + (x > 10.0 ? 1 : 0);
}
)";

// Green where the buffer has the pixel's index plus one plus the number, red elsewhere.
constexpr const char* kCheckBuffer = R"(
struct PassResources { StructuredBuffer<uint> words; };
ParameterBlock<PassResources> pass;
struct Constants { uint add; };
[[vk::push_constant]] Constants pc;
[shader("fragment")] float4 main(float4 position : SV_Position) : SV_Target {
    const uint2 pixel = uint2(position.xy);
    const uint index = pixel.y * 16 + pixel.x;
    return pass.words[index] == index + 1 + pc.add ? float4(0, 1, 0, 1) : float4(1, 0, 0, 1);
}
)";

constexpr const char* kSlowColor = R"(
struct Constants { float4 color; };
[[vk::push_constant]] Constants pc;
[shader("fragment")] float4 main(float4 position : SV_Position) : SV_Target {
    float x = position.x;
    for (uint i = 0; i < 100000; ++i) {
        x = sin(x) * 1.5 + 0.1;
    }
    return x > 10.0 ? float4(1, 1, 1, 1) : pc.color;
}
)";

// One word per texel: 1 where the image has the color.
constexpr const char* kCheckImage = R"(
struct PassResources { Texture2D<float4> image; RWStructuredBuffer<uint> words; };
ParameterBlock<PassResources> pass;
struct Constants { float4 color; };
[[vk::push_constant]] Constants pc;
[shader("compute")][numthreads(16, 16, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const float4 texel = pass.image.Load(int3(id.xy, 0));
    pass.words[id.y * 16 + id.x] = all(abs(texel - pc.color) < 0.01) ? 1 : 0;
}
)";

// The pixel's index plus one, for kCheckBuffer.
std::vector<std::uint32_t> counting() {
    std::vector<std::uint32_t> words(kPixels);
    for (std::uint32_t i = 0; i < kPixels; ++i) {
        words[i] = i + 1;
    }
    return words;
}

struct Bench {
    test::GpuBench gpu;
    rhi::Device& device = gpu.device();
    rhi::PipelineHandle slow_copy = gpu.compute_pipeline(kSlowCopy, 12);
    rhi::PipelineHandle check_image = gpu.compute_pipeline(kCheckImage, 16);
    shader_system::CompiledShader fullscreen =
        gpu.compile_file(rhi::ShaderStage::Vertex, "environment_background.vert.slang");
    rhi::PipelineHandle check_buffer = fullscreen_pipeline(kCheckBuffer, 4);
    rhi::PipelineHandle slow_color = fullscreen_pipeline(kSlowColor, 16);

    [[nodiscard]] rhi::PipelineHandle fullscreen_pipeline(const char* source, std::uint32_t push) {
        const auto fragment = gpu.compile(rhi::ShaderStage::Fragment, source);
        rhi::GraphicsPipelineDesc desc{};
        desc.vertex_shader = fullscreen.module_desc();
        desc.fragment_shader = fragment.module_desc();
        desc.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
        desc.push_constant_size = push;
        return device.create_graphics_pipeline(desc);
    }

    [[nodiscard]] rhi::BufferHandle counting_buffer() {
        const std::vector<std::uint32_t> words = counting();
        return gpu.buffer(std::as_bytes(std::span(words)));
    }

    // Empties `to`, then copies `from` slowly. `waited` is the last use of `to`.
    void copy(rhi::CommandList& cmd, rhi::BufferHandle from, rhi::BufferHandle to,
              std::uint32_t words, State waited, std::uint32_t rounds = 100000,
              std::uint32_t add = 0) const {
        cmd.memory_barrier(waited, State::TransferDst);
        cmd.fill_buffer({.buffer = to, .offset = 0, .size = std::size_t{words} * 4}, 0);
        cmd.memory_barrier(State::TransferDst, State::ComputeWrite);
        cmd.bind_pipeline(slow_copy);
        cmd.bind_group(slow_copy, "pass",
                       {{"source", rhi::BufferRange{.buffer = from}},
                        {"destination", rhi::BufferRange{.buffer = to}}});
        const std::array<std::uint32_t, 3> constants{words, rounds, add};
        cmd.push_constants(slow_copy, constants.data(), sizeof(constants));
        cmd.dispatch((words + 63) / 64, 1, 1);
    }
    // A pass that shows whether the buffer has its values.
    void show(rhi::CommandList& cmd, rhi::BufferHandle words, rhi::ImageHandle target,
              std::uint32_t add = 0) const {
        draw(cmd, target, [&] { check(cmd, words, add); });
    }
    void check(rhi::CommandList& cmd, rhi::BufferHandle words, std::uint32_t add) const {
        cmd.bind_pipeline(check_buffer);
        cmd.bind_group(check_buffer, "pass", {{"words", rhi::BufferRange{.buffer = words}}});
        cmd.push_constants(check_buffer, &add, sizeof(add));
        cmd.draw(3);
    }
    static void draw(rhi::CommandList& cmd, rhi::ImageHandle target,
                     const std::function<void()>& record) {
        cmd.transition_image(target, State::Undefined, State::ColorAttachmentWrite);
        cmd.begin_offscreen_rendering({.color_image = target, .clear_color = kRed});
        record();
        cmd.end_rendering();
        cmd.transition_image(target, State::ColorAttachmentWrite, State::ShaderReadOnly);
    }
    [[nodiscard]] std::string not_green(rhi::ImageHandle target) const {
        return gpu.mismatches(target, kSize,
                              [](std::uint32_t, std::uint32_t) { return test::srgb(kGreen); });
    }
};

} // namespace

TEST_CASE("one barrier holds for every pass after it", "[.][gpu][rhi][barriers]") {
    const test::GpuLog log;
    {
        Bench bench;
        const rhi::BufferHandle source = bench.counting_buffer();
        const rhi::BufferHandle words = bench.gpu.buffer(kPixels * 4);
        const rhi::BufferHandle other = bench.gpu.buffer(4);
        const std::array<rhi::ImageHandle, 3> targets{
            bench.gpu.target(kSize), bench.gpu.target(kSize), bench.gpu.target(kSize)};
        for (std::uint32_t frame = 0; frame < 4; ++frame) {
            CAPTURE(frame);
            // In a frame of their own, so that only the barrier after the copy orders the passes.
            REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                for (const rhi::ImageHandle target : {targets[0], targets[1]}) {
                    cmd.transition_image(target, State::Undefined, State::ColorAttachmentWrite);
                }
                cmd.memory_barrier(State::TransferDst, State::TransferDst);
                cmd.fill_buffer({.buffer = other, .offset = 0, .size = 4}, frame);
                cmd.memory_barrier(State::TransferDst, State::TransferDst);
            }));
            REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                bench.copy(cmd, source, words, kPixels, State::ShaderReadOnly, 400000, frame);
                const rhi::BufferBarrier written{
                    .buffer = words, .before = State::ComputeWrite, .after = State::ShaderReadOnly};
                cmd.barriers({}, {&written, 1}, {});
                // Work that the barrier does not concern comes between it and the passes.
                cmd.fill_buffer({.buffer = other, .offset = 0, .size = 4}, frame);
                for (const rhi::ImageHandle target : {targets[0], targets[1]}) {
                    cmd.begin_offscreen_rendering({.color_image = target, .clear_color = kRed});
                    bench.check(cmd, words, frame);
                    cmd.end_rendering();
                }
                for (const rhi::ImageHandle target : {targets[0], targets[1]}) {
                    cmd.transition_image(target, State::ColorAttachmentWrite,
                                         State::ShaderReadOnly);
                }
            }));
            CHECK(bench.not_green(targets[0]) == "none");
            CHECK(bench.not_green(targets[1]) == "none");
        }
        // The last barrier of a frame holds for the next one. The copy outlasts the recording.
        for (std::uint32_t frame = 0; frame < 4; ++frame) {
            CAPTURE(frame);
            REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                bench.copy(cmd, source, words, kPixels, State::ShaderReadOnly, 2000000, frame);
                cmd.memory_barrier(State::ComputeWrite, State::ShaderReadOnly);
            }));
            REQUIRE(bench.device.render_frame(
                [&](rhi::CommandList& cmd) { bench.show(cmd, words, targets[2], frame); }));
            CHECK(bench.not_green(targets[2]) == "none");
        }
        bench.device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("barriers chain through a stage that does nothing", "[.][gpu][rhi][barriers]") {
    const test::GpuLog log;
    {
        Bench bench;
        const rhi::BufferHandle source = bench.counting_buffer();
        const rhi::BufferHandle first = bench.gpu.buffer(kPixels * 4);
        const rhi::BufferHandle second = bench.gpu.buffer(kPixels * 4);
        const rhi::ImageHandle target = bench.gpu.target(kSize);
        enum class Between : std::uint8_t { Nothing, Labels, Clear };
        for (const Between between : {Between::Nothing, Between::Labels, Between::Clear}) {
            CAPTURE(between);
            for (std::uint32_t repeat = 0; repeat < 3; ++repeat) {
                REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                    const auto pass = [&](const std::function<void()>& record) {
                        if (between == Between::Labels) {
                            const rhi::ScopedLabel label(cmd, "pass");
                            record();
                        } else {
                            record();
                        }
                    };
                    pass([&] {
                        bench.copy(cmd, source, first, kPixels, State::ComputeShaderReadOnly,
                                   400000, repeat);
                    });
                    // Nothing reads the buffer between the two.
                    if (between == Between::Clear) {
                        const rhi::ImageBarrier start{.image = target,
                                                      .range = {},
                                                      .before = State::Undefined,
                                                      .after = State::ColorAttachmentWrite};
                        const rhi::BufferBarrier written{.buffer = first,
                                                         .before = State::ComputeWrite,
                                                         .after = State::ShaderReadOnly};
                        cmd.barriers({&start, 1}, {&written, 1}, {});
                        cmd.begin_offscreen_rendering({.color_image = target});
                        cmd.end_rendering();
                    } else {
                        cmd.memory_barrier(State::ComputeWrite, State::ShaderReadOnly);
                    }
                    cmd.memory_barrier(State::ShaderReadOnly, State::ComputeShaderReadOnly);
                    pass([&] {
                        cmd.bind_pipeline(bench.slow_copy);
                        cmd.bind_group(bench.slow_copy, "pass",
                                       {{"source", rhi::BufferRange{.buffer = first}},
                                        {"destination", rhi::BufferRange{.buffer = second}}});
                        const std::array<std::uint32_t, 3> constants{kPixels, 1, 0};
                        cmd.push_constants(bench.slow_copy, constants.data(), sizeof(constants));
                        cmd.dispatch(kPixels / 64, 1, 1);
                    });
                    cmd.memory_barrier(State::ComputeWrite, State::ComputeShaderReadOnly);
                }));
                std::vector<std::uint32_t> expected = counting();
                for (std::uint32_t& word : expected) {
                    word += repeat;
                }
                CHECK(bench.gpu.difference(second, expected) == "none");
            }
        }
        bench.device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("a draw waits for its vertices, indices and arguments", "[.][gpu][rhi][barriers]") {
    const test::GpuLog log;
    {
        Bench bench;
        const auto vertex = bench.gpu.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment =
            bench.gpu.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        const rhi::PipelineHandle pipeline =
            bench.device.create_graphics_pipeline(test::color_pipeline(vertex, fragment));
        const test::ColorQuad quad = test::color_quad(-1.0F, -1.0F, 1.0F, 1.0F, kGreen);
        const std::array<std::uint32_t, 5> arguments{6, 1, 0, 0, 0};
        struct Input {
            rhi::BufferHandle source;
            rhi::BufferHandle buffer;
            std::uint32_t words;
            State state;
        };
        const auto input = [&](std::span<const std::byte> bytes, rhi::BufferUsage usage,
                               State state) {
            return Input{bench.gpu.buffer(bytes), bench.gpu.buffer(bytes, usage),
                         static_cast<std::uint32_t>(bytes.size() / 4), state};
        };
        const std::array<Input, 3> inputs{
            input(std::as_bytes(std::span(quad)), rhi::BufferUsage::VertexBuffer,
                  State::VertexBufferRead),
            input(std::as_bytes(std::span(test::kQuadIndices)), rhi::BufferUsage::IndexBuffer,
                  State::IndexBufferRead),
            input(std::as_bytes(std::span(arguments)), rhi::BufferUsage::IndirectBuffer,
                  State::IndirectArgumentRead)};
        const rhi::ImageHandle target = bench.gpu.target(kSize);
        for (std::size_t slow = 0; slow < inputs.size(); ++slow) {
            CAPTURE(slow);
            for (std::uint32_t repeat = 0; repeat < 3; ++repeat) {
                REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                    const Input& late = inputs.at(slow);
                    bench.copy(cmd, late.source, late.buffer, late.words, late.state);
                    cmd.memory_barrier(State::ComputeWrite, late.state);
                    Bench::draw(cmd, target, [&] {
                        cmd.bind_pipeline(pipeline);
                        cmd.bind_vertex_buffer(inputs[0].buffer);
                        cmd.bind_index_buffer(inputs[1].buffer);
                        cmd.draw_indexed_indirect(inputs[2].buffer, 0, 1,
                                                  rhi::kDrawIndexedIndirectCommandSize);
                    });
                }));
                CHECK(bench.not_green(target) == "none");
            }
        }
        bench.device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("a dispatch waits for what a pass drew", "[.][gpu][rhi][barriers]") {
    const test::GpuLog log;
    {
        Bench bench;
        const rhi::ImageHandle target = bench.gpu.target(kSize);
        const rhi::BufferHandle words = bench.gpu.buffer(kPixels * 4);
        for (std::uint32_t frame = 0; frame < 6; ++frame) {
            CAPTURE(frame);
            // The other color is what the image held.
            const std::array<float, 4>& color = frame % 2 == 0 ? kGreen : kBlue;
            REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                cmd.transition_image(target, State::Undefined, State::ColorAttachmentWrite);
                cmd.begin_offscreen_rendering(
                    {.color_image = target, .color_ops = {.load = rhi::LoadOp::Discard}});
                cmd.bind_pipeline(bench.slow_color);
                cmd.push_constants(bench.slow_color, color.data(), sizeof(color));
                cmd.draw(3);
                cmd.end_rendering();
                const rhi::ImageBarrier drawn{.image = target,
                                              .range = {},
                                              .before = State::ColorAttachmentWrite,
                                              .after = State::ComputeShaderReadOnly};
                const rhi::BufferBarrier read{.buffer = words,
                                              .before = State::ComputeShaderReadOnly,
                                              .after = State::ComputeWrite};
                cmd.barriers({&drawn, 1}, {&read, 1}, {});
                cmd.bind_pipeline(bench.check_image);
                cmd.bind_group(bench.check_image, "pass",
                               {{"image", rhi::SampledTextureView{.image = target}},
                                {"words", rhi::BufferRange{.buffer = words}}});
                cmd.push_constants(bench.check_image, color.data(), sizeof(color));
                cmd.dispatch(1, 1, 1);
                cmd.memory_barrier(State::ComputeWrite, State::ComputeShaderReadOnly);
            }));
            CHECK(bench.gpu.difference(words, std::vector<std::uint32_t>(kPixels, 1)) == "none");
        }
        bench.device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("a pass that starts over waits for the one before it", "[.][gpu][rhi][barriers]") {
    const test::GpuLog log;
    {
        Bench bench;
        const rhi::ImageHandle target = bench.gpu.target(kSize);
        for (std::uint32_t frame = 0; frame < 4; ++frame) {
            CAPTURE(frame);
            REQUIRE(bench.device.render_frame([&](rhi::CommandList& cmd) {
                cmd.transition_image(target, State::Undefined, State::ColorAttachmentWrite);
                cmd.begin_offscreen_rendering({.color_image = target, .clear_color = kRed});
                cmd.bind_pipeline(bench.slow_color);
                cmd.push_constants(bench.slow_color, kBlue.data(), sizeof(kBlue));
                cmd.draw(3);
                cmd.end_rendering();
                // The only barrier between the two: it keeps nothing, but still names the last use.
                const rhi::ImageBarrier start_over{.image = target,
                                                   .range = {},
                                                   .before = State::ColorAttachmentWrite,
                                                   .after = State::ColorAttachmentWrite,
                                                   .discard = true};
                cmd.barriers({&start_over, 1}, {});
                cmd.begin_offscreen_rendering({.color_image = target, .clear_color = kGreen});
                cmd.end_rendering();
                cmd.transition_image(target, State::ColorAttachmentWrite, State::ShaderReadOnly);
            }));
            CHECK(bench.not_green(target) == "none");
        }
        bench.device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("an aliasing barrier hands memory from one resource to another",
          "[.][gpu][rhi][barriers]") {
    const test::GpuLog log;
    {
        Bench bench;
        rhi::Device& device = bench.device;
        const rhi::ImageDesc image_desc{.width = kSize,
                                        .height = kSize,
                                        .format = rhi::Format::R8G8B8A8_SRGB,
                                        .usage = rhi::ImageUsage::ColorAttachment |
                                                 rhi::ImageUsage::Sampled};
        const rhi::BufferDesc buffer_desc{.size = kPixels * 4,
                                          .usage = rhi::BufferUsage::StorageBuffer |
                                                   rhi::BufferUsage::TransferDst,
                                          .memory = rhi::MemoryUsage::GpuOnly};
        rhi::MemoryRequirements need = device.memory_requirements(image_desc);
        const rhi::MemoryRequirements other = device.memory_requirements(buffer_desc);
        need.size = std::max(need.size, other.size);
        need.alignment = std::max(need.alignment, other.alignment);
        need.memory_types &= other.memory_types;
        const rhi::MemoryHandle memory = device.create_memory(need);
        const rhi::ImageHandle image = device.create_placed_image(image_desc, memory, 0);
        const rhi::BufferHandle buffer = device.create_placed_buffer(buffer_desc, memory, 0);
        const rhi::BufferHandle source = bench.counting_buffer();
        const rhi::BufferHandle words = bench.gpu.buffer(kPixels * 4);
        const rhi::ImageHandle target = bench.gpu.target(kSize);
        const auto alias = [](rhi::CommandList& cmd, State before, State after) {
            const rhi::AliasingBarrier barrier{.before = before, .after = after};
            cmd.barriers({}, {}, {&barrier, 1});
        };
        for (std::uint32_t frame = 0; frame < 4; ++frame) {
            CAPTURE(frame);
            REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                const auto begin = [&](rhi::LoadOp load) {
                    const rhi::ImageBarrier discard{.image = image,
                                                    .range = {},
                                                    .before = State::Undefined,
                                                    .after = State::ColorAttachmentWrite,
                                                    .discard = true};
                    cmd.barriers({&discard, 1}, {}, {});
                    cmd.begin_offscreen_rendering(
                        {.color_image = image, .clear_color = kBlue, .color_ops = {.load = load}});
                };
                // Drawn slowly, then the buffer takes the memory.
                alias(cmd, State::ComputeShaderReadOnly, State::ColorAttachmentWrite);
                begin(rhi::LoadOp::Discard);
                cmd.bind_pipeline(bench.slow_color);
                cmd.push_constants(bench.slow_color, kRed.data(), sizeof(kRed));
                cmd.draw(3);
                cmd.end_rendering();
                alias(cmd, State::ColorAttachmentWrite, State::TransferDst);
                bench.copy(cmd, source, buffer, kPixels, State::Undefined, 1);
                cmd.memory_barrier(State::ComputeWrite, State::ShaderReadOnly);
                bench.show(cmd, buffer, target);
                // Copied slowly, then the image takes the memory.
                bench.copy(cmd, source, buffer, kPixels, State::ShaderReadOnly);
                alias(cmd, State::ComputeWrite, State::ColorAttachmentWrite);
                begin(rhi::LoadOp::Clear);
                cmd.end_rendering();
                cmd.transition_image(image, State::ColorAttachmentWrite,
                                     State::ComputeShaderReadOnly);
                cmd.bind_pipeline(bench.check_image);
                cmd.bind_group(bench.check_image, "pass",
                               {{"image", rhi::SampledTextureView{.image = image}},
                                {"words", rhi::BufferRange{.buffer = words}}});
                cmd.push_constants(bench.check_image, kBlue.data(), sizeof(kBlue));
                cmd.dispatch(1, 1, 1);
                cmd.memory_barrier(State::ComputeWrite, State::ComputeShaderReadOnly);
            }));
            CHECK(bench.gpu.difference(words, std::vector<std::uint32_t>(kPixels, 1)) == "none");
            CHECK(bench.not_green(target) == "none");
        }
        device.destroy_image(image);
        device.destroy_buffer(buffer);
        device.destroy_memory(memory);
        device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("a frame reports the time of its passes", "[.][gpu][rhi][gpu_timings]") {
    const test::GpuLog log;
    {
        Bench bench;
        rhi::Device& device = bench.device;
        const rhi::BufferHandle source = bench.counting_buffer();
        const rhi::BufferHandle words = bench.gpu.buffer(kPixels * 4);
        const rhi::ImageHandle target = bench.gpu.target(kSize);
        CHECK(device.gpu_timings().empty());
        for (std::uint32_t frame = 0; frame < 6; ++frame) {
            const std::string slow = "slow " + std::to_string(frame);
            REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                {
                    const rhi::ScopedLabel label(cmd, slow);
                    bench.copy(cmd, source, words, kPixels, State::ShaderReadOnly);
                }
                cmd.memory_barrier(State::ComputeWrite, State::ShaderReadOnly);
                {
                    const rhi::ScopedLabel label(cmd, "draw");
                    bench.show(cmd, words, target);
                }
                const rhi::ScopedLabel empty(cmd, "empty");
            }));
            if (frame % 2 == 0) {
                continue; // two frames end before the next poll, which takes the later one
            }
            CHECK(bench.not_green(target) == "none");
            device.wait_idle();
            const auto timings = device.gpu_timings();
            REQUIRE(timings.size() == 4);
            CHECK(timings[0].name == "GPU frame");
            CHECK(timings[1].name == slow);
            CHECK(timings[2].name == "draw");
            CHECK(timings[3].name == "empty");
            if (!device.capabilities().timestamps) {
                continue;
            }
            REQUIRE(timings[0].milliseconds.has_value());
            REQUIRE(timings[1].milliseconds.has_value());
            CHECK(*timings[1].milliseconds > 0.05); // its loop takes far longer
            for (const rhi::GpuPassTiming& timing : timings) {
                CAPTURE(timing.name);
                if (timing.milliseconds) {
                    CHECK(*timing.milliseconds >= 0.0);
                    CHECK(*timing.milliseconds <= *timings[0].milliseconds);
                }
            }
        }
    }
    log.check_clean();
}
