// The one window of the Win32 layer, as the Vita's platform code drives it
// (vita/platform/win32/win32_window.cpp).

#pragma once

#include <windows.h>

// The Vita's screen, the game's only resolution
#define NOLF_SCREEN_WIDTH 960
#define NOLF_SCREEN_HEIGHT 544
#define NOLF_WINDOW_TITLE "No One Lives Forever"

#ifdef __cplusplus
extern "C" {
#endif

HWND nolf_main_window(void);
void nolf_window_set_proc(WNDPROC proc);
// Call the window's procedure with a message PeekMessage returned
LRESULT nolf_window_dispatch(const MSG* msg);
// The input layer: a virtual key down or up, the pointer's position
void nolf_window_set_key(int vk, int down);
void nolf_window_set_cursor(int x, int y);

#ifdef __cplusplus
}
#endif
