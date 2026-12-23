// The renderer's shaders and hot reload on a real GPU. Hidden (gpu_bench.hpp); run it with
// `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/environment_builder.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/hot_reload_watcher.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "features/mesh_pipelines.hpp"
#include "gpu_bench.hpp"
#include "test_scratch.hpp"

using namespace aurore;

TEST_CASE("every built shader of the scene renderer creates its pipeline", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        const test::GpuBench bench;
        rhi::Device& device = bench.device();
        shader_system::ShaderLibrary shaders(scene_renderer::default_shader_directory(),
                                             device.capabilities().shader_format);
        // Between them these load every library of the build but those of kUnused.
        CHECK_NOTHROW(scene_renderer::EnvironmentBuilder(device));
        for (const bool entity_id : {false, true}) {
            scene_renderer::SceneRendererDesc options;
            options.entity_id_output = entity_id;
            options.environment_background = true;
            CHECK_NOTHROW(scene_renderer::SceneRenderer(device, options));

            // The build has the heatmap with shadows too, which no frame uses (kLitModes).
            constexpr scene_renderer::LitMode kUnused{.heatmap = true, .shadows = true};
            const auto creates = [&](const rhi::GraphicsPipelineDesc& desc) {
                const rhi::PipelineHandle pipeline = device.create_graphics_pipeline(desc);
                CHECK(pipeline.valid());
                device.destroy_pipeline(pipeline);
            };
            rhi::GraphicsPipelineDesc desc = scene_renderer::lit_pipeline_desc(shaders, entity_id);
            for (const bool alpha_test : {false, true}) {
                desc.fragment_shader =
                    shaders.load("textured_mesh.frag",
                                 scene_renderer::lit_frag_defines(kUnused, entity_id, alpha_test));
                creates(desc);
            }
            desc.vertex_shader = shaders.load("terrain.vert", {{"SHADOW_DEPTH", "0"}});
            desc.vertex_input.attributes[0].format = rhi::Format::R32G32B32A32_SFLOAT;
            desc.vertex_input.bindings[0].stride = 16;
            desc.vertex_input.attributes.pop_back(); // the tangent
            desc.fragment_shader = shaders.load(
                "terrain.frag", scene_renderer::terrain_frag_defines(kUnused, entity_id));
            creates(desc);
        }
    }
    log.check_clean();
}

#if defined(AURORE_SHADER_HOT_RELOAD_ENABLED)
TEST_CASE("a pipeline takes the shader the watcher recompiled", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const std::filesystem::path directory = test::process_scratch_root() / "gpu_reload";
        std::filesystem::create_directories(directory);
        const std::filesystem::path source = directory / "value.slang";
        // The group size changes too: a Metal library does not carry it.
        const auto write = [&](std::uint32_t value, std::uint32_t threads) {
            std::ofstream(source, std::ios::binary | std::ios::trunc)
                << "struct PassResources { RWStructuredBuffer<uint> words; };\n"
                   "ParameterBlock<PassResources> pass;\n"
                   "[shader(\"compute\")][numthreads("
                << threads
                << ", 1, 1)] void main(uint3 id : SV_DispatchThreadID) {\n"
                   "    pass.words[id.x] = "
                << value << ";\n}\n";
        };
        const auto run = [&](const shader_system::CompiledShader& shader) {
            const rhi::PipelineHandle pipeline =
                device.create_compute_pipeline({.compute_shader = shader.module_desc()});
            const rhi::BufferHandle words = bench.buffer(test::Bytes(16));
            CHECK(device.run_compute_job([&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(pipeline);
                cmd.bind_group(pipeline, "pass", {{"words", rhi::BufferRange{words, 0, 16}}});
                cmd.dispatch(1, 1, 1);
                cmd.memory_barrier(rhi::ResourceState::ComputeWrite,
                                   rhi::ResourceState::ComputeShaderReadOnly);
            }));
            device.destroy_pipeline(pipeline);
            return words;
        };
        write(7, 1);
        std::optional<shader_system::CompiledShader> reloaded;
        shader_system::HotReloadWatcher watcher(
            directory, device.capabilities().shader_format,
            [&](const std::filesystem::path&, shader_system::CompiledShader shader) {
                reloaded = std::move(shader);
            });
        shader_system::WatchedShader watched;
        watched.source_path = source;
        watched.stage = rhi::ShaderStage::Compute;
        const rhi::BufferHandle before = run(watcher.watch(watched));
        CHECK(bench.difference(before, std::vector<std::uint32_t>{7, 0, 0, 0}) == "none");

        write(9, 3);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (!reloaded && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            watcher.poll();
        }
        REQUIRE(reloaded.has_value());
        const rhi::BufferHandle after = run(*reloaded);
        CHECK(bench.difference(after, std::vector<std::uint32_t>{9, 9, 9, 0}) == "none");
        device.destroy_buffer(before);
        device.destroy_buffer(after);
    }
    log.check_clean();
}
#endif
