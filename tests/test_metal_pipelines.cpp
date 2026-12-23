// Pipelines and draws of the Metal backend, for what the conformance suite (test_gpu_drawing.cpp)
// cannot show. Hidden: they need a GPU with Metal 4 (KI-0001).

#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "log_capture.hpp"
#include "metal_device.hpp"
#include "test_scratch.hpp"

using namespace aurore;

namespace {

constexpr std::string_view kVertex = R"(
[shader("vertex")] float4 main(uint id : SV_VulkanVertexID) : SV_Position {
    return float4(id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0, 0.0, 1.0);
}
)";
constexpr std::string_view kFragment = R"(
struct Constants { float4 color; };
[[vk::push_constant]] Constants pc;
[shader("fragment")] float4 main() : SV_Target { return pc.color; }
)";
constexpr std::string_view kCompute = R"(
[shader("compute")][numthreads(2, 1, 1)] void main() {}
)";

shader_system::CompiledShader compile(rhi::ShaderStage stage, std::string_view source) {
    const std::filesystem::path directory = test::process_scratch_root() / "metal_pipelines";
    std::filesystem::create_directories(directory);
    const std::filesystem::path path =
        directory / (stage == rhi::ShaderStage::Vertex     ? "vertex.slang"
                     : stage == rhi::ShaderStage::Fragment ? "fragment.slang"
                                                           : "compute.slang");
    std::ofstream(path, std::ios::binary) << source;
    return shader_system::compile({.source_path = path,
                                   .format = rhi::ShaderFormat::MetalLibrary,
                                   .stage = stage,
                                   .entry_point = "main",
                                   .defines = {},
                                   .intermediate_dir = directory});
}

// A device on a hidden window with an image and a pipeline that fills it with its push constants.
struct Scene {
    platform::InputSystem input;
    std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 64, .height = 64, .hidden = true}, input);
    rhi::MetalDevice device{{.window = window->native_window(),
                             .width = window->pixel_size().width,
                             .height = window->pixel_size().height,
                             .enable_validation = true}};
    shader_system::CompiledShader vertex = compile(rhi::ShaderStage::Vertex, kVertex);
    shader_system::CompiledShader fragment = compile(rhi::ShaderStage::Fragment, kFragment);
    rhi::ImageHandle image =
        device.create_image({.width = 4,
                             .height = 4,
                             .format = rhi::Format::R8G8B8A8_SRGB,
                             .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled |
                                      rhi::ImageUsage::TransferSrc});

    [[nodiscard]] rhi::GraphicsPipelineDesc desc() const {
        rhi::GraphicsPipelineDesc result{};
        result.vertex_shader = vertex.module_desc();
        result.fragment_shader = fragment.module_desc();
        result.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
        result.push_constant_size = 16;
        return result;
    }
};

constexpr std::array<float, 4> kWhite{1.0F, 1.0F, 1.0F, 1.0F};

} // namespace

TEST_CASE("a Metal pipeline refuses what the backend cannot draw", "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    {
        Scene scene;
        const auto refuses = [&](const rhi::GraphicsPipelineDesc& desc, const char* reason) {
            CHECK_THROWS_MATCHES(
                scene.device.create_graphics_pipeline(desc), std::invalid_argument,
                Catch::Matchers::MessageMatches(Catch::Matchers::ContainsSubstring(reason)));
        };
        rhi::GraphicsPipelineDesc desc = scene.desc();
        desc.polygon_mode = rhi::PolygonMode::Point;
        refuses(desc, "PolygonMode::Point");
        desc = scene.desc();
        desc.vertex_shader.code.format = rhi::ShaderFormat::Spirv;
        refuses(desc, "format");
        desc = scene.desc();
        desc.fragment_shader = {};
        refuses(desc, "no code");
        desc = scene.desc();
        desc.color_attachment_format = rhi::Format::R32G32B32_SFLOAT;
        refuses(desc, "no texture");
        desc = scene.desc();
        desc.vertex_input.bindings = {{.binding = 16, .stride = 4}};
        refuses(desc, "beyond");
        desc = scene.desc();
        desc.vertex_input.bindings = {{.binding = 2, .stride = 4}};
        desc.vertex_shader.bindings.push_constant_slot = 28;
        refuses(desc, "slot");
        desc = scene.desc();
        desc.vertex_input = {.bindings = {{.binding = 0, .stride = 4}},
                             .attributes = {{.format = rhi::Format::D32_SFLOAT}}};
        refuses(desc, "no vertex attribute");

        desc = scene.desc();
        desc.fragment_shader.code.entry = "absent";
        refuses(desc, "'absent'");

        // The default colour format is the window's.
        desc = scene.desc();
        desc.color_attachment_format = rhi::Format::Undefined;
        const rhi::PipelineHandle pipeline = scene.device.create_graphics_pipeline(desc);
        CHECK(scene.device.render_frame([&](rhi::CommandList& cmd) {
            cmd.begin_rendering(kWhite.data());
            cmd.bind_pipeline(pipeline);
            cmd.push_constants(pipeline, kWhite.data(), sizeof(kWhite));
            cmd.draw(3);
            cmd.end_rendering();
        }));
    }
    CHECK(validation.count("[error]") == 0);
}

TEST_CASE("Metal draws take over what was bound and refuse to draw without it", "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    {
        Scene scene;
        const rhi::PipelineHandle pipeline = scene.device.create_graphics_pipeline(scene.desc());
        const rhi::BufferHandle buffer =
            scene.device.create_buffer({.size = 32, .usage = rhi::BufferUsage::IndirectBuffer});
        REQUIRE(scene.device.render_frame([&](rhi::CommandList& cmd) {
            CHECK_THROWS_AS(cmd.draw(3), std::logic_error);
            CHECK_THROWS_AS(cmd.end_rendering(), std::logic_error);
            CHECK_THROWS_AS(cmd.begin_offscreen_rendering({}), std::invalid_argument);
            CHECK_THROWS_AS(cmd.begin_shadow_rendering(scene.image, 0, 4, 1.0F),
                            std::invalid_argument);

            // Every frame starts without a pipeline.
            cmd.begin_offscreen_rendering({.color_image = scene.image});
            CHECK_THROWS_AS(cmd.draw(3), std::logic_error);
            cmd.bind_pipeline({});
            CHECK_THROWS_AS(cmd.draw(3), std::logic_error);
            CHECK_THROWS_AS(cmd.begin_rendering(kWhite.data()), std::logic_error);
            cmd.end_rendering();

            cmd.bind_pipeline(pipeline);
            cmd.push_constants(pipeline, kWhite.data(), sizeof(kWhite));
            const std::array<float, 5> large{};
            CHECK_THROWS_AS(cmd.push_constants(pipeline, large.data(), sizeof(large)),
                            std::invalid_argument);
            cmd.begin_offscreen_rendering({.color_image = scene.image});
            CHECK_THROWS_AS(cmd.draw_indexed(3), std::logic_error);
            CHECK_THROWS_AS(cmd.draw_indexed_indirect({}, 0, 1, 20), std::invalid_argument);
            CHECK_THROWS_AS(cmd.draw_indexed_indirect(buffer, 0, 1, 20), std::logic_error);
            cmd.draw(0);
            cmd.draw(3);
            cmd.end_rendering();
        }));
        CHECK(scene.device.read_image_rgba8_sync(scene.image, 0, 0, 4, 4) ==
              std::vector<std::uint8_t>(64, 255));
    }
    CHECK(validation.count("[error]") == 0);
}

TEST_CASE("Metal compute commands refuse what they cannot run", "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    const test::LogCapture log("RHI");
    {
        Scene scene;
        rhi::MetalDevice& device = scene.device;
        const rhi::PipelineHandle graphics = device.create_graphics_pipeline(scene.desc());
        const shader_system::CompiledShader kernel = compile(rhi::ShaderStage::Compute, kCompute);
        CHECK(kernel.reflection.bindings.thread_group_size ==
              std::array<std::uint32_t, 3>{2, 1, 1});
        rhi::ComputePipelineDesc desc{.compute_shader = kernel.module_desc()};
        const rhi::PipelineHandle pipeline = device.create_compute_pipeline(desc);
        CHECK_THROWS_AS(device.create_compute_pipeline({}), std::invalid_argument);
        desc.compute_shader.bindings.thread_group_size = {0, 1, 1};
        CHECK_THROWS_AS(device.create_compute_pipeline(desc), std::invalid_argument);
        desc.compute_shader.bindings.thread_group_size = {65536, 65536, 1};
        CHECK_THROWS_AS(device.create_compute_pipeline(desc), std::invalid_argument);

        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
            CHECK_THROWS_AS(cmd.dispatch(1, 1, 1), std::logic_error);
            cmd.bind_pipeline(pipeline);
            cmd.dispatch(0, 1, 1);
            cmd.begin_offscreen_rendering({.color_image = scene.image});
            CHECK_THROWS_AS(cmd.draw(3), std::logic_error); // the compute pipeline does not draw
            CHECK_THROWS_AS(cmd.dispatch(1, 1, 1), std::logic_error);
            cmd.end_rendering();
            CHECK_FALSE(device.run_compute_job([](rhi::CommandList&) {}));
        }));

        const std::uint64_t submitted = device.queue().submitted();
        CHECK(device.run_compute_job([&](rhi::CommandList& cmd) {
            CHECK_THROWS_AS(cmd.dispatch(1, 1, 1), std::logic_error);
            CHECK_THROWS_AS(cmd.bind_pipeline(graphics), std::logic_error);
            CHECK_THROWS_AS(cmd.bind_pipeline({}), std::logic_error);
            CHECK_THROWS_AS(cmd.begin_rendering(kWhite.data()), std::logic_error);
            CHECK_THROWS_AS(cmd.begin_offscreen_rendering({.color_image = scene.image}),
                            std::logic_error);
            CHECK_THROWS_AS(cmd.begin_shadow_rendering(scene.image, 0, 4, 1.0F), std::logic_error);
            CHECK_THROWS_AS(cmd.end_rendering(), std::logic_error);
            CHECK_THROWS_AS(cmd.transition_swapchain_image({}), std::logic_error);
            CHECK_THROWS_AS(cmd.bind_vertex_buffer({}), std::logic_error);
            CHECK_THROWS_AS(cmd.bind_vertex_buffers(0, {}, {}), std::logic_error);
            CHECK_THROWS_AS(cmd.bind_index_buffer({}), std::logic_error);
            CHECK_THROWS_AS(cmd.draw(3), std::logic_error);
            CHECK_THROWS_AS(cmd.draw_indexed(3), std::logic_error);
            CHECK_THROWS_AS(cmd.transition_image(scene.image, {0, 2, 0, 1},
                                                 rhi::ResourceState::Undefined,
                                                 rhi::ResourceState::ComputeWrite),
                            std::invalid_argument);
            CHECK_THROWS_AS(cmd.transition_image({}, {0, 1, 0, 1}, rhi::ResourceState::Undefined,
                                                 rhi::ResourceState::ComputeWrite),
                            std::invalid_argument);
            CHECK_FALSE(device.run_compute_job([](rhi::CommandList&) {}));
            CHECK_FALSE(device.render_frame([](rhi::CommandList&) {}));
        }));
        CHECK(device.queue().submitted() == submitted + 1);
        CHECK_FALSE(device.run_compute_job({}));
        CHECK(log.count("run_compute_job: the record callback is empty") == 1);
        CHECK(log.count("run_compute_job: not allowed while") == 2);

        // An exception with an open encoder: nothing is submitted, and the next job runs.
        CHECK_THROWS_AS(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(pipeline);
            cmd.dispatch(1, 1, 1);
            throw std::runtime_error("stop");
        }),
                        std::runtime_error);
        CHECK(device.queue().submitted() == submitted + 1);
        CHECK(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(pipeline);
            cmd.dispatch(1, 1, 1);
        }));

        // The jobs reuse the memory of their push constants and blocks.
        const auto resident_after_a_large_job = [&] {
            REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                for (std::size_t i = 0; i < rhi::MetalArguments::kBlockBytes / 16 + 1; ++i) {
                    cmd.push_constants(graphics, kWhite.data(), sizeof(kWhite));
                }
            }));
            device.residency().commit();
            return device.residency().set().allocationCount();
        };
        const std::size_t resident = resident_after_a_large_job();
        CHECK(resident_after_a_large_job() == resident);

        const auto state = NS::RetainPtr(device.pipelines().find(pipeline)->compute.get());
        const NS::UInteger owners = state->retainCount();
        device.wait_idle();
        device.destroy_pipeline(pipeline);
        CHECK(device.pipelines().find(pipeline) == nullptr);
        CHECK(state->retainCount() == owners);
        device.wait_idle();
        CHECK(state->retainCount() < owners);
    }
    CHECK(validation.count("[error]") == 0);
}

TEST_CASE("a destroyed Metal pipeline lives until the GPU has finished with it", "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    {
        Scene scene;
        for (int frame = 0; frame < 4; ++frame) {
            const rhi::PipelineHandle pipeline =
                scene.device.create_graphics_pipeline(scene.desc());
            const auto state = NS::RetainPtr(scene.device.pipelines().find(pipeline)->state.get());
            const NS::UInteger owners = state->retainCount();
            REQUIRE(scene.device.render_frame([&](rhi::CommandList& cmd) {
                cmd.begin_offscreen_rendering({.color_image = scene.image});
                cmd.bind_pipeline(pipeline);
                cmd.push_constants(pipeline, kWhite.data(), sizeof(kWhite));
                cmd.draw(3);
                // Destroyed while its draw is not even submitted.
                scene.device.destroy_pipeline(pipeline);
                scene.device.destroy_pipeline(pipeline);
                cmd.draw(3);
                cmd.end_rendering();
            }));
            CHECK(scene.device.pipelines().find(pipeline) == nullptr);
            CHECK(state->retainCount() >= owners);
            scene.device.wait_idle();
            CHECK(state->retainCount() < owners);
        }
    }
    CHECK(validation.count("[error]") == 0);
}
