#import <AppKit/AppKit.h>
#include <stdint.h>

@interface HilenCoverPanel : NSPanel
@end

@implementation HilenCoverPanel
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return NO; }
- (NSRect)constrainFrameRect:(NSRect)frame toScreen:(NSScreen *)screen { return frame; }
@end

void *hl_window_create_cover_panel(const char *title, int32_t x, int32_t y, int32_t width, int32_t height) {
    @autoreleasepool {
        NSScreen *primary = NSScreen.screens.firstObject;
        if (!primary) return NULL;
        NSRect frame = NSMakeRect(x, NSMaxY(primary.frame) - y - height, width, height);
        HilenCoverPanel *panel = [[HilenCoverPanel alloc]
            initWithContentRect:frame
                      styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                        backing:NSBackingStoreBuffered
                          defer:NO];
        panel.title = [NSString stringWithUTF8String:title];
        panel.releasedWhenClosed = NO;
        panel.hidesOnDeactivate = NO;
        panel.worksWhenModal = YES;
        panel.hasShadow = NO;
        panel.acceptsMouseMovedEvents = YES;
        panel.colorSpace = NSColorSpace.sRGBColorSpace;
        panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
            | NSWindowCollectionBehaviorFullScreenAuxiliary
            | NSWindowCollectionBehaviorStationary
            | NSWindowCollectionBehaviorIgnoresCycle;
        return (__bridge_retained void *)panel;
    }
}

void hl_window_show_cover_panel(void *handle) {
    NSPanel *panel = (__bridge NSPanel *)handle;
    panel.level = NSScreenSaverWindowLevel;
    [panel orderFrontRegardless];
    [panel makeKeyWindow];
}

void hl_window_close_cover_panel(void *handle) {
    NSPanel *panel = (__bridge_transfer NSPanel *)handle;
    [panel close];
}
