/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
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
 * the menu, the quit prompt or the performance overlay is up, draws them to the
 * window's back buffer. */
void menu_frame(ID3D11Device *dev, ID3D11RenderTargetView *back, int width, int height);

/* The menu, the quit prompt or "Paused" is up. From any thread. */
int menu_up(void);

/* What the menu asks of the renderer (gpu_backend.c). All apply at once. */
void gpu_render_size(int height, int *w, int *h);   /* what a RenderResolution draws */
void gpu_apply_resolution(void);
void gpu_apply_display(void);           /* the display mode */
int  gpu_exclusive_refused(void);       /* asked for, but Windows would not */
void gpu_apply_window(void);            /* the size and the monitor */
int  gpu_monitor_count(void);
int  gpu_monitor_size(int monitor, int *w, int *h);
double gpu_refresh_rate(void);          /* of the monitor the window is on */
double gpu_frame_rate(void);            /* frames per second aimed for; 0 is no limit */
void gpu_screenshot(void);              /* of the next frame, without the menu */
const uint32_t *gpu_buttons_sheet(void);    /* the game's button glyphs, NULL until it used them */
void gpu_quit(void);                    /* closes the game, as its window's X does */

typedef struct {
    char name[128];                     /* the graphics card */
    float vram_mb, vram_budget_mb;      /* the game's memory on it, and what Windows allows; < 0 unknown */
    int draw_w, draw_h, out_w, out_h;   /* what the game is drawn at, and the window */
} GpuInfo;
void gpu_info(GpuInfo *out);

#ifdef __cplusplus
}
#endif

#endif
