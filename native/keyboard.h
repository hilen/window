#ifndef HILEN_KEYBOARD_H
#define HILEN_KEYBOARD_H
#include <SDL3/SDL.h>

static inline bool hl_control_released(unsigned *held, const SDL_Event *event) {
    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST) *held = 0;
    if (event->type != SDL_EVENT_KEY_DOWN && event->type != SDL_EVENT_KEY_UP) return false;
    if (event->key.repeat) return false;
    unsigned bit;
    switch (event->key.scancode) {
        case SDL_SCANCODE_LCTRL: bit = 1; break;
        case SDL_SCANCODE_RCTRL: bit = 2; break;
        default: return false;
    }
    if (event->type == SDL_EVENT_KEY_DOWN) {
        *held |= bit;
        return false;
    }
    if (!(*held & bit)) return false;
    *held &= ~bit;
    return !*held;
}
#endif
