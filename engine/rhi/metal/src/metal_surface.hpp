#pragma once

namespace CA {
class MetalLayer;
}
namespace MTL {
class Device;
}

namespace aurore::rhi {

// The CAMetalLayer the device draws into, in a view it adds to the borrowed window (ADR-0047
// Decision 2). The view lets every event through to the window's own. Main thread only, as AppKit.
class MetalSurface {
public:
    // `window` is an NSWindow. The size is in pixels.
    MetalSurface(void* window, MTL::Device& device, int width, int height);
    ~MetalSurface();
    MetalSurface(const MetalSurface&) = delete;
    MetalSurface& operator=(const MetalSurface&) = delete;
    MetalSurface(MetalSurface&&) = delete;
    MetalSurface& operator=(MetalSurface&&) = delete;

    // The size of the next drawables, in pixels and above zero. The view follows the window by
    // itself, and stretches a drawable of the previous size until then.
    void resize(int width, int height);

    [[nodiscard]] CA::MetalLayer& layer() const {
        return *layer_;
    }

private:
    void* view_ = nullptr; // an owned NSView
    CA::MetalLayer* layer_ = nullptr;
};

} // namespace aurore::rhi
