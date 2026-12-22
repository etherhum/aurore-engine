#include "mac_dialog_driver.hpp"

#import <AppKit/AppKit.h>
#include <utility>

namespace aurore::test {

namespace {

int popup_items(NSView* view) {
    if ([view isKindOfClass:[NSPopUpButton class]]) {
        return static_cast<int>(static_cast<NSPopUpButton*>(view).numberOfItems);
    }
    int items = 0;
    for (NSView* child in view.subviews) {
        items += popup_items(child);
    }
    return items;
}

std::string text(NSString* value) {
    return value != nil ? value.UTF8String : "";
}

NSButton* find_button(NSView* view, NSString* title) {
    if ([view isKindOfClass:[NSButton class]] &&
        [static_cast<NSButton*>(view).title isEqualToString:title]) {
        return static_cast<NSButton*>(view);
    }
    for (NSView* child in view.subviews) {
        if (NSButton* found = find_button(child, title)) {
            return found;
        }
    }
    return nil;
}

// Every text the view shows, one per line.
std::string all_text(NSView* view) {
    std::string result;
    if ([view isKindOfClass:[NSTextField class]]) {
        result = text(static_cast<NSTextField*>(view).stringValue) + "\n";
    }
    for (NSView* child in view.subviews) {
        result += all_text(child);
    }
    return result;
}

} // namespace

void answer_next_alert(std::string button, std::string& message) {
    std::string* shown = &message;
    NSTimer* timer = [NSTimer
        timerWithTimeInterval:0.05
                      repeats:YES
                        block:^(NSTimer* self_timer) {
                          NSWindow* modal = NSApp.modalWindow;
                          if (modal == nil || !modal.visible) {
                              return;
                          }
                          [self_timer invalidate];
                          NSButton* found = find_button(modal.contentView, @(button.c_str()));
                          if (found == nil) {
                              [NSApp abortModal];
                              return;
                          }
                          *shown = all_text(modal.contentView);
                          [found performClick:nil];
                        }];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}

void cancel_next_dialog(DialogObservation& observation, std::function<void()> while_open) {
    __block int ticks = 0;
    DialogObservation* seen = &observation;
    NSTimer* timer =
        [NSTimer timerWithTimeInterval:0.05
                               repeats:YES
                                 block:^(NSTimer* self_timer) {
                                   NSWindow* modal = NSApp.modalWindow;
                                   if (![modal isKindOfClass:[NSSavePanel class]]) {
                                       return;
                                   }
                                   NSSavePanel* panel = static_cast<NSSavePanel*>(modal);
                                   // One second: the panel's own process has to load the folder.
                                   if (++ticks < 20) {
                                       return;
                                   }
                                   [self_timer invalidate];
                                   seen->seen = true;
                                   seen->sheet = panel.sheetParent != nil;
                                   seen->message = text(panel.message);
                                   seen->directory = text(panel.directoryURL.path);
                                   seen->name = text(panel.nameFieldStringValue);
                                   seen->filter_menu_items = popup_items(panel.accessoryView);
                                   if (while_open) {
                                       while_open();
                                   }
                                   [panel cancel:nil];
                                 }];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}

} // namespace aurore::test
