#include "hilen_window.h"
#include "hilen_window_shortcuts.h"
#include "keyboard.h"
#include <stdlib.h>
#ifdef SDL_PLATFORM_IOS
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <dispatch/dispatch.h>
#include <pthread.h>

// Hilen's mobile entry runs on a worker. UIKit and SDL video belong to the main thread.
#define UI_RETURN(call) do { \
    if (!pthread_main_np()) { \
        __block __typeof__(call) value; \
        __block char *error = NULL; \
        dispatch_sync(dispatch_get_main_queue(), ^{ \
            SDL_ClearError(); \
            value = (call); \
            if (*SDL_GetError()) error = SDL_strdup(SDL_GetError()); \
        }); \
        if (error) { SDL_SetError("%s", error); SDL_free(error); } \
        return value; \
    } \
} while (0)
void hl_window_detach_keyboard(SDL_Window *window);
void *hl_window_console(void);
void hl_window_restore_console(void *handle);
bool hl_window_ios_inactive(void);
int32_t hl_window_ios_orientation(SDL_Window *window);
void *hl_window_watch_marked_text(SDL_Window *window);
void hl_window_unwatch_marked_text(void *observer);
#else
#define UI_RETURN(call) ((void)0)
#endif
#ifdef __linux__
#include "hilen_window_linux.h"
#endif

#ifndef SDL_PLATFORM_MACOS
void hl_window_route_close_shortcut(void) {}
#else
void *hl_window_create_cover_panel(const char *title, int32_t x, int32_t y, int32_t width, int32_t height);
void hl_window_show_cover_panel(void *panel);
void hl_window_close_cover_panel(void *panel);
#endif

typedef struct InputEvent {
    SDL_Scancode code;
    int kind;
    bool advance;
    int32_t start, length;
    SDL_FingerID finger;
    float x, y, pressure;
    struct InputEvent *next;
    char text[];
} InputEvent;

typedef struct Contact {
    SDL_FingerID finger;
    float x, y, start_x, start_y;
    bool tap;
    struct Contact *next;
} Contact;

typedef struct WindowState {
    SDL_Window *window;
#ifdef __linux__
    bool resize_preview;
#endif
#ifdef SDL_PLATFORM_IOS
    void *observer, *console;
    int32_t orientation;
    bool watching;
#endif
#ifdef SDL_PLATFORM_MACOS
    void *cover_panel;
#endif
    SDL_MetalView view;
    SDL_AtomicInt refs;
    Contact *contacts;
    bool suspended;
    int pending;
    SDL_Scancode key;
    unsigned controls;
    InputEvent *head, *tail, *current;
    bool control_released;
    float pointer_x, pointer_y, down_x, down_y;
    bool pressed, composing;
} WindowState;

#ifdef _WIN32
#include "hilen_window_windows.h"

bool hl_window_win32(HlWindow handle, void **instance, void **hwnd) {
    WindowState *state = handle;
    SDL_PropertiesID props = SDL_GetWindowProperties(state->window);
    *instance = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_INSTANCE_POINTER, NULL);
    *hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    return *instance && *hwnd;
}
#endif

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

bool hl_window_resize_preview(HlWindow handle, bool enabled) {
    WindowState *state = handle;
    // Only a viewport can map a smaller buffer to the full logical window.
    state->resize_preview = enabled && SDL_GetPointerProperty(SDL_GetWindowProperties(state->window),
        SDL_PROP_WINDOW_WAYLAND_VIEWPORT_POINTER, NULL);
    return state->resize_preview;
}
#endif

const char *hl_window_error(void) {
    return SDL_GetError();
}

#ifdef SDL_PLATFORM_IOS
// SDL sends UIKit lifecycle events only to watchers. PeepEvents queues without calling watchers again.
static bool SDLCALL queue_lifecycle(void *context, SDL_Event *event) {
    switch (event->type) {
        case SDL_EVENT_TERMINATING:
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
        case SDL_EVENT_DID_ENTER_BACKGROUND:
        case SDL_EVENT_DID_ENTER_FOREGROUND: {
            SDL_Event copy = {.type = event->type};
            SDL_PeepEvents(&copy, 1, SDL_ADDEVENT, 0, 0);
            break;
        }
    }
    return true;
}
#endif

static HlWindow open_window(const char *title, int32_t width, int32_t height, bool visible,
                            bool covers, int32_t x, int32_t y) {
    if (width <= 0 || height <= 0) {
        SDL_SetError("window dimensions must be positive");
        return NULL;
    }
#ifdef __linux__
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1", SDL_HINT_DEFAULT);
#endif
#ifdef SDL_PLATFORM_IOS
    SDL_SetMainReady();
    // UIApplicationMain already drives the main run loop.
    SDL_SetiOSEventPump(false);
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return NULL;
    WindowState *state = calloc(1, sizeof(*state));
    if (!state) {
        SDL_OutOfMemory();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return NULL;
    }
    SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
    flags |= covers ? SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALWAYS_ON_TOP : SDL_WINDOW_RESIZABLE;
#ifdef SDL_PLATFORM_IOS
    flags |= SDL_WINDOW_METAL | SDL_WINDOW_HIDDEN;
    if (visible) state->console = hl_window_console();
#elif defined(__APPLE__)
    if (SDL_strcmp(SDL_GetCurrentVideoDriver(), "cocoa") == 0) flags |= SDL_WINDOW_METAL;
#endif
    SDL_SetAtomicInt(&state->refs, 1);
    if (!visible) flags |= SDL_WINDOW_HIDDEN;
    if (covers) {
        SDL_PropertiesID props = SDL_CreateProperties();
        bool configured = props != 0;
#ifdef SDL_PLATFORM_MACOS
        if (configured && SDL_strcmp(SDL_GetCurrentVideoDriver(), "cocoa") == 0) {
            state->cover_panel = hl_window_create_cover_panel(title, x, y, width, height);
            configured = state->cover_panel && SDL_SetPointerProperty(
                props, SDL_PROP_WINDOW_CREATE_COCOA_WINDOW_POINTER, state->cover_panel);
            if (!state->cover_panel) SDL_SetError("no screen for cover window");
        }
#endif
        if (configured && SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title)
            && SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags)
            && SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, x)
            && SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y)
            && SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, width)
            && SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, height)) {
            state->window = SDL_CreateWindowWithProperties(props);
        }
        SDL_DestroyProperties(props);
    } else {
        state->window = SDL_CreateWindow(title, width, height, flags);
    }
    if (!state->window || !SDL_SetPointerProperty(SDL_GetWindowProperties(state->window), "hilen.window", state)) {
        hl_window_drop(state);
        return NULL;
    }
#ifdef SDL_PLATFORM_IOS
    state->watching = SDL_AddEventWatch(queue_lifecycle, state);
    if (!state->watching || !hl_window_metal_layer(state) || (visible && !SDL_ShowWindow(state->window))) {
        hl_window_drop(state);
        return NULL;
    }
    state->suspended = hl_window_ios_inactive();
    state->orientation = hl_window_ios_orientation(state->window);
#else
    if (visible) SDL_RaiseWindow(state->window);
#endif
    return state;
}

HlWindow hl_window_open(const char *title, int32_t width, int32_t height, bool visible) {
    UI_RETURN(hl_window_open(title, width, height, visible));
    return open_window(title, width, height, visible, false, 0, 0);
}

HlWindow hl_window_cover(const char *title, int32_t x, int32_t y, int32_t width, int32_t height) {
    UI_RETURN(hl_window_cover(title, x, y, width, height));
    WindowState *state = open_window(title, width, height, false, true, x, y);
    if (!state) return NULL;
#ifdef SDL_PLATFORM_MACOS
    if (state->cover_panel) hl_window_show_cover_panel(state->cover_panel);
#endif
    if (!SDL_ShowWindow(state->window)) {
        char *error = SDL_strdup(SDL_GetError());
        hl_window_drop(state);
        if (error) {
            SDL_SetError("%s", error);
            SDL_free(error);
        }
        return NULL;
    }
    return state;
}

void hl_window_retain(HlWindow handle) {
    WindowState *state = handle;
    SDL_AtomicIncRef(&state->refs);
}

void hl_window_drop(HlWindow handle) {
#ifdef SDL_PLATFORM_IOS
    if (!pthread_main_np()) {
        dispatch_sync(dispatch_get_main_queue(), ^{ hl_window_drop(handle); });
        return;
    }
#endif
    WindowState *state = handle;
    if (!SDL_AtomicDecRef(&state->refs)) return;
#ifdef SDL_PLATFORM_IOS
    if (state->watching) SDL_RemoveEventWatch(queue_lifecycle, state);
    if (state->observer) hl_window_unwatch_marked_text(state->observer);
    if (state->window) {
        hl_window_detach_keyboard(state->window);
        if (SDL_TextInputActive(state->window)) SDL_StopTextInput(state->window);
        SDL_HideWindow(state->window);
    }
#endif
    if (state->view) SDL_Metal_DestroyView(state->view);
    if (state->window) SDL_DestroyWindow(state->window);
#ifdef SDL_PLATFORM_MACOS
    if (state->cover_panel) hl_window_close_cover_panel(state->cover_panel);
#endif
#ifdef SDL_PLATFORM_IOS
    if (state->console) hl_window_restore_console(state->console);
#endif
    while (state->contacts) {
        Contact *next = state->contacts->next;
        free(state->contacts);
        state->contacts = next;
    }
    while (state->head) {
        InputEvent *next = state->head->next;
        free(state->head);
        state->head = next;
    }
    free(state->current);
    free(state);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void *hl_window_metal_layer(HlWindow handle) {
    UI_RETURN(hl_window_metal_layer(handle));
    WindowState *state = handle;
    if (!state->view) state->view = SDL_Metal_CreateView(state->window);
    return state->view ? SDL_Metal_GetLayer(state->view) : NULL;
}

bool hl_window_pixels(HlWindow handle, int *width, int *height) {
    UI_RETURN(hl_window_pixels(handle, width, height));
    WindowState *state = handle;
#ifdef __linux__
    if (state->resize_preview) return SDL_GetWindowSize(state->window, width, height);
#endif
    return SDL_GetWindowSizeInPixels(state->window, width, height);
}

bool hl_window_resize(HlWindow handle, int32_t width, int32_t height) {
#ifdef SDL_PLATFORM_IOS
    return SDL_SetError("iOS controls window dimensions");
#else
    UI_RETURN(hl_window_resize(handle, width, height));
    WindowState *state = handle;
    return SDL_SetWindowSize(state->window, width, height) && SDL_SyncWindow(state->window);
#endif
}

const char *hl_window_key(HlWindow handle) {
    WindowState *state = handle;
    return SDL_GetScancodeName(state->key);
}

bool hl_window_control_released(HlWindow handle) {
    WindowState *state = handle;
    return state->control_released;
}

bool hl_window_text_input(HlWindow handle, bool enabled) {
    UI_RETURN(hl_window_text_input(handle, enabled));
    WindowState *state = handle;
    if (enabled) {
        if (!SDL_StartTextInput(state->window)) return false;
#ifdef SDL_PLATFORM_IOS
        if (!state->observer) state->observer = hl_window_watch_marked_text(state->window);
#endif
        return true;
    }
    if (!SDL_StopTextInput(state->window)) return false;
#ifdef SDL_PLATFORM_IOS
    if (state->observer) hl_window_unwatch_marked_text(state->observer);
    state->observer = NULL;
#endif
    state->composing = false;
    return true;
}

bool hl_window_text_input_area(HlWindow handle, int32_t x, int32_t y, int32_t width, int32_t height, int32_t cursor) {
    UI_RETURN(hl_window_text_input_area(handle, x, y, width, height, cursor));
    WindowState *state = handle;
    SDL_Rect rect = {x, y, width, height};
    return SDL_SetTextInputArea(state->window, &rect, cursor);
}

const char *hl_window_text(HlWindow handle) {
    WindowState *state = handle;
    return state->current ? state->current->text : "";
}

int32_t hl_window_edit_start(HlWindow handle) {
    WindowState *state = handle;
    return state->current ? state->current->start : -1;
}

int32_t hl_window_edit_length(HlWindow handle) {
    WindowState *state = handle;
    return state->current ? state->current->length : -1;
}

enum {
    TOUCH_DOWN = 9, TOUCH_MOVE, TOUCH_UP, TOUCH_CANCEL, SUSPENDED, RESUMED
};

static InputEvent *queue_input(WindowState *state, int kind, const char *text) {
    size_t bytes = SDL_strlen(text) + 1;
    InputEvent *input = calloc(1, sizeof(*input) + bytes);
    if (!input) {
        SDL_OutOfMemory();
        return NULL;
    }
    input->kind = kind;
    input->start = input->length = -1;
    SDL_memcpy(input->text, text, bytes);
    if (state->tail) state->tail->next = input;
    else state->head = input;
    state->tail = input;
    return input;
}

static bool cancel_contacts(WindowState *state) {
    while (state->contacts) {
        Contact *contact = state->contacts;
        InputEvent *input = queue_input(state, TOUCH_CANCEL, "");
        if (!input) return false;
        input->finger = contact->finger;
        input->x = contact->x;
        input->y = contact->y;
        state->contacts = contact->next;
        free(contact);
    }
    return true;
}

static bool touch(WindowState *state, int kind, const SDL_TouchFingerEvent *event) {
    if (state->suspended || event->touchID == SDL_MOUSE_TOUCHID) return true;
    Contact **link = &state->contacts;
    while (*link && (*link)->finger != event->fingerID) link = &(*link)->next;
    Contact *contact = *link;
    int w, h;
    if (!SDL_GetWindowSize(state->window, &w, &h)) return false;
    float x = w * event->x, y = h * event->y;
    if (kind == TOUCH_DOWN) {
        if (contact) return true;
        contact = calloc(1, sizeof(*contact));
        if (!contact) return SDL_OutOfMemory();
        contact->finger = event->fingerID;
        contact->start_x = x;
        contact->start_y = y;
        contact->tap = !state->contacts;
        if (state->contacts) state->contacts->tap = false;
        *link = contact;
    }
    if (!contact) return true;
    InputEvent *input = queue_input(state, kind, "");
    if (!input) return false;
    input->finger = contact->finger;
    input->x = contact->x = x;
    input->y = contact->y = y;
    input->pressure = event->pressure;
    float dx = x - contact->start_x, dy = y - contact->start_y;
    if (dx * dx + dy * dy > 64) contact->tap = false;
    if (kind == TOUCH_UP && contact->tap) {
        InputEvent *tap = queue_input(state, 4, "");
        if (!tap) return false;
        tap->x = contact->start_x;
        tap->y = contact->start_y;
    }
    if (kind == TOUCH_UP || kind == TOUCH_CANCEL) {
        *link = contact->next;
        free(contact);
    }
    return true;
}

static bool lifecycle(WindowState *state, bool suspended) {
    if (state->suspended == suspended) return true;
    state->suspended = suspended;
    if (suspended) {
        state->controls = 0;
        state->pressed = false;
        if (!cancel_contacts(state)) return false;
        if (state->composing && !queue_input(state, 8, "")) return false;
        state->composing = false;
    }
    return queue_input(state, suspended ? SUSPENDED : RESUMED, "") != NULL;
}

static int take_input(WindowState *state) {
    InputEvent *input = state->head;
    state->head = input->next;
    if (!state->head) state->tail = NULL;
    state->current = input;
    state->key = input->code;
    state->control_released = input->advance;
    if (input->kind == 4) {
        state->pointer_x = input->x;
        state->pointer_y = input->y;
    }
    return input->kind;
}

int32_t hl_window_poll(HlWindow handle) {
    UI_RETURN(hl_window_poll(handle));
    WindowState *state = handle;
    SDL_Event event;
    free(state->current);
    state->current = NULL;
    state->control_released = false;
    state->key = SDL_SCANCODE_UNKNOWN;
    if (state->head) return take_input(state);
#ifdef SDL_PLATFORM_IOS
    int32_t orientation = hl_window_ios_orientation(state->window);
    if (state->orientation != orientation) {
        state->orientation = orientation;
        if (state->pending < 2) state->pending = 2;
    }
#endif
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return 3;
        int kind;
        switch (event.type) {
            case SDL_EVENT_TERMINATING: return 3;
            case SDL_EVENT_WILL_ENTER_BACKGROUND:
            case SDL_EVENT_DID_ENTER_BACKGROUND:
            case SDL_EVENT_DID_ENTER_FOREGROUND:
                if (!lifecycle(state, event.type != SDL_EVENT_DID_ENTER_FOREGROUND)) return 3;
                if (state->head) return take_input(state);
                continue;
            case SDL_EVENT_FINGER_DOWN: kind = TOUCH_DOWN; break;
            case SDL_EVENT_FINGER_MOTION: kind = TOUCH_MOVE; break;
            case SDL_EVENT_FINGER_UP: kind = TOUCH_UP; break;
            case SDL_EVENT_FINGER_CANCELED: kind = TOUCH_CANCEL; break;
            case SDL_EVENT_KEY_DOWN: kind = 5; break;
            case SDL_EVENT_KEY_UP: kind = 6; break;
            case SDL_EVENT_TEXT_INPUT: kind = 7; break;
            case SDL_EVENT_TEXT_EDITING: kind = 8; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: kind = 0; break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: kind = 4; break;
            case SDL_EVENT_WINDOW_EXPOSED: kind = 1; break;
            case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
            case SDL_EVENT_WINDOW_METAL_VIEW_RESIZED:
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: kind = 2; break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: kind = 3; break;
            default: continue;
        }
        SDL_Window *window = SDL_GetWindowFromEvent(&event);
        if (!window) continue;
        WindowState *owner = SDL_GetPointerProperty(SDL_GetWindowProperties(window), "hilen.window", NULL);
        if (!owner) continue;
        const char *text = "";
        if (kind >= TOUCH_DOWN) {
            if (!touch(owner, kind, &event.tfinger)) return 3;
            if (owner == state && state->head) return take_input(state);
            continue;
        }
        if (kind == 0) {
            if (!cancel_contacts(owner)) return 3;
            owner->controls = 0;
            owner->pressed = false;
            if (!owner->composing) {
                if (owner == state && state->head) return take_input(state);
                continue;
            }
            owner->composing = false;
            kind = 8;
        } else if (kind == 7 || kind == 8) {
            if (!SDL_TextInputActive(window)) continue;
            text = kind == 7 ? event.text.text : event.edit.text;
            if (!text) text = "";
            owner->composing = kind == 8 && *text;
        } else if (kind == 5 || kind == 6) {
            if (event.key.repeat) continue;
        } else if (kind == 4) {
            if (event.button.which == SDL_TOUCH_MOUSEID || event.button.button != SDL_BUTTON_LEFT) continue;
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                owner->down_x = event.button.x;
                owner->down_y = event.button.y;
                owner->pressed = true;
                continue;
            }
            if (!owner->pressed) continue;
            owner->pressed = false;
            float dx = event.button.x - owner->down_x;
            float dy = event.button.y - owner->down_y;
            if (dx * dx + dy * dy > 64) continue;
        }
        if (kind >= 4) {
            InputEvent *input = queue_input(owner, kind, text);
            if (!input) return 3;
            if (event.type == SDL_EVENT_TEXT_EDITING) {
                input->start = event.edit.start;
                input->length = event.edit.length;
            } else if (kind == 5 || kind == 6) {
                input->code = event.key.scancode;
                input->advance = hl_control_released(&owner->controls, &event);
            } else if (kind == 4) {
                input->x = owner->down_x;
                input->y = owner->down_y;
            }
            if (owner == state) return take_input(state);
            continue;
        }
        if (owner->pending < kind) owner->pending = kind;
    }
    int kind = state->pending;
    state->pending = 0;
    return kind;
}

#ifdef __APPLE__
#include <TargetConditionals.h>
#define FRAMEWORK(name) __asm__(".linker_option \"-framework\", \"" #name "\"")
FRAMEWORK(CoreMedia);
FRAMEWORK(CoreVideo);
#if TARGET_OS_IOS
FRAMEWORK(UIKit);
FRAMEWORK(CoreGraphics);
FRAMEWORK(CoreMotion);
FRAMEWORK(OpenGLES);
#else
FRAMEWORK(Cocoa);
FRAMEWORK(IOKit);
FRAMEWORK(ForceFeedback);
FRAMEWORK(Carbon);
#endif
FRAMEWORK(UniformTypeIdentifiers);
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
    UI_RETURN(hl_window_dimension(handle, axis));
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


bool hl_window_suspended(HlWindow handle) {
    UI_RETURN(hl_window_suspended(handle));
    WindowState *state = handle;
#ifdef SDL_PLATFORM_IOS
    if (hl_window_ios_inactive()) return true;
#endif
    return state->suspended;
}

double hl_window_scale(HlWindow handle) {
    UI_RETURN(hl_window_scale(handle));
    WindowState *state = handle;
    return SDL_GetWindowPixelDensity(state->window);
}

int32_t hl_window_safe_inset(HlWindow handle, int32_t edge) {
    UI_RETURN(hl_window_safe_inset(handle, edge));
    WindowState *state = handle;
    SDL_Rect area;
    int w, h;
    if (!SDL_GetWindowSafeArea(state->window, &area) || !SDL_GetWindowSize(state->window, &w, &h)) return 0;
    switch (edge) {
        case 0: return area.x;
        case 1: return area.y;
        case 2: return w - area.x - area.w;
        default: return h - area.y - area.h;
    }
}

int64_t hl_window_touch_id(HlWindow handle) {
    WindowState *state = handle;
    return state->current ? (int64_t)state->current->finger : 0;
}

double hl_window_touch(HlWindow handle, int32_t axis) {
    WindowState *state = handle;
    InputEvent *input = state->current;
    if (!input) return 0;
    return axis == 0 ? input->x : axis == 1 ? input->y : input->pressure;
}
