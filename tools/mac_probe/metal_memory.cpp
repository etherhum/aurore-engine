// Placement heaps with aliased resources, and GPU timestamps (0048:T004).

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

#include "metal_probe.hpp"

namespace probe {

void placement_heaps(Gpu& gpu) {
    constexpr std::uint32_t kSize = 64;
    constexpr std::size_t kBytes = std::size_t{kSize} * kSize * 4;
    MTL::Device& device = gpu.device();
    const auto image = texture_2d(MTL::PixelFormatRGBA8Unorm, kSize,
                                  MTL::TextureUsageRenderTarget | MTL::TextureUsageShaderRead);
    const MTL::SizeAndAlign image_size = device.heapTextureSizeAndAlign(image.get());
    const MTL::SizeAndAlign buffer_size =
        device.heapBufferSizeAndAlign(kBytes, MTL::ResourceStorageModePrivate);
    info("heap needs of a {0}x{0} RGBA8 image: {1} bytes aligned to {2}; of a {3}-byte buffer: {4} "
         "aligned to {5}",
         kSize, image_size.size, image_size.align, kBytes, buffer_size.size, buffer_size.align);

    // The first region holds a buffer, then an image; the second a buffer that must not change.
    const std::size_t align = std::max(image_size.align, buffer_size.align);
    const std::size_t second =
        (std::max(image_size.size, buffer_size.size) + align - 1) / align * align;
    const auto desc = make<MTL::HeapDescriptor>();
    desc->setType(MTL::HeapTypePlacement);
    desc->setStorageMode(MTL::StorageModePrivate);
    desc->setSize(second + buffer_size.size);
    const auto heap = own(device.newHeap(desc.get()), "placement heap");
    gpu.reside(heap.get()); // the heap alone, not what it holds
    const auto place_buffer = [&](std::size_t offset) {
        return own(heap->newBuffer(kBytes, MTL::ResourceStorageModePrivate, offset),
                   "placed buffer");
    };
    const auto first = place_buffer(0);
    const auto kept = place_buffer(second);
    const auto target = own(heap->newTexture(image.get(), 0), "placed image");
    require(target->heapOffset() == 0 && kept->heapOffset() == second, "another offset");
    require(heap->hazardTrackingMode() == MTL::HazardTrackingModeUntracked, "a tracked heap");

    std::vector<std::uint32_t> pattern(kBytes / 4);
    std::ranges::iota(pattern, 1U);
    const auto staging = gpu.buffer(std::span<const std::uint32_t>(pattern));
    std::array<Ref<MTL::Buffer>, 4> results;
    for (auto& result : results) {
        result = gpu.buffer(kBytes);
    }
    constexpr auto kAlias = MTL4::VisibilityOptionDevice | MTL4::VisibilityOptionResourceAlias;
    gpu.run([&](MTL4::CommandBuffer& commands) {
        const auto copy = [&](const Ref<MTL::Buffer>& from, const Ref<MTL::Buffer>& to) {
            MTL4::ComputeCommandEncoder& encoder = *commands.computeCommandEncoder();
            wait_for_queue(encoder, kAlias);
            encoder.copyFromBuffer(from.get(), 0, to.get(), 0, kBytes);
            encoder.endEncoding();
        };
        copy(staging, kept);
        copy(staging, first);
        copy(first, results[0]);
        // The image takes the memory of the first buffer.
        const auto pass = make<MTL4::RenderPassDescriptor>();
        auto* const color = pass->colorAttachments()->object(0);
        color->setTexture(target.get());
        color->setLoadAction(MTL::LoadActionClear);
        color->setStoreAction(MTL::StoreActionStore);
        color->setClearColor(MTL::ClearColor(1.0, 0.0, 1.0, 1.0));
        MTL4::RenderCommandEncoder& clear = *commands.renderCommandEncoder(pass.get());
        wait_for_queue(clear, kAlias);
        clear.endEncoding();
        copy_to_buffer(commands, target.get(), results[1].get(), 4);
        // Then the buffer takes it back, and nothing touched the second region.
        copy(staging, first);
        copy(first, results[2]);
        copy(kept, results[3]);
    });
    const auto holds_pattern = [&](std::size_t result) {
        return std::ranges::equal(contents<std::uint32_t>(results[result]), pattern);
    };
    require(holds_pattern(0) && holds_pattern(2), "a placed buffer lost its values");
    require(holds_pattern(3), "aliasing changed the region beside it");
    require(std::ranges::all_of(contents<std::uint32_t>(results[1]),
                                [](std::uint32_t texel) { return texel == 0xFFFF00FFU; }),
            "the image did not get its clear colour");
    measured(
        "placement heap: a buffer, a render target and the buffer again in the same memory; the "
        "heap is untracked and its own residency is enough");
}

namespace {

constexpr std::string_view kWork = R"(
#include <metal_stdlib>
using namespace metal;
kernel void work(uint id [[thread_position_in_grid]], device float* values [[buffer(0)]],
                 constant uint& rounds [[buffer(1)]]) {
    float value = values[id];
    for (uint i = 0; i < rounds; ++i) { value = fract(sin(value) * 43758.5f + float(i)); }
    values[id] = value;
}
struct Fragment { float4 position [[position]]; };
vertex Fragment screen(uint id [[vertex_id]]) {
    return {float4(id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0, 0.0, 1.0)};
}
fragment float4 paint(Fragment in [[stage_in]]) {
    float value = in.position.x;
    for (uint i = 0; i < 400; ++i) { value = fract(sin(value) * 43758.5f + float(i)); }
    return float4(value);
}
)";

void timestamps_of(Gpu& gpu, MTL4::TimestampGranularity granularity, std::string_view name) {
    MTL::Device& device = gpu.device();
    constexpr std::uint32_t kThreads = 4096;
    constexpr std::array<std::uint32_t, 2> kRounds{2000, 8000};
    constexpr std::uint32_t kSize = 512;
    enum Entry : std::uint32_t {
        Begin,
        BeforeShort,
        BetweenDispatches,
        AfterLong,
        AfterCompute,
        ComputeWithoutWorkBegin,
        ComputeWithoutWorkEnd,
        AfterComputeWithoutWork,
        ClearVertex,
        ClearFragment,
        AfterClear,
        DrawBeginVertex,
        DrawBeginFragment,
        DrawEndVertex,
        DrawEndFragment,
        End,
        NeverWritten,
        Count
    };
    const auto heap_desc = make<MTL4::CounterHeapDescriptor>();
    heap_desc->setType(MTL4::CounterHeapTypeTimestamp);
    heap_desc->setCount(Count);
    NS::Error* error = nullptr;
    MTL4::CounterHeap* const created = device.newCounterHeap(heap_desc.get(), &error);
    const auto heap = own(created, "counter heap", error);
    heap->invalidateCounterRange(NS::Range(0, Count));

    const auto library = gpu.library(kWork);
    const auto pipeline = gpu.compute(library.get(), "work");
    const std::vector<float> start(kThreads, 0.5F);
    const auto values = gpu.buffer(std::span<const float>(start));
    std::array<Ref<MTL::Buffer>, 2> rounds;
    for (std::size_t i = 0; i < rounds.size(); ++i) {
        rounds[i] = gpu.buffer(std::span<const std::uint32_t>(&kRounds[i], 1));
    }
    const auto image = gpu.texture(
        texture_2d(MTL::PixelFormatRGBA8Unorm, kSize, MTL::TextureUsageRenderTarget).get());
    const auto vertex = Gpu::function(library.get(), "screen");
    const auto fragment = Gpu::function(library.get(), "paint");
    const auto paint_desc = make<MTL4::RenderPipelineDescriptor>();
    paint_desc->setVertexFunctionDescriptor(vertex.get());
    paint_desc->setFragmentFunctionDescriptor(fragment.get());
    paint_desc->colorAttachments()->object(0)->setPixelFormat(MTL::PixelFormatRGBA8Unorm);
    const auto paint = gpu.render(paint_desc.get());
    const auto table = gpu.argument_table();
    table->setAddress(values->gpuAddress(), 0);
    const GpuTime time = gpu.run([&](MTL4::CommandBuffer& commands) {
        commands.writeTimestampIntoHeap(heap.get(), Begin);
        MTL4::ComputeCommandEncoder& encoder = *commands.computeCommandEncoder();
        encoder.setComputePipelineState(pipeline.get());
        encoder.setArgumentTable(table.get());
        encoder.writeTimestamp(granularity, heap.get(), BeforeShort);
        for (std::size_t i = 0; i < rounds.size(); ++i) {
            table->setAddress(rounds[i]->gpuAddress(), 1);
            encoder.barrierAfterEncoderStages(MTL::StageDispatch, MTL::StageDispatch,
                                              MTL4::VisibilityOptionDevice);
            encoder.dispatchThreadgroups(MTL::Size(kThreads / 32, 1, 1), MTL::Size(32, 1, 1));
            encoder.writeTimestamp(granularity, heap.get(), BetweenDispatches + i);
        }
        encoder.endEncoding();
        commands.writeTimestampIntoHeap(heap.get(), AfterCompute);

        MTL4::ComputeCommandEncoder& idle = *commands.computeCommandEncoder();
        idle.writeTimestamp(granularity, heap.get(), ComputeWithoutWorkBegin);
        idle.writeTimestamp(granularity, heap.get(), ComputeWithoutWorkEnd);
        idle.endEncoding();
        commands.writeTimestampIntoHeap(heap.get(), AfterComputeWithoutWork);

        const auto pass = make<MTL4::RenderPassDescriptor>();
        auto* const color = pass->colorAttachments()->object(0);
        color->setTexture(image.get());
        color->setLoadAction(MTL::LoadActionClear);
        color->setStoreAction(MTL::StoreActionStore);
        MTL4::RenderCommandEncoder& clear = *commands.renderCommandEncoder(pass.get());
        wait_for_queue(clear);
        clear.writeTimestamp(granularity, MTL::RenderStageVertex, heap.get(), ClearVertex);
        clear.writeTimestamp(granularity, MTL::RenderStageFragment, heap.get(), ClearFragment);
        clear.endEncoding();
        commands.writeTimestampIntoHeap(heap.get(), AfterClear);

        MTL4::RenderCommandEncoder& draw = *commands.renderCommandEncoder(pass.get());
        wait_for_queue(draw);
        draw.writeTimestamp(granularity, MTL::RenderStageVertex, heap.get(), DrawBeginVertex);
        draw.writeTimestamp(granularity, MTL::RenderStageFragment, heap.get(), DrawBeginFragment);
        draw.setRenderPipelineState(paint.get());
        draw.drawPrimitives(MTL::PrimitiveTypeTriangle, NS::UInteger(0), NS::UInteger(3));
        draw.writeTimestamp(granularity, MTL::RenderStageVertex, heap.get(), DrawEndVertex);
        draw.writeTimestamp(granularity, MTL::RenderStageFragment, heap.get(), DrawEndFragment);
        draw.endEncoding();
        commands.writeTimestampIntoHeap(heap.get(), End);
    });

    require(device.sizeOfCounterHeapEntry(MTL4::CounterHeapTypeTimestamp) == 8, "entry size");
    const auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
    const NS::Data* const data = heap->resolveCounterRange(NS::Range(0, Count));
    require(data != nullptr && data->length() == Count * 8, "resolved size");
    std::array<std::uint64_t, Count> ticks{};
    std::memcpy(ticks.data(), data->bytes(), sizeof(ticks));

    const double to_us = 1.0e6 / static_cast<double>(device.queryTimestampFrequency());
    std::string line;
    for (const std::uint64_t tick : ticks) {
        line += tick == 0
                    ? " zero"
                    : std::format(" {:.1f}",
                                  (static_cast<double>(tick) - static_cast<double>(ticks[Begin])) *
                                      to_us);
    }
    info("{}: entries in us:{}; commit feedback {:.1f} us", name, line,
         (time.end - time.start) * 1.0e6);
    const auto written = [&](Entry entry) { return ticks[entry] != 0 ? "a value" : "zero"; };
    const auto elapsed = [&](Entry from, Entry to) {
        return (static_cast<double>(ticks[to]) - static_cast<double>(ticks[from])) * to_us;
    };
    require(ticks[NeverWritten] == 0, "an entry nobody wrote has a value");
    const double short_work = elapsed(BeforeShort, BetweenDispatches);
    const double long_work = elapsed(BetweenDispatches, AfterLong);
    // Not a comparison of the two: an entry also counts the time the GPU waits or runs at a lower
    // clock.
    const bool separate = short_work > 0.0 && long_work > 0.0;
    require(separate || (short_work > 0.0 && long_work == 0.0),
            "the entries of one encoder have no known pattern");
    info("{}: dispatches of 1 and 4 parts of work took {:.1f} and {:.1f} us", name, short_work,
         long_work);
    measured(
        "{}: two dispatches of one encoder are {}; an encoder without work leaves {} and {}; a "
        "pass that only clears leaves {} (vertex) and {} (fragment)",
        name, separate ? "timed apart" : "not timed apart", written(ComputeWithoutWorkBegin),
        written(ComputeWithoutWorkEnd), written(ClearVertex), written(ClearFragment));
    measured("{}: between encoders, the command buffer leaves {}, {}, {} and {}", name,
             written(Begin), written(AfterCompute), written(AfterComputeWithoutWork), written(End));
    const double pass_time = elapsed(AfterClear, End);
    info("{}: the pass that draws took {:.1f} us between the command buffer's entries, {:.1f} from "
         "its "
         "vertex entry at the start to its fragment entry at the end",
         name, pass_time, elapsed(DrawBeginVertex, DrawEndFragment));
    measured("{}: a pass that draws leaves {} and {} before the draw (vertex, fragment), {} and {} "
             "after it",
             name, written(DrawBeginVertex), written(DrawBeginFragment), written(DrawEndVertex),
             written(DrawEndFragment));
    std::uint64_t last = 0;
    bool ordered = true;
    for (const std::uint64_t tick : ticks) {
        ordered = ordered && (tick == 0 || tick >= last);
        last = std::max(last, tick);
    }
    info("{}: the values are {}", name, ordered ? "in order" : "not in order");
}

} // namespace

void timestamps(Gpu& gpu) {
    info("timestamp frequency {} Hz", gpu.device().queryTimestampFrequency());
    timestamps_of(gpu, MTL4::TimestampGranularityRelaxed, "relaxed timestamps");
    timestamps_of(gpu, MTL4::TimestampGranularityPrecise, "precise timestamps");
}

} // namespace probe
