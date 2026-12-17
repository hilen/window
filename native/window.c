#include "hilen_window.h"
#include <SDL3/SDL.h>
#include <stdlib.h>

typedef struct WindowState {
    SDL_Window *window;
    SDL_MetalView view;
    unsigned refs;
    int pending;
} WindowState;

const char *hl_window_error(void) {
    return SDL_GetError();
}

HlWindow hl_window_open(const char *title, int32_t width, int32_t height, bool visible) {
    if (width <= 0 || height <= 0) {
        SDL_SetError("window dimensions must be positive");
        return NULL;
    }
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return NULL;
    WindowState *state = calloc(1, sizeof(*state));
    if (!state) {
        SDL_OutOfMemory();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return NULL;
    }
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE;
#ifdef __APPLE__
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "cocoa") == 0) flags |= SDL_WINDOW_METAL;
#endif
    state->refs = 1;
    state->window = SDL_CreateWindow(title, width, height, flags | (visible ? 0 : SDL_WINDOW_HIDDEN));
    if (!state->window || !SDL_SetPointerProperty(SDL_GetWindowProperties(state->window), "hilen.window", state)) {
        hl_window_drop(state);
        return NULL;
    }
    if (visible) SDL_RaiseWindow(state->window);
    return state;
}

void hl_window_retain(HlWindow handle) {
    WindowState *state = handle;
    state->refs++;
}

void hl_window_drop(HlWindow handle) {
    WindowState *state = handle;
    if (--state->refs) return;
    if (state->view) SDL_Metal_DestroyView(state->view);
    if (state->window) SDL_DestroyWindow(state->window);
    free(state);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void *hl_window_metal_layer(HlWindow handle) {
    WindowState *state = handle;
    if (!state->view) state->view = SDL_Metal_CreateView(state->window);
    return state->view ? SDL_Metal_GetLayer(state->view) : NULL;
}

bool hl_window_pixels(HlWindow handle, int *width, int *height) {
    WindowState *state = handle;
    return SDL_GetWindowSizeInPixels(state->window, width, height);
}

bool hl_window_resize(HlWindow handle, int32_t width, int32_t height) {
    WindowState *state = handle;
    return SDL_SetWindowSize(state->window, width, height);
}

int32_t hl_window_poll(HlWindow handle) {
    WindowState *state = handle;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return 3;
        int kind;
        switch (event.type) {
            case SDL_EVENT_WINDOW_EXPOSED: kind = 1; break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: kind = 2; break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: kind = 3; break;
            default: continue;
        }
        SDL_Window *window = SDL_GetWindowFromEvent(&event);
        if (!window) continue;
        WindowState *owner = SDL_GetPointerProperty(SDL_GetWindowProperties(window), "hilen.window", NULL);
        if (owner && owner->pending < kind) owner->pending = kind;
    }
    int kind = state->pending;
    state->pending = 0;
    return kind;
}

#ifdef __APPLE__
#define FRAMEWORK(name) __asm__(".linker_option \"-framework\", \"" #name "\"")
FRAMEWORK(CoreMedia);
FRAMEWORK(CoreVideo);
FRAMEWORK(Cocoa);
FRAMEWORK(UniformTypeIdentifiers);
FRAMEWORK(IOKit);
FRAMEWORK(ForceFeedback);
FRAMEWORK(Carbon);
FRAMEWORK(CoreAudio);
FRAMEWORK(AudioToolbox);
FRAMEWORK(AVFoundation);
FRAMEWORK(Foundation);
FRAMEWORK(GameController);
FRAMEWORK(Metal);
FRAMEWORK(QuartzCore);
FRAMEWORK(CoreHaptics);
#endif
