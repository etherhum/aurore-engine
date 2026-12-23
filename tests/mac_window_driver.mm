#include "mac_window_driver.hpp"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/CAMetalLayer.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

namespace aurore::test {

void set_window_size(void* window, int width, int height) {
    [(__bridge NSWindow*)window setContentSize:NSMakeSize(width, height)];
}

void minimize_window(void* window) {
    [(__bridge NSWindow*)window miniaturize:nil];
}

void restore_window(void* window) {
    [(__bridge NSWindow*)window deminiaturize:nil];
}

std::size_t metal_views(void* window) {
    std::size_t count = 0;
    for (NSView* view in ((__bridge NSWindow*)window).contentView.subviews) {
        count += [view.layer isKindOfClass:[CAMetalLayer class]] ? 1 : 0;
    }
    return count;
}

std::array<int, 2> drawable_size(void* window) {
    std::array<int, 2> result{};
    for (NSView* view in ((__bridge NSWindow*)window).contentView.subviews) {
        if ([view.layer isKindOfClass:[CAMetalLayer class]]) {
            const CGSize size = ((CAMetalLayer*)view.layer).drawableSize;
            result = {static_cast<int>(size.width), static_cast<int>(size.height)};
        }
    }
    return result;
}

std::optional<std::array<std::uint8_t, 3>> shown_color(void* window) {
    NSWindow* const target = (__bridge NSWindow*)window;
    const CGWindowID number = static_cast<CGWindowID>(target.windowNumber);
    const NSSize frame = target.frame.size;
    const NSSize content = target.contentView.frame.size;

    dispatch_semaphore_t const done = dispatch_semaphore_create(0);
    __block CGImageRef image = nullptr;
    [SCShareableContent getCurrentProcessShareableContentWithCompletionHandler:^(
                            SCShareableContent* shareable, NSError*) {
      for (SCWindow* candidate in shareable.windows) {
          if (candidate.windowID != number) {
              continue;
          }
          SCStreamConfiguration* const config = [SCStreamConfiguration new];
          config.width = static_cast<std::size_t>(frame.width);
          config.height = static_cast<std::size_t>(frame.height);
          config.colorSpaceName = kCGColorSpaceSRGB;
          config.showsCursor = NO;
          config.ignoreShadowsSingleWindow = YES;
          [SCScreenshotManager
              captureImageWithFilter:[[SCContentFilter alloc]
                                         initWithDesktopIndependentWindow:candidate]
                       configuration:config
                   completionHandler:^(CGImageRef captured, NSError*) {
                     image = CGImageRetain(captured);
                     dispatch_semaphore_signal(done);
                   }];
          return;
      }
      dispatch_semaphore_signal(done);
    }];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)) != 0 ||
        image == nullptr) {
        return std::nullopt;
    }

    // Draws the picture so that the wanted pixel lands on a bitmap of one pixel. Rows count from
    // the bottom here, like the content under the title bar.
    std::array<std::uint8_t, 4> pixel{};
    CGColorSpaceRef const srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef const bitmap = CGBitmapContextCreate(
        pixel.data(), 1, 1, 8, 4, srgb, static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedLast));
    CGContextDrawImage(
        bitmap, CGRectMake(-content.width / 2, -content.height / 2, frame.width, frame.height),
        image);
    CGContextRelease(bitmap);
    CGColorSpaceRelease(srgb);
    CGImageRelease(image);
    return std::array<std::uint8_t, 3>{pixel[0], pixel[1], pixel[2]};
}

} // namespace aurore::test
