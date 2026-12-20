#include <aurore/render_graph/transient_pool.hpp>

#include <algorithm>
#include <array>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace aurore::render_graph {

namespace {

constexpr std::array<std::pair<TransientMode, std::string_view>, 3> kModeNames{{
    {TransientMode::Aliased, "aliased"},
    {TransientMode::Pooled, "pooled"},
    {TransientMode::Clobbered, "clobbered"},
}};

template <typename Resource, typename Desc>
[[nodiscard]] bool take(std::vector<Resource>& free, const Desc& desc, Resource& result) {
    const auto it = std::ranges::find(free, desc, &Resource::desc);
    if (it == free.end()) {
        return false;
    }
    result = std::move(*it);
    free.erase(it);
    return true;
}

template <typename Resource, typename Destroy>
void age(std::vector<Resource>& free, const Destroy& destroy) {
    std::erase_if(free, [&](Resource& resource) {
        if (++resource.idle_frames <= TransientPool::kRetainedFrames) {
            return false;
        }
        destroy(resource);
        return true;
    });
}

template <typename Resource, typename Desc, typename Create>
[[nodiscard]] auto find_or_create(std::vector<Resource>& placed, const Desc& desc,
                                  std::uint64_t offset, const Create& create) {
    auto it = std::ranges::find_if(placed, [&](const Resource& resource) {
        return resource.offset == offset && resource.desc == desc;
    });
    if (it == placed.end()) {
        const auto handle = create();
        if (!handle.valid()) {
            throw std::runtime_error("render graph: the device could not place a transient");
        }
        placed.push_back({.desc = desc, .offset = offset, .handle = handle});
        it = std::prev(placed.end());
    }
    it->idle_frames = 0;
    return it->handle;
}

} // namespace

std::optional<TransientMode> parse_transient_mode(std::string_view text) noexcept {
    for (const auto& [mode, name] : kModeNames) {
        if (name == text) {
            return mode;
        }
    }
    return std::nullopt;
}

std::string_view transient_mode_name(TransientMode mode) noexcept {
    for (const auto& [named, name] : kModeNames) {
        if (named == mode) {
            return name;
        }
    }
    return "unknown";
}

TransientPool::~TransientPool() {
    for (const Image& image : images_) {
        device_.destroy_image(image.handle);
    }
    for (const Buffer& buffer : buffers_) {
        device_.destroy_buffer(buffer.handle);
    }
    for (const Block& block : blocks_) {
        destroy(block);
    }
}

void TransientPool::destroy(const Block& block) {
    for (const auto& image : block.images) {
        device_.destroy_image(image.handle);
    }
    for (const auto& buffer : block.buffers) {
        device_.destroy_buffer(buffer.handle);
    }
    device_.destroy_memory(block.memory);
    allocated_bytes_ -= block.size;
}

void TransientPool::begin_frame() {
    last_frame_ = {.requested_bytes = std::exchange(requested_bytes_, 0),
                   .allocated_bytes = allocated_bytes_};
    const auto destroy_image = [this](const auto& image) { device_.destroy_image(image.handle); };
    const auto destroy_buffer = [this](const auto& buffer) {
        device_.destroy_buffer(buffer.handle);
    };
    age(images_, [&](const Image& image) {
        destroy_image(image);
        forget(image);
    });
    age(buffers_, [&](const Buffer& buffer) {
        destroy_buffer(buffer);
        forget(buffer);
    });
    age(blocks_, [this](const Block& block) { destroy(block); });
    for (Block& block : blocks_) {
        age(block.images, destroy_image);
        age(block.buffers, destroy_buffer);
    }
}

TransientPool::Image TransientPool::acquire(const rhi::ImageDesc& desc) {
    const std::uint64_t size = request(desc).size;
    Image image;
    if (!take(images_, desc, image)) {
        image = {.desc = desc,
                 .handle = device_.create_image(desc),
                 .states = std::vector(desc.array_layers, rhi::ResourceState::Undefined),
                 .size = size};
        if (!image.handle.valid()) {
            throw std::runtime_error("render graph: the device could not create a transient image");
        }
        allocated_bytes_ += size;
    }
    image.idle_frames = 0;
    return image;
}

TransientPool::Buffer TransientPool::acquire(const rhi::BufferDesc& desc) {
    const std::uint64_t size = request(desc).size;
    Buffer buffer;
    if (!take(buffers_, desc, buffer)) {
        buffer = {.desc = desc, .handle = device_.create_buffer(desc), .size = size};
        if (!buffer.handle.valid()) {
            throw std::runtime_error(
                "render graph: the device could not create a transient buffer");
        }
        allocated_bytes_ += size;
    }
    buffer.idle_frames = 0;
    return buffer;
}

void TransientPool::release(Image image) {
    images_.push_back(std::move(image));
}

void TransientPool::release(Buffer buffer) {
    buffers_.push_back(std::move(buffer));
}

void TransientPool::forget(const Image& image) noexcept {
    allocated_bytes_ -= image.size;
}

void TransientPool::forget(const Buffer& buffer) noexcept {
    allocated_bytes_ -= buffer.size;
}

TransientPool::Block TransientPool::acquire_block(const rhi::MemoryRequirements& needs) {
    auto best = blocks_.end();
    for (auto it = blocks_.begin(); it != blocks_.end(); ++it) {
        if (it->memory_types == needs.memory_types && it->size >= needs.size &&
            it->alignment >= needs.alignment && (best == blocks_.end() || it->size > best->size)) {
            best = it;
        }
    }
    if (best != blocks_.end()) {
        Block block = std::move(*best);
        blocks_.erase(best);
        // A block that no graph fills ages out, so one of the right size replaces it.
        if (block.size == needs.size) {
            block.idle_frames = 0;
        }
        return block;
    }
    Block block{.memory = device_.create_memory(needs),
                .size = needs.size,
                .alignment = needs.alignment,
                .memory_types = needs.memory_types};
    if (!block.memory.valid()) {
        throw std::runtime_error("render graph: the device could not create transient memory");
    }
    allocated_bytes_ += block.size;
    return block;
}

void TransientPool::release(Block block) {
    blocks_.push_back(std::move(block));
}

rhi::ImageHandle TransientPool::place(Block& block, const rhi::ImageDesc& desc,
                                      std::uint64_t offset) {
    return find_or_create(block.images, desc, offset,
                          [&] { return device_.create_placed_image(desc, block.memory, offset); });
}

rhi::BufferHandle TransientPool::place(Block& block, const rhi::BufferDesc& desc,
                                       std::uint64_t offset) {
    return find_or_create(block.buffers, desc, offset,
                          [&] { return device_.create_placed_buffer(desc, block.memory, offset); });
}

} // namespace aurore::render_graph
