#ifndef HILEN_WINDOW_LINUX_H
#define HILEN_WINDOW_LINUX_H
#include "hilen_window.h"

bool hl_window_x11(HlWindow handle, void **display, uint64_t *window);
bool hl_window_wayland(HlWindow handle, void **display, void **surface);
bool hl_window_resize_preview(HlWindow handle, bool enabled);
#endif
