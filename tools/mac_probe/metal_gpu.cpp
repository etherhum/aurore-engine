#define NS_PRIVATE_IMPLEMENTATION
#define MTL_PRIVATE_IMPLEMENTATION
#include <future>
#include <memory>
#include <utility>

#include "metal_probe.hpp"

namespace probe {

NS::String* text(std::string_view value) {
    return NS::String::string(std::string(value).c_str(), NS::UTF8StringEncoding);
}

Gpu::Gpu(std::filesystem::path libraries) : libraries_(std::move(libraries)) {
    NS::Error* error = nullptr;
    device_ = own(MTL::CreateSystemDefaultDevice(), "Metal device");
    queue_ = own(device_->newMTL4CommandQueue(), "Metal 4 command queue");
    allocator_ = own(device_->newCommandAllocator(), "command allocator");
    commands_ = own(device_->newCommandBuffer(), "command buffer");
    done_ = own(device_->newSharedEvent(), "shared event");
    const auto compiler = make<MTL4::CompilerDescriptor>();
    MTL4::Compiler* const created = device_->newCompiler(compiler.get(), &error);
    compiler_ = own(created, "compiler", error);
    const auto residency = make<MTL::ResidencySetDescriptor>();
    MTL::ResidencySet* const set = device_->newResidencySet(residency.get(), &error);
    residency_ = own(set, "residency set", error);
    queue_->addResidencySet(residency_.get());
}

void Gpu::reside(const MTL::Allocation* allocation) {
    residency_->addAllocation(allocation);
    residency_->commit();
}

Ref<MTL::Buffer> Gpu::buffer(std::size_t size) {
    auto result = own(device_->newBuffer(size, MTL::ResourceStorageModeShared), "buffer");
    reside(result.get());
    return result;
}

Ref<MTL::Texture> Gpu::texture(const MTL::TextureDescriptor* desc) {
    auto result = own(device_->newTexture(desc), "texture");
    reside(result.get());
    return result;
}

Ref<MTL::Library> Gpu::built_library(std::string_view name) const {
    const std::string path = (libraries_ / std::format("{}.metallib", name)).native();
    NS::Error* error = nullptr;
    MTL::Library* const library = device_->newLibrary(NS::URL::fileURLWithPath(text(path)), &error);
    return own(library, path, error);
}

Ref<MTL::Library> Gpu::library(std::string_view source) const {
    NS::Error* error = nullptr;
    MTL::Library* const library = device_->newLibrary(text(source), nullptr, &error);
    return own(library, "library from source", error);
}

Ref<MTL4::LibraryFunctionDescriptor> Gpu::function(const MTL::Library* library,
                                                   std::string_view entry) {
    auto result = make<MTL4::LibraryFunctionDescriptor>();
    result->setLibrary(library);
    result->setName(text(entry));
    return result;
}

Ref<MTL::ComputePipelineState> Gpu::compute(const MTL::Library* library, std::string_view entry,
                                            MTL::Size group) const {
    const auto kernel = function(library, entry);
    const auto desc = make<MTL4::ComputePipelineDescriptor>();
    desc->setComputeFunctionDescriptor(kernel.get());
    if (group.width != 0) {
        desc->setRequiredThreadsPerThreadgroup(group);
    }
    NS::Error* error = nullptr;
    MTL::ComputePipelineState* const pipeline =
        compiler_->newComputePipelineState(desc.get(), nullptr, &error);
    return own(pipeline, "compute pipeline", error);
}

Ref<MTL::RenderPipelineState> Gpu::render(const MTL4::RenderPipelineDescriptor* desc) const {
    NS::Error* error = nullptr;
    MTL::RenderPipelineState* const pipeline =
        compiler_->newRenderPipelineState(desc, nullptr, &error);
    return own(pipeline, "render pipeline", error);
}

Ref<MTL4::ArgumentTable> Gpu::argument_table() const {
    const auto desc = make<MTL4::ArgumentTableDescriptor>();
    desc->setMaxBufferBindCount(31);
    NS::Error* error = nullptr;
    MTL4::ArgumentTable* const table = device_->newArgumentTable(desc.get(), &error);
    return own(table, "argument table", error);
}

GpuTime Gpu::run(const std::function<void(MTL4::CommandBuffer&)>& record) {
    const auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
    allocator_->reset();
    commands_->beginCommandBuffer(allocator_.get());
    record(*commands_.get());
    commands_->endCommandBuffer();

    struct Feedback {
        GpuTime time;
        std::string error;
    };
    // Shared with the handler, which may still be returning after the wait.
    const auto feedback = std::make_shared<std::promise<Feedback>>();
    const auto options = make<MTL4::CommitOptions>();
    options->addFeedbackHandler([feedback](MTL4::CommitFeedback* result) {
        const NS::Error* const error = result->error();
        feedback->set_value({.time = {result->GPUStartTime(), result->GPUEndTime()},
                             .error = error ? error->localizedDescription()->utf8String() : ""});
    });
    const MTL4::CommandBuffer* const submitted = commands_.get();
    queue_->commit(&submitted, 1, options.get());
    queue_->signalEvent(done_.get(), ++submitted_);
    require(done_->waitUntilSignaledValue(submitted_, 20'000), "the GPU did not finish in 20 s");
    const Feedback result = feedback->get_future().get();
    require(result.error.empty(), std::format("the GPU reports: {}", result.error));
    return result.time;
}

Ref<MTL::TextureDescriptor> texture_2d(MTL::PixelFormat format, std::uint32_t size,
                                       MTL::TextureUsage usage) {
    auto desc = make<MTL::TextureDescriptor>();
    desc->setPixelFormat(format);
    desc->setWidth(size);
    desc->setHeight(size);
    desc->setStorageMode(MTL::StorageModePrivate);
    desc->setUsage(usage);
    return desc;
}

void wait_for_queue(MTL4::CommandEncoder& encoder, MTL4::VisibilityOptions visibility) {
    encoder.barrierAfterQueueStages(MTL::StageAll, MTL::StageAll, visibility);
}

void copy_to_buffer(MTL4::CommandBuffer& commands, const MTL::Texture* source,
                    const MTL::Buffer* destination, std::size_t texel_size, std::uint32_t layer,
                    MTL4::VisibilityOptions visibility) {
    MTL4::ComputeCommandEncoder& copy = *commands.computeCommandEncoder();
    wait_for_queue(copy, visibility);
    const std::size_t row = source->width() * texel_size;
    const std::size_t image = row * source->height();
    copy.copyFromTexture(source, layer, 0, MTL::Origin(0, 0, 0),
                         MTL::Size(source->width(), source->height(), 1), destination,
                         layer * image, row, image);
    copy.endEncoding();
}

} // namespace probe
