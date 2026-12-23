#pragma once

// A device, a queue and the few helpers the Metal 4 measurements share (0048:T004). It shows what
// the API does; the engine's backend is written apart from it (0048:T005).

#include <Metal/Metal.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "probe.hpp"

namespace probe {

template <typename T> using Ref = NS::SharedPtr<T>;

NS::String* text(std::string_view value);

// Takes ownership of a new object. A null one stops the probe with Metal's own reason.
template <typename T> Ref<T> own(T* object, std::string_view what, NS::Error* error = nullptr) {
    require(object != nullptr,
            std::format("no {}: {}", what,
                        error ? error->localizedDescription()->utf8String() : "no reason given"));
    return NS::TransferPtr(object);
}

template <typename Descriptor> Ref<Descriptor> make() {
    return NS::TransferPtr(Descriptor::alloc()->init());
}

// A result that must be the same on each run.
template <typename... Args> void measured(std::format_string<Args...> format, Args&&... args) {
    std::puts(("MEASURED " + std::format(format, std::forward<Args>(args)...)).c_str());
}

// A value that changes from one run or machine to the next.
template <typename... Args> void info(std::format_string<Args...> format, Args&&... args) {
    std::puts(("INFO " + std::format(format, std::forward<Args>(args)...)).c_str());
}

struct GpuTime {
    double start = 0.0; // s
    double end = 0.0;
};

class Gpu {
public:
    explicit Gpu(std::filesystem::path libraries);

    MTL::Device& device() const {
        return *device_.get();
    }

    // Resident from now on, as every allocation the GPU reads or writes.
    void reside(const MTL::Allocation* allocation);

    Ref<MTL::Buffer> buffer(std::size_t size);
    template <typename T> Ref<MTL::Buffer> buffer(std::span<const T> values) {
        Ref<MTL::Buffer> result = buffer(values.size_bytes());
        std::memcpy(result->contents(), values.data(), values.size_bytes());
        return result;
    }
    Ref<MTL::Texture> texture(const MTL::TextureDescriptor* desc);

    // A library of the engine, built by slangc and Apple's compiler, and one from source.
    Ref<MTL::Library> built_library(std::string_view name) const;
    Ref<MTL::Library> library(std::string_view source) const;

    // `group` zero leaves the size to the dispatch alone.
    Ref<MTL::ComputePipelineState> compute(const MTL::Library* library, std::string_view entry,
                                           MTL::Size group = MTL::Size(0, 0, 0)) const;
    Ref<MTL::RenderPipelineState> render(const MTL4::RenderPipelineDescriptor* desc) const;
    static Ref<MTL4::LibraryFunctionDescriptor> function(const MTL::Library* library,
                                                         std::string_view entry);
    Ref<MTL4::ArgumentTable> argument_table() const;

    // Records, submits and waits. An execution error stops the probe.
    GpuTime run(const std::function<void(MTL4::CommandBuffer&)>& record);

private:
    Ref<MTL::Device> device_;
    Ref<MTL4::CommandQueue> queue_;
    Ref<MTL4::CommandAllocator> allocator_;
    Ref<MTL4::CommandBuffer> commands_;
    Ref<MTL4::Compiler> compiler_;
    Ref<MTL::ResidencySet> residency_;
    Ref<MTL::SharedEvent> done_;
    std::uint64_t submitted_ = 0;
    std::filesystem::path libraries_;
};

template <typename T> std::span<const T> contents(const Ref<MTL::Buffer>& buffer) {
    return {static_cast<const T*>(buffer->contents()), buffer->length() / sizeof(T)};
}

Ref<MTL::TextureDescriptor> texture_2d(MTL::PixelFormat format, std::uint32_t size,
                                       MTL::TextureUsage usage);

// All earlier work of the queue, before any later stage of this encoder.
void wait_for_queue(MTL4::CommandEncoder& encoder,
                    MTL4::VisibilityOptions visibility = MTL4::VisibilityOptionDevice);

// A tightly packed copy of level 0 of a layer, after all earlier work.
void copy_to_buffer(MTL4::CommandBuffer& commands, const MTL::Texture* source,
                    const MTL::Buffer* destination, std::size_t texel_size, std::uint32_t layer = 0,
                    MTL4::VisibilityOptions visibility = MTL4::VisibilityOptionDevice);

void clip_space(Gpu& gpu);
void bindings(Gpu& gpu);
void placement_heaps(Gpu& gpu);
void timestamps(Gpu& gpu);

} // namespace probe
