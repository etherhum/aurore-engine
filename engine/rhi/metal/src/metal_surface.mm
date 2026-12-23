// The only Objective-C of the Metal backend (ADR-0051 Decision 3).

#include "metal_surface.hpp"

#include <aurore/core/logging.hpp>

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/CAMetalLayer.h>
#include <stdexcept>

@interface AuroreMetalView : NSView
@end

@implementation AuroreMetalView
- (CALayer*)makeBackingLayer {
    return [CAMetalLayer layer];
}
// The window's own view keeps the mouse and the keyboard.
- (NSView*)hitTest:(NSPoint)point {
    return nil;
}
@end

namespace aurore::rhi {

MetalSurface::MetalSurface(void* window, MTL::Device& device, int width, int height) {
    if (!NSThread.isMainThread) {
        throw std::logic_error("On a Mac only the main thread can make a device for a window");
    }
    @autoreleasepool {
        NSView* const content = ((__bridge NSWindow*)window).contentView;
        if (content == nil) {
            throw std::invalid_argument("The window has no content view");
        }
        AuroreMetalView* const view = [[AuroreMetalView alloc] initWithFrame:content.bounds];
        view.wantsLayer = YES;
        view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;

        CAMetalLayer* const layer = (CAMetalLayer*)view.layer;
        layer.device = (__bridge id<MTLDevice>)&device;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm_sRGB;
        // The engine writes sRGB, as on Windows: without a colour space a wide display shows it too
        // vivid.
        CGColorSpaceRef const srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        layer.colorspace = srgb;
        CGColorSpaceRelease(srgb);
        layer.framebufferOnly = YES;
        layer.opaque = YES;

        [content addSubview:view];
        layer_ = (__bridge CA::MetalLayer*)layer;
        view_ = (__bridge_retained void*)view;
    }
    if (width > 0 && height > 0) {
        resize(width, height);
    }
}

MetalSurface::~MetalSurface() {
    @autoreleasepool {
        AuroreMetalView* const view = (__bridge_transfer AuroreMetalView*)view_;
        [view removeFromSuperview];
    }
}

void MetalSurface::resize(int width, int height) {
    @autoreleasepool {
        ((__bridge CAMetalLayer*)layer_).drawableSize = CGSizeMake(width, height);
    }
    AURORE_LOG_INFO("RHI", "Metal surface: {}x{} pixels.", width, height);
}

} // namespace aurore::rhi
