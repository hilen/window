#include "hilen_window.h"
#include "keyboard.h"
#include <stdlib.h>
#ifdef __linux__
#include "hilen_window_linux.h"
#endif

typedef struct KeyEvent {
    SDL_Scancode code;
    int kind;
    bool advance;
    struct KeyEvent *next;
} KeyEvent;

typedef struct WindowState {
    SDL_Window *window;
    SDL_MetalView view;
    unsigned refs;
    int pending;
    SDL_Scancode key;
    unsigned controls;
    KeyEvent *head, *tail;
    bool control_released;
    float pointer_x, pointer_y;
    bool pressed, tapped;
} WindowState;

#ifdef __linux__
bool hl_window_x11(HlWindow handle, void **display, uint64_t *window) {
    WindowState *state = handle;
    SDL_PropertiesID props = SDL_GetWindowProperties(state->window);
    *display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
    *window = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    return *display && *window;
}

bool hl_window_wayland(HlWindow handle, void **display, void **surface) {
    WindowState *state = handle;
    SDL_PropertiesID props = SDL_GetWindowProperties(state->window);
    *display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
    *surface = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
    return *display && *surface;
}
#endif

const char *hl_window_error(void) {
    return SDL_GetError();
}

HlWindow hl_window_open(const char *title, int32_t width, int32_t height, bool visible) {
    if (width <= 0 || height <= 0) {
        SDL_SetError("window dimensions must be positive");
        return NULL;
    }
#ifdef __linux__
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1", SDL_HINT_DEFAULT);
#endif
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
    while (state->head) {
        KeyEvent *next = state->head->next;
        free(state->head);
        state->head = next;
    }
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

const char *hl_window_key(HlWindow handle) {
    WindowState *state = handle;
    return SDL_GetScancodeName(state->key);
}

bool hl_window_control_released(HlWindow handle) {
    WindowState *state = handle;
    return state->control_released;
}

int32_t hl_window_poll(HlWindow handle) {
    WindowState *state = handle;
    SDL_Event event;
    state->control_released = false;
    if (state->head) {
        KeyEvent *key = state->head;
        state->head = key->next;
        if (!state->head) state->tail = NULL;
        state->key = key->code;
        state->control_released = key->advance;
        int kind = key->kind;
        free(key);
        return kind;
    }
    if (state->tapped) { state->tapped = false; return 4; }
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return 3;
        int kind;
        switch (event.type) {
            case SDL_EVENT_KEY_DOWN: kind = 5; break;
            case SDL_EVENT_KEY_UP: kind = 6; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: kind = 0; break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: kind = 4; break;
            case SDL_EVENT_WINDOW_EXPOSED: kind = 1; break;
            case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: kind = 2; break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: kind = 3; break;
            default: continue;
        }
        SDL_Window *window = SDL_GetWindowFromEvent(&event);
        if (!window) continue;
        WindowState *owner = SDL_GetPointerProperty(SDL_GetWindowProperties(window), "hilen.window", NULL);
        if (!owner) continue;
        if (kind == 0) { owner->controls = 0; continue; }
        if (kind == 5 || kind == 6) {
            if (event.key.repeat) continue;
            bool advance = hl_control_released(&owner->controls, &event);
            if (owner == state) {
                state->key = event.key.scancode;
                state->control_released = advance;
                return kind;
            }
            KeyEvent *key = malloc(sizeof(*key));
            if (!key) { SDL_OutOfMemory(); return 3; }
            *key = (KeyEvent){event.key.scancode, kind, advance, NULL};
            if (owner->tail) owner->tail->next = key;
            else owner->head = key;
            owner->tail = key;
            continue;
        }
        if (kind == 4) {
            if (event.button.button != SDL_BUTTON_LEFT) continue;
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                owner->pointer_x = event.button.x;
                owner->pointer_y = event.button.y;
                owner->pressed = true;
            } else if (owner->pressed) {
                owner->pressed = false;
                float dx = event.button.x - owner->pointer_x;
                float dy = event.button.y - owner->pointer_y;
                if (dx * dx + dy * dy > 64) continue;
                if (owner == state) return 4;
                owner->tapped = true;
            }
            continue;
        }
        if (owner->pending < kind) owner->pending = kind;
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

int32_t hl_window_dimension(HlWindow handle, int32_t axis) {
    WindowState *state = handle;
    int w, h;
    bool ok = axis < 2 ? SDL_GetWindowSize(state->window, &w, &h)
                       : SDL_GetWindowSizeInPixels(state->window, &w, &h);
    if (!ok) return -1;
    return axis % 2 ? h : w;
}

double hl_window_pointer(HlWindow handle, int32_t axis) {
    WindowState *state = handle;
    return axis ? state->pointer_y : state->pointer_x;
}
