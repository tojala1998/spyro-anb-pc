/* The settings menu over the game: F1, or L3 and R3 together. See menu.cpp. */
#ifndef SPYRO_MENU_H
#define SPYRO_MENU_H

#include <windows.h>
#include <d3d11.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A message of the game's window. Returns 1 when the menu took it. */
int menu_message(HWND h, UINT m, WPARAM w, LPARAM l);

/* Once per frame, after the game's picture: reads the controller and, while
 * the menu is open, draws it to the window's back buffer. */
void menu_frame(ID3D11Device *dev, ID3D11RenderTargetView *back, int width, int height);

/* What the menu asks of the renderer (gpu_backend.c). All apply at once. */
int  gpu_scale_for(int setting);        /* RenderScale as a factor: 0 = what Auto picks */
void gpu_apply_scale(void);
void gpu_apply_fullscreen(void);
void gpu_apply_window(void);            /* the size and the monitor */
int  gpu_monitor_count(void);
int  gpu_monitor_size(int monitor, int *w, int *h);

#ifdef __cplusplus
}
#endif

#endif
