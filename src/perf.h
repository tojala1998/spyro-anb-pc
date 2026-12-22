/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* The numbers behind the FPS counter. See perf.c. */
#ifndef SPYRO_PERF_H
#define SPYRO_PERF_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PERF_HISTORY 240        /* frames in the graph */

/* One frame of the render thread, in milliseconds. */
typedef struct {
    float total;                /* since the last frame */
    float draw;                 /* turning the game's commands into Direct3D's */
    float game;                 /* waiting for the game to send them */
    float present;              /* handing the picture to Windows */
    float idle;                 /* waiting for the next 60th of a second */
    float gpu;                  /* the graphics card's, a few frames late; < 0 unknown */
    uint32_t draws, tris, uploads, upload_bytes, shaders;
} PerfFrame;

/* A value that is not known is negative. */
typedef struct {
    double fps, low_fps;        /* over half a second; the slowest 1% of ten seconds */
    PerfFrame mean;             /* over half a second; shaders is a count over ten seconds */
    float worst_ms;             /* over ten seconds */
    double upload_mb_s;
    float cpu_pct, cpu_game_pct, ram_game_mb, ram_used_mb, ram_total_mb;
    float gpu_pct, gpu_temp_c, gpu_power_w, gpu_clock_mhz;
} PerfStats;

/* What to measure: 0 nothing, 1 frames, 2 the PC as well. */
void perf_level(int level);
void perf_frame(const PerfFrame *f);
void perf_read(PerfStats *out);
/* The last frames' times, oldest first; returns how many. */
int  perf_history(float *ms, int n);

#ifdef __cplusplus
}
#endif

#endif
