#ifndef HILEN_WINDOW_H
#define HILEN_WINDOW_H
#include <stdint.h>
#include <stdbool.h>

typedef void *HlWindow;
HlWindow hl_window_open(const char *title, int32_t width, int32_t height, bool visible);
const char *hl_window_error(void);
void hl_window_retain(HlWindow handle);
void hl_window_drop(HlWindow handle);
const char *hl_window_key(HlWindow handle);
bool hl_window_control_released(HlWindow handle);
int32_t hl_window_poll(HlWindow handle);
bool hl_window_resize(HlWindow handle, int32_t width, int32_t height);
int32_t hl_window_dimension(HlWindow handle, int32_t axis);
double hl_window_pointer(HlWindow handle, int32_t axis);
bool hl_window_pixels(HlWindow handle, int *width, int *height);
void *hl_window_metal_layer(HlWindow handle);
#endif
