#import <Metal/Metal.h>
#import <UIKit/UIKit.h>
#import <QuartzCore/CAMetalLayer.h>
#include <SDL3/SDL.h>
#include "hilen_window.h"

@interface WindowTest : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@end

static int next_event(HlWindow handle) {
    for (int i = 0; i < 100; i++) {
        int kind = hl_window_poll(handle);
        if (kind >= 3) return kind;
        SDL_Delay(10);
    }
    return 0;
}

static void rotate(HlWindow handle, UIWindow *console, bool landscape) {
    dispatch_sync(dispatch_get_main_queue(), ^{
        UIInterfaceOrientationMask mask = landscape ? UIInterfaceOrientationMaskLandscapeRight : UIInterfaceOrientationMaskPortrait;
        UIWindowSceneGeometryPreferencesIOS *preferences =
            [[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:mask];
        [console.windowScene requestGeometryUpdateWithPreferences:preferences errorHandler:^(NSError *error) {
            NSLog(@"%@", error);
        }];
    });
    for (int i = 0; i < 300; i++) {
        if (hl_window_poll(handle) == 2 &&
            (hl_window_dimension(handle, 0) > hl_window_dimension(handle, 1)) == landscape) {
            SDL_Delay(500);
            dispatch_sync(dispatch_get_main_queue(), ^{
                UIView *view = console.windowScene.keyWindow.rootViewController.view;
                CAMetalLayer *layer = (CAMetalLayer *)view.layer;
                assert(hl_window_dimension(handle, 2) == layer.drawableSize.width);
                assert(hl_window_dimension(handle, 3) == layer.drawableSize.height);
                assert(hl_window_safe_inset(handle, 0) == ceil(view.safeAreaInsets.left));
                assert(hl_window_safe_inset(handle, 2) == ceil(view.safeAreaInsets.right));
                fprintf(stderr, "rotated %g x %g, left %g, right %g\n", layer.drawableSize.width,
                        layer.drawableSize.height, view.safeAreaInsets.left, view.safeAreaInsets.right);
            });
            return;
        }
        SDL_Delay(10);
    }
    assert(false);
}

static void cycle(UIWindow *console, bool first) {
    HlWindow handle = hl_window_open("Test", 320, 240, true);
    if (!handle) fprintf(stderr, "%s\n", hl_window_error());
    assert(handle);
    assert(!hl_window_suspended(handle));
    assert(!hl_window_resize(handle, 40, 50));
    CAMetalLayer *layer = (__bridge CAMetalLayer *)hl_window_metal_layer(handle);
    dispatch_sync(dispatch_get_main_queue(), ^{
        UIWindow *window = console.windowScene.keyWindow;
        assert(window && window != console);
        UIView *view = window.rootViewController.view;
        assert(view.layer == layer && view.multipleTouchEnabled);
        int w, h;
        assert(hl_window_pixels(handle, &w, &h));
        assert(w == layer.drawableSize.width && h == layer.drawableSize.height);
        assert(hl_window_dimension(handle, 0) == view.bounds.size.width);
        assert(hl_window_dimension(handle, 1) == view.bounds.size.height);
        assert(hl_window_scale(handle) == layer.contentsScale);
        assert(hl_window_safe_inset(handle, 1) == ceil(view.safeAreaInsets.top));
        assert(hl_window_safe_inset(handle, 3) == ceil(view.safeAreaInsets.bottom));
        fprintf(stderr, "drawable %d x %d, scale %g, top %g, bottom %g\n", w, h,
                layer.contentsScale, view.safeAreaInsets.top, view.safeAreaInsets.bottom);
    });
    if (first) {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        layer.device = device;
        id<CAMetalDrawable> frame = [layer nextDrawable];
        assert(frame);
        id<MTLCommandQueue> queue = [device newCommandQueue];
        id<MTLCommandBuffer> commands = [queue commandBuffer];
        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = frame.texture;
        pass.colorAttachments[0].loadAction = MTLLoadActionClear;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        pass.colorAttachments[0].clearColor = MTLClearColorMake(0.1, 0.3, 0.6, 1);
        [[commands renderCommandEncoderWithDescriptor:pass] endEncoding];
        [commands presentDrawable:frame];
        [commands commit];
        [commands waitUntilCompleted];
        assert(commands.status == MTLCommandBufferStatusCompleted);
        rotate(handle, console, true);
        rotate(handle, console, false);
        if (getenv("TEST_APP_SWITCH")) {
            fprintf(stderr, "ready to switch\n");
            for (int i = 0; i < 15; i++) {
                if (next_event(handle) == 13) break;
            }
            assert(hl_window_suspended(handle));
            int event = 0;
            for (int i = 0; i < 15 && event != 14; i++) event = next_event(handle);
            assert(event == 14 && !hl_window_suspended(handle));
            fprintf(stderr, "resumed\n");
        }
    }
    dispatch_sync(dispatch_get_main_queue(), ^{
        SDL_Event finger = {.type = SDL_EVENT_FINGER_DOWN};
        finger.tfinger.windowID = SDL_GetWindowID(SDL_GetKeyboardFocus());
        finger.tfinger.touchID = 1;
        finger.tfinger.fingerID = 1;
        finger.tfinger.x = 0.5f;
        finger.tfinger.y = 0.25f;
        assert(SDL_PushEvent(&finger));
        finger.tfinger.fingerID = 2;
        assert(SDL_PushEvent(&finger));
        finger.type = SDL_EVENT_FINGER_CANCELED;
        assert(SDL_PushEvent(&finger));
        finger.tfinger.fingerID = 1;
        finger.type = SDL_EVENT_FINGER_UP;
        assert(SDL_PushEvent(&finger));
    });
    assert(next_event(handle) == 9 && hl_window_touch_id(handle) == 1);
    assert(hl_window_touch(handle, 0) == hl_window_dimension(handle, 0) * 0.5);
    assert(hl_window_touch(handle, 1) == hl_window_dimension(handle, 1) * 0.25);
    assert(next_event(handle) == 9 && hl_window_touch_id(handle) == 2);
    assert(next_event(handle) == 12 && hl_window_touch_id(handle) == 2);
    assert(next_event(handle) == 11 && hl_window_touch_id(handle) == 1);
    assert(hl_window_text_input(handle, true));
    assert(hl_window_text_input_area(handle, 12, 20, 120, 32, 4));
    dispatch_sync(dispatch_get_main_queue(), ^{
        UIView *view = console.windowScene.keyWindow.rootViewController.view;
        UITextField *field = nil;
        for (UIView *child in view.subviews) {
            if ([child isKindOfClass:UITextField.class]) field = (UITextField *)child;
        }
        assert(field.isFirstResponder);
        [field setMarkedText:@"にほん" selectedRange:NSMakeRange(1, 2)];
        [field insertText:@"日本"];
    });
    assert(next_event(handle) == 8 && !strcmp(hl_window_text(handle), "にほん"));
    assert(hl_window_edit_start(handle) == 1 && hl_window_edit_length(handle) == 2);
    int kind;
    do {
        kind = next_event(handle);
    } while (kind == 5 || kind == 6);
    assert(kind == 7 && !strcmp(hl_window_text(handle), "日本"));
    assert(next_event(handle) == 8 && !*hl_window_text(handle));
    assert(hl_window_text_input(handle, false));
    dispatch_sync(dispatch_get_main_queue(), ^{
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        [center postNotificationName:UIApplicationWillResignActiveNotification object:UIApplication.sharedApplication];
        [center postNotificationName:UIApplicationDidBecomeActiveNotification object:UIApplication.sharedApplication];
    });
    assert(next_event(handle) == 13 && hl_window_suspended(handle));
    assert(next_event(handle) == 14 && !hl_window_suspended(handle));
    assert(layer == (__bridge CAMetalLayer *)hl_window_metal_layer(handle));
    hl_window_drop(handle);
    dispatch_sync(dispatch_get_main_queue(), ^{
        assert(console.isKeyWindow);
    });
}

@implementation WindowTest
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController = [UIViewController new];
    [self.window makeKeyAndVisible];
}

- (void)sceneDidBecomeActive:(UIScene *)scene {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            for (int i = 0; i < 10; i++) cycle(self.window, i == 0);
            NSURL *folder = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory
                inDomains:NSUserDomainMask].firstObject;
            [@"reopened" writeToURL:[folder URLByAppendingPathComponent:@"status"]
                atomically:YES encoding:NSUTF8StringEncoding error:NULL];
        });
    });
}
@end

@interface TestApp : UIResponder <UIApplicationDelegate>
@end
@implementation TestApp
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(TestApp.class));
    }
}
