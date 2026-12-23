// What only the private classes of the Metal backend show. The [gpu] cases are hidden: they need a
// GPU with Metal 4, which hosted machines do not have (KI-0001).

#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include "log_capture.hpp"
#include "metal_device.hpp"
#include "metal_validation.hpp"

using namespace aurore;

namespace {

constexpr rhi::BufferDesc kGpuBuffer{.size = 256,
                                     .usage = rhi::BufferUsage::StorageBuffer |
                                              rhi::BufferUsage::TransferDst,
                                     .memory = rhi::MemoryUsage::GpuOnly};

// Stores past the end of a 256-byte buffer.
constexpr const char* kBadKernel = R"(
#include <metal_stdlib>
kernel void main0(device uint* words [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    words[i + 64] = i;
}
)";

} // namespace

// Before anything of Metal is made, so it holds on a machine without a GPU.
TEST_CASE("the Metal backend refuses a window it cannot present to", "[rhi]") {
    int window = 0;
    CHECK_THROWS_AS(rhi::Device::create(
                        {.window = {.kind = platform::NativeWindowKind::Win32, .window = &window}}),
                    std::invalid_argument);
    CHECK_THROWS_AS(rhi::Device::create({.window = {.kind = platform::NativeWindowKind::Cocoa}}),
                    std::invalid_argument);
}

TEST_CASE("a Metal device without a window runs uploads and frees what is destroyed",
          "[.][gpu][rhi]") {
    const test::LogCapture validation(rhi::kValidationLogCategory);
    const test::LogCapture log("RHI");
    {
        rhi::MetalDevice device({.window = {}, .enable_validation = true});
        CHECK(log.count("validation=true") == 1);
        CHECK(device.capabilities().backend == "metal");
        CHECK(device.capabilities().shader_format == rhi::ShaderFormat::MetalLibrary);
        CHECK(device.capabilities().unified_memory);
        CHECK(device.memory_budget().budget_bytes > 0);

        bool called = false;
        CHECK_FALSE(device.render_frame([&](rhi::CommandList&) { called = true; }));
        CHECK_FALSE(called);
        device.resize_swapchain(640, 480);

        // Two uploads that overlap, then a copy back: the later one wins.
        const rhi::BufferHandle buffer = device.create_buffer(kGpuBuffer);
        std::array<std::uint32_t, 64> words{};
        words.fill(1);
        device.upload_buffer_data(buffer, 0, words.data(), sizeof(words));
        words.fill(2);
        device.upload_buffer_data(buffer, 128, words.data(), 128);
        const rhi::BufferHandle doomed = device.create_buffer(kGpuBuffer);
        device.upload_buffer_data(doomed, 0, words.data(), sizeof(words));
        device.destroy_buffer(doomed);
        CHECK_THROWS_AS(device.upload_buffer_data(doomed, 0, words.data(), 4),
                        std::invalid_argument);
        CHECK_THROWS_AS(device.upload_buffer_data(buffer, 252, words.data(), 8), std::out_of_range);
        // The set holds both buffers and the three stagings until the copies have run.
        CHECK(device.resources().residency().allocationCount() == 5);
        device.wait_idle();
        CHECK(device.queue().completed() == device.queue().submitted());

        const auto staging = device.resources().create_staging(256);
        const auto allocator = rhi::own(device.handle().newCommandAllocator(), "allocator");
        const auto commands = rhi::own(device.handle().newCommandBuffer(), "commands");
        commands->beginCommandBuffer(allocator.get());
        MTL4::ComputeCommandEncoder* const copy = commands->computeCommandEncoder();
        copy->barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit, MTL4::VisibilityOptionDevice);
        copy->copyFromBuffer(device.resources().find(buffer)->buffer.get(), 0, staging.get(), 0,
                             256);
        copy->endEncoding();
        commands->endCommandBuffer();
        device.resources().commit_residency();
        // One buffer and the staging of this copy are left.
        CHECK(device.resources().residency().allocationCount() == 2);
        const MTL4::CommandBuffer* const submitted = commands.get();
        device.queue().wait(device.queue().submit({&submitted, 1}));
        const auto* const copied = static_cast<const std::uint32_t*>(staging->contents());
        bool same = true;
        for (std::uint32_t i = 0; i < 64; ++i) {
            same = same && copied[i] == (i < 32 ? 1U : 2U);
        }
        CHECK(same);

        CHECK_THROWS_AS(device.create_buffer({.size = 0}), std::invalid_argument);
        CHECK_THROWS_AS(
            device.create_image({.width = 0, .height = 4, .format = rhi::Format::R8G8B8A8_SRGB}),
            std::invalid_argument);
        CHECK_THROWS_MATCHES(
            device.create_memory({}), std::runtime_error,
            Catch::Matchers::MessageMatches(Catch::Matchers::ContainsSubstring("0048:T006")));
        // `buffer` is left to the destructor.
    }
    CHECK(log.count("Metal device destroyed") == 1);
    CHECK(validation.count("[error]") == 0);
}

TEST_CASE("a Metal device whose GPU work failed only throws and closes cleanly", "[.][gpu][rhi]") {
    const test::LogCapture log("RHI");
    {
        rhi::MetalDevice device({.window = {}, .enable_validation = true});
        const rhi::BufferHandle buffer = device.create_buffer(kGpuBuffer);
        const std::uint32_t word = 1;
        device.upload_buffer_data(buffer, 0, &word, sizeof(word));
        // As Metal's completion handler does.
        device.queue().report_failure("injected");
        device.queue().report_failure("a second one");
        CHECK_THROWS_AS(device.render_frame([](rhi::CommandList&) {}), rhi::DeviceLostError);
        CHECK_THROWS_AS(device.render_frame([](rhi::CommandList&) {}), rhi::DeviceLostError);
        CHECK_THROWS_AS(device.wait_idle(), rhi::DeviceLostError);
        CHECK_THROWS_AS(device.queue().submit({}), rhi::DeviceLostError);
        // A wait for a value that never comes ends too.
        CHECK_THROWS_AS(device.queue().wait(device.queue().submitted() + 1), rhi::DeviceLostError);
    }
    CHECK(log.count("the device is lost: injected") == 1);
    CHECK(log.count("a second one") == 0);
    CHECK(log.count("Metal device destroyed") == 1);
}

TEST_CASE("Metal's shader validation reports to the engine log", "[.][gpu][rhi]") {
    if (!rhi::shader_validation_requested()) {
        SKIP("needs MTL_SHADER_VALIDATION=1");
    }
    const test::LogCapture validation(rhi::kValidationLogCategory);
    {
        rhi::MetalDevice device({.window = {}, .enable_validation = true});
        const rhi::AutoreleasePool pool;
        MTL::Device& gpu = device.handle();
        NS::Error* error = nullptr;
        const auto library = rhi::own(
            gpu.newLibrary(NS::String::string(kBadKernel, NS::UTF8StringEncoding), nullptr, &error),
            "library", error);
        const auto function = rhi::own(
            library->newFunction(NS::String::string("main0", NS::UTF8StringEncoding)), "function");
        const auto pipeline =
            rhi::own(gpu.newComputePipelineState(function.get(), &error), "pipeline", error);
        const auto table_desc = rhi::make_descriptor<MTL4::ArgumentTableDescriptor>();
        table_desc->setMaxBufferBindCount(1);
        const auto table =
            rhi::own(gpu.newArgumentTable(table_desc.get(), &error), "argument table", error);
        const auto buffer = device.resources().create_staging(256);
        table->setAddress(buffer->gpuAddress(), 0);
        const auto allocator = rhi::own(gpu.newCommandAllocator(), "allocator");
        const auto commands = rhi::own(gpu.newCommandBuffer(), "commands");
        commands->beginCommandBuffer(allocator.get());
        MTL4::ComputeCommandEncoder* const encoder = commands->computeCommandEncoder();
        encoder->setComputePipelineState(pipeline.get());
        encoder->setArgumentTable(table.get());
        encoder->dispatchThreads(MTL::Size(4, 1, 1), MTL::Size(1, 1, 1));
        encoder->endEncoding();
        commands->endCommandBuffer();
        device.resources().commit_residency();
        const MTL4::CommandBuffer* const submitted = commands.get();
        device.queue().submit({&submitted, 1});
        device.wait_idle();
        // Metal reports before the wait ends.
        CHECK(validation.count("[error]") == 1);
        CHECK(validation.count("Invalid store") == 1);
    }
    CHECK(validation.count("[error]") == 1);
}
