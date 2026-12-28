#import <AppKit/AppKit.h>
#include <assert.h>
#include "hilen_window_shortcuts.h"

@interface CloseReceiver : NSObject
@property int closes;
- (void)performClose:(id)sender;
@end

@implementation CloseReceiver
- (void)performClose:(id)sender { self.closes++; }
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Window"];
        NSApp.windowsMenu = menu;
        CloseReceiver* receiver = [CloseReceiver new];
        NSMenuItem* close = [menu addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
        close.target = receiver;
        NSMenuItem* minimize = [menu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
        NSEvent* press = [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint
            modifierFlags:NSEventModifierFlagCommand timestamp:0 windowNumber:0 context:nil
            characters:@"w" charactersIgnoringModifiers:@"w" isARepeat:NO keyCode:13];

        assert([menu performKeyEquivalent:press]);
        assert(receiver.closes == 1);
        hl_window_route_close_shortcut();
        assert(![menu performKeyEquivalent:press]);
        assert(receiver.closes == 1);
        assert([minimize.keyEquivalent isEqualToString:@"m"]);
        [menu performActionForItemAtIndex:0];
        assert(receiver.closes == 2);
    }
}
