#import <UIKit/UIKit.h>
#include <SDL3/SDL.h>

// Use the pinned static SDL's event allocator so the text survives the next poll.
extern void SDL_SendEditingText(const char *text, int start, int length);

static int character_offset(NSString *text, NSInteger offset) {
    if (offset < 0 || (NSUInteger)offset > text.length) return -1;
    return (int)SDL_utf8strlen([text substringToIndex:offset].UTF8String);
}

void *hl_window_watch_marked_text(SDL_Window *window) {
    __weak UIWindow *owner = (__bridge UIWindow *)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
    __block BOOL composing = NO;
    id observer = [NSNotificationCenter.defaultCenter
        addObserverForName:UITextFieldTextDidChangeNotification object:nil queue:nil
        usingBlock:^(NSNotification *note) {
            UITextField *field = note.object;
            if (!owner || field.window != owner || field.delegate != (id)owner.rootViewController ||
                SDL_GetKeyboardFocus() != window || !SDL_TextInputActive(window)) return;
            UITextRange *marked = field.markedTextRange;
            if (!marked) {
                if (composing) SDL_SendEditingText("", 0, 0);
                composing = NO;
                return;
            }
            NSString *text = [field textInRange:marked];
            UITextRange *selection = field.selectedTextRange;
            int start = -1, end = -1;
            if (selection) {
                start = character_offset(text, [field offsetFromPosition:marked.start toPosition:selection.start]);
                end = character_offset(text, [field offsetFromPosition:marked.start toPosition:selection.end]);
            }
            composing = text.length != 0;
            SDL_SendEditingText(text.UTF8String, start, start >= 0 && end >= start ? end - start : -1);
        }];
    return (__bridge_retained void *)observer;
}

void hl_window_unwatch_marked_text(void *observer) {
    [NSNotificationCenter.defaultCenter removeObserver:(__bridge_transfer id)observer];
}

void hl_window_detach_keyboard(SDL_Window *window) {
    UIWindow *owner = (__bridge UIWindow *)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
    // UIKit can retain the SDL controller past the lifetime of its SDL_Window.
    if (owner.rootViewController) [NSNotificationCenter.defaultCenter removeObserver:owner.rootViewController];
}

void *hl_window_console(void) {
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class]) continue;
        UIWindow *console = ((UIWindowScene *)scene).keyWindow;
        if (console) return (__bridge_retained void *)console;
    }
    return NULL;
}

void hl_window_restore_console(void *handle) {
    UIWindow *console = (__bridge_transfer UIWindow *)handle;
    [console makeKeyWindow];
}

bool hl_window_ios_inactive(void) {
    return UIApplication.sharedApplication.applicationState != UIApplicationStateActive;
}

int32_t hl_window_ios_orientation(SDL_Window *window) {
    UIWindow *owner = (__bridge UIWindow *)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
    return (int32_t)owner.windowScene.interfaceOrientation;
}
