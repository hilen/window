#include "hilen_window.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(!hl_window_open("invalid", 0, 100, false));
    HlWindow first = hl_window_open("one", 320, 240, false);
    HlWindow second = hl_window_open("two", 480, 320, false);
    if (!first || !second) {
        fprintf(stderr, "%s\n", hl_window_error());
        return 1;
    }
    hl_window_retain(first);
    hl_window_drop(first);
    hl_window_poll(first);
    hl_window_poll(second);
    assert(hl_window_resize(second, 640, 360));
    assert(hl_window_poll(first) == 0);
    assert(hl_window_poll(second) == 2);
    int w, h;
    assert(hl_window_pixels(second, &w, &h) && w == 640 && h == 360);
    SDL_Event key = {.type = SDL_EVENT_KEY_DOWN};
    SDL_Window **pair = SDL_GetWindows(NULL);
    for (int i = 0; pair[i]; i++) {
        if (SDL_strcmp(SDL_GetWindowTitle(pair[i]), "two") == 0) key.key.windowID = SDL_GetWindowID(pair[i]);
    }
    SDL_free(pair);
    key.key.scancode = SDL_SCANCODE_LCTRL;
    assert(SDL_PushEvent(&key));
    key.key.repeat = true;
    assert(SDL_PushEvent(&key));
    key.key.repeat = false;
    key.type = SDL_EVENT_KEY_UP;
    assert(SDL_PushEvent(&key));
    assert(hl_window_poll(first) == 0);
    assert(hl_window_poll(second) == 5 && !hl_window_control_released(second));
    assert(SDL_strcmp(hl_window_key(second), "Left Ctrl") == 0);
    assert(hl_window_poll(second) == 6 && hl_window_control_released(second));
    assert(hl_window_poll(second) == 0 && !hl_window_control_released(second));
    hl_window_drop(second);
    SDL_Window **windows = SDL_GetWindows(NULL);
    assert(windows && windows[0]);
    SDL_Event tap = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN};
    tap.button.windowID = SDL_GetWindowID(windows[0]);
    SDL_Event scale = {.type = SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED};
    scale.window.windowID = tap.button.windowID;
    assert(SDL_PushEvent(&scale));
    assert(hl_window_poll(first) == 2);
    SDL_free(windows);
    tap.button.button = SDL_BUTTON_LEFT;
    tap.button.x = 34;
    tap.button.y = 56;
    assert(SDL_PushEvent(&tap));
    tap.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(SDL_PushEvent(&tap));
    assert(hl_window_poll(first) == 4);
    assert(hl_window_pointer(first, 0) == 34 && hl_window_pointer(first, 1) == 56);
    assert(hl_window_dimension(first, 0) == 320);
    hl_window_poll(first);
    SDL_Event quit = {.type = SDL_EVENT_QUIT};
    assert(SDL_PushEvent(&quit));
    assert(hl_window_poll(first) == 3);
    hl_window_drop(first);
    puts("window resize, event routing and close passed");
}
