// The Mac file dialogs over AppKit's open and save panels (ADR-0047 Decision 2). A sheet on the
// parent window, run in a modal loop, keeps the blocking contract of file_dialog.hpp; SDL's own
// dialogs return at once and would need the event pump that the caller has stopped.

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/platform/file_dialog.hpp>

#import <AppKit/AppKit.h>
#include <string>
#include <system_error>
#include <utility>

#include "file_dialog_rules.hpp"

namespace {

// nil for text that is not valid UTF-8.
NSString* to_ns(std::string_view text) {
    return [[NSString alloc] initWithBytes:text.data()
                                    length:text.size()
                                  encoding:NSUTF8StringEncoding];
}

} // namespace

// Filters the open panel and completes the name typed in the save panel.
@interface AuroreFileDialogDelegate : NSObject <NSOpenSavePanelDelegate> {
@public
    std::vector<aurore::platform::FileFilter> filters;
    std::string extension;
    NSUInteger selected;
    __weak NSSavePanel* shown;
}
@end

@implementation AuroreFileDialogDelegate

- (BOOL)panel:(id)sender shouldEnableURL:(NSURL*)url {
    (void)sender;
    if (filters.empty() || !url.isFileURL) {
        return YES;
    }
    NSNumber* directory = nil;
    if ([url getResourceValue:&directory forKey:NSURLIsDirectoryKey error:nil] &&
        directory.boolValue) {
        return YES; // to browse into it
    }
    NSString* name = url.lastPathComponent;
    return name != nil &&
           aurore::platform::mac::matches_filter(filters[selected].pattern, name.UTF8String);
}

// AppKit asks before replacing the file this returns, so the added extension can never lead to
// an overwrite the user did not accept.
- (NSString*)panel:(id)sender userEnteredFilename:(NSString*)filename confirmed:(BOOL)confirmed {
    (void)sender;
    if (!confirmed) {
        return filename;
    }
    return to_ns(aurore::platform::mac::with_default_extension(filename.UTF8String, extension));
}

- (void)chooseFilter:(NSPopUpButton*)popup {
    selected = static_cast<NSUInteger>(popup.indexOfSelectedItem);
    [shown validateVisibleColumns];
}

@end

namespace aurore::platform {

namespace {

// The drop-down of an open panel with several filters.
NSView* filter_menu(AuroreFileDialogDelegate* delegate) {
    NSPopUpButton* popup = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    for (const FileFilter& filter : delegate->filters) {
        // Through the menu: addItemWithTitle: on the button would merge equal names.
        NSString* name = to_ns(filter.name);
        [popup.menu addItemWithTitle:name != nil ? name : @"?" action:nil keyEquivalent:@""];
    }
    popup.target = delegate;
    popup.action = @selector(chooseFilter:);
    [popup sizeToFit];
    NSView* view = [[NSView alloc] initWithFrame:NSInsetRect(popup.frame, -8.0, -8.0)];
    [popup setFrameOrigin:NSMakePoint(8.0, 8.0)];
    popup.autoresizingMask = NSViewMinXMargin | NSViewMaxXMargin;
    [view addSubview:popup];
    return view;
}

std::optional<std::filesystem::path> run(NSSavePanel* panel, AuroreFileDialogDelegate* delegate,
                                         const Window& parent, std::string_view title,
                                         const std::filesystem::path& initial_dir) {
    // A sheet has no title bar: the message is what the user reads.
    if (NSString* text = to_ns(title); text.length > 0) {
        panel.title = text;
        panel.message = text;
    }
    std::error_code ec;
    if (!initial_dir.empty() && std::filesystem::is_directory(initial_dir, ec)) {
        panel.directoryURL = [NSURL fileURLWithPath:to_ns(core::to_utf8(initial_dir))
                                        isDirectory:YES];
    }
    panel.delegate = delegate;
    delegate->shown = panel;

    // The modal loop delivers every event, so the caller's own pump stays stopped. The window
    // loses the keyboard focus to the panel: the next pump releases held keys and a capture.
    NSWindow* window = (__bridge NSWindow*)parent.native_window().window;
    NSModalResponse response = NSModalResponseCancel;
    if (window.visible && window.attachedSheet == nil) {
        [panel beginSheetModalForWindow:window
                      completionHandler:^(NSModalResponse result) {
                        [NSApp stopModalWithCode:result];
                      }];
        response = [NSApp runModalForWindow:panel];
        // AppKit does not give the keyboard back after a sheet closed inside a modal loop.
        [window makeKeyWindow];
    } else {
        // Hidden or minimized: a sheet would bring the window back.
        response = [panel runModal];
    }
    panel.delegate = nil; // the panel does not keep it alive
    if (response != NSModalResponseOK) {
        return std::nullopt;
    }
    // Not fileSystemRepresentation: it decomposes accents, and the result would differ from the
    // name a directory listing gives.
    const char* chosen = panel.URL.path.UTF8String;
    if (chosen == nullptr) {
        AURORE_LOG_ERROR("Platform", "File dialog: no file-system path for the selection");
        return std::nullopt;
    }
    return core::path_from_utf8(chosen);
}

// Logs and returns false when no dialog can be shown.
bool can_show(const Window& parent) {
    if (!NSThread.isMainThread || parent.native_window().kind != NativeWindowKind::Cocoa) {
        AURORE_LOG_ERROR("Platform",
                         "File dialog: needs the main thread and a window of the Mac backend");
        return false;
    }
    return true;
}

} // namespace

std::optional<std::filesystem::path> open_file_dialog(const Window& parent, std::string_view title,
                                                      std::span<const FileFilter> filters,
                                                      const std::filesystem::path& initial_dir) {
    if (!can_show(parent)) {
        return std::nullopt;
    }
    @autoreleasepool {
        AuroreFileDialogDelegate* delegate = [[AuroreFileDialogDelegate alloc] init];
        delegate->filters = usable_filters(filters);
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        panel.canChooseFiles = YES;
        panel.canChooseDirectories = NO;
        panel.allowsMultipleSelection = NO;
        // A package (.app) is a folder, not a file the engine can read.
        panel.treatsFilePackagesAsDirectories = YES;
        if (delegate->filters.size() > 1) {
            panel.accessoryView = filter_menu(delegate);
            panel.accessoryViewDisclosed = YES;
        }
        return run(panel, delegate, parent, title, initial_dir);
    }
}

// AppKit shows existing files greyed out in a save panel whatever the filter, so the filters
// only give the default extension here and there is no drop-down.
std::optional<std::filesystem::path> save_file_dialog(const Window& parent, std::string_view title,
                                                      std::span<const FileFilter> filters,
                                                      const std::filesystem::path& initial_dir,
                                                      std::string_view default_name) {
    if (!can_show(parent)) {
        return std::nullopt;
    }
    @autoreleasepool {
        AuroreFileDialogDelegate* delegate = [[AuroreFileDialogDelegate alloc] init];
        delegate->extension = default_extension(filters);
        NSSavePanel* panel = [NSSavePanel savePanel];
        panel.canCreateDirectories = YES;
        panel.extensionHidden = NO;
        panel.treatsFilePackagesAsDirectories = YES;
        if (NSString* name = to_ns(leaf_file_name(default_name)); name.length > 0) {
            panel.nameFieldStringValue = name;
        }
        return run(panel, delegate, parent, title, initial_dir);
    }
}

} // namespace aurore::platform
