#import <AppKit/AppKit.h>
#include "hilen_window_shortcuts.h"

void hl_window_route_close_shortcut(void) {
    for (NSMenuItem* item in NSApp.windowsMenu.itemArray) {
        if (item.action == @selector(performClose:) &&
            [item.keyEquivalent isEqualToString:@"w"] &&
            item.keyEquivalentModifierMask == NSEventModifierFlagCommand) {
            item.keyEquivalent = @"";
        }
    }
}
