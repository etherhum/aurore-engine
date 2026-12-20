#pragma once

#include <aurore/rhi/device.hpp>
#include <aurore/rhi/handles.hpp>

#include <type_traits>
#include <utility>

namespace aurore::scene_renderer {

// A GPU resource with one owner, destroyed with it (the device defers that past the frames in
// flight). The device outlives it.
template <typename Handle> class Owned {
public:
    Owned() = default;
    Owned(rhi::Device& device, Handle handle) noexcept : device_(&device), handle_(handle) {}
    ~Owned() {
        reset();
    }
    Owned(Owned&& other) noexcept
        : device_(other.device_), handle_(std::exchange(other.handle_, {})) {}
    Owned& operator=(Owned&& other) noexcept {
        if (this != &other) {
            reset();
            device_ = other.device_;
            handle_ = std::exchange(other.handle_, {});
        }
        return *this;
    }
    Owned(const Owned&) = delete;
    Owned& operator=(const Owned&) = delete;

    [[nodiscard]] Handle get() const noexcept {
        return handle_;
    }

private:
    void reset() noexcept {
        if (device_ == nullptr || !handle_.valid()) {
            return;
        }
        if constexpr (std::is_same_v<Handle, rhi::BufferHandle>) {
            device_->destroy_buffer(handle_);
        } else if constexpr (std::is_same_v<Handle, rhi::ImageHandle>) {
            device_->destroy_image(handle_);
        } else {
            device_->destroy_pipeline(handle_);
        }
        handle_ = {};
    }

    rhi::Device* device_ = nullptr;
    Handle handle_{};
};

using OwnedBuffer = Owned<rhi::BufferHandle>;
using OwnedImage = Owned<rhi::ImageHandle>;
using OwnedPipeline = Owned<rhi::PipelineHandle>;

} // namespace aurore::scene_renderer
