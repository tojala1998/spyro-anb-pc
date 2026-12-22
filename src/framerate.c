/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/*
 * Running the game faster than the Xbox did.
 *
 * The game times every frame and moves nearly everything by that time, so it
 * can simply run more often. A few things count frames instead: screen fades,
 * ropes, on-screen text and the drag on particles. At another rate than the
 * original's they are put right here, so that they take as long as at 60.
 *
 * The generated code calls these functions directly. CMakeLists.txt renames
 * the generated ones to gen_X, and the sub_X here stand in for them.
 */
#include <math.h>
#include <stdint.h>
#include <windows.h>
#include <intrin.h>

#include "recomp/gen/recomp_types.h"
#include "dev.h"
#include "extras.h"
#include "settings.h"

#define DT        0x0039F3C0u   /* seconds since the last frame */
#define TOTAL_TIME 0x003D006Cu  /* all of them together */
#define TICK      0x0039F35Cu   /* 1/60: fades step by it, and four of it are the longest frame */
#define ROPE_STEP 0x00387820u   /* 1/30, a rope's step in each update */
#define TEXT_STEP 0x0038B8E0u   /* 1/30, the text's; the animations read it too */
#define IN_STEP   0x0039F42Cu   /* 0 while loading, when the frames run free (gpu_backend.c) */
#define RAM       0x0FFFFFFFu   /* what of an address the graphics chip sees */
#define PUT       0x40u         /* its registers: where the commands end, */
#define GET       0x44u         /* and up to where they are drawn */
#define TEXT_BOX  0x003B9C04u   /* the box of scrolling text */

void gen_00026030(void);
void gen_00233FF0(void);
void gen_0022A5D0(void);
void gen_00213440(void);
void gen_00279340(void);

static float s_save_dt;         /* a save's own time, while the rest stands still */
static int s_on;                /* 0 at the original rate: nothing is touched */
static int s_tick;              /* this frame is one of the 60 a second the original would have had */

/* How long the frame about to be made will be on screen. Frames are shown on a
 * beat, the monitor's or the frame rate limit's, however unevenly the game got
 * round to making them. Going by the beat instead of by the clock is what makes
 * movement smooth. What the two differ by is carried over, so the game's time
 * never drifts from the real one. When the game can't keep up with a limit there
 * is no beat, and the clock is right. */
static float shown_for(float dt)
{
    double gpu_beat(int *monitor);      /* gpu_backend.c */
    static double owed;
    int n, monitor;
    const double step = gpu_beat(&monitor);

    if (step <= 0 || dt > 6 * step) {
        owed = 0;
        return dt;
    }
    owed += dt;
    if (!monitor && (owed < 0.5 * step || owed > 1.5 * step)) {
        dt = owed > 0.0005 ? (float)owed : 0.0005f;
        owed = 0;
        return dt;
    }
    n = (int)(owed / step + 0.5);
    if (n < 1)
        n = 1;
    owed -= n * step;
    if (owed < -3 * step)
        owed = -3 * step;
    return (float)(n * step);
}

/* An autosave's step, which waits a moment before it writes. */
void sub_00233FF0(void)
{
    const float dt = MEMF(DT);

    if (s_save_dt > 0)
        MEMF(DT) = s_save_dt;
    gen_00233FF0();
    MEMF(DT) = dt;
}

/* The game's update. The frame has just been timed. */
void sub_00026030(void)
{
    const float tick = MEMF(TICK), rope = MEMF(ROPE_STEP);
    static float s_part;
    float dt;
    int hold;

    hold = extras_hold();               /* before a jump is made, for the update it needs */
    dev_update();
    extras_update();
    s_save_dt = 0;
    if (hold) {
        /* No time passes. The game is still drawn, for a choice in the menu to show at once. */
        MEMF(TOTAL_TIME) -= MEMF(DT);
        if (hold == HOLD_ALL) {
            MEMF(DT) = 0.00001f;
            g_eax = 0;                  /* go on */
            g_esp += 4;
            return;
        }
        s_save_dt = MEMF(DT);
        MEMF(DT) = 0.0005f;
    }
    if (MEM8(IN_STEP) && !hold)
        MEMF(DT) = shown_for(MEMF(DT));
    if (g_dev_speed != 1)
        MEMF(DT) *= g_dev_speed;
    dt = MEMF(DT);
    s_on = hold || g_dev_speed != 1 || settings_frame_rate_unlocked() || !MEM8(IN_STEP);
    if (!s_on) {
        gen_00026030();
        return;
    }
    if (dt < 0.0005f)
        MEMF(DT) = dt = 0.0005f;
    s_part += 60 * dt;
    s_tick = s_part >= 1;
    s_part -= floorf(s_part);
    MEMF(TICK) = dt;
    MEMF(ROPE_STEP) = 2 * dt;
    gen_00026030();
    MEMF(TICK) = tick;
    MEMF(ROPE_STEP) = rope;
}

/* Direct3D's KickOff: hands the commands written so far to the graphics chip.
 * The Xbox had the chip flush a cache first and waited until it had. The game
 * does this hundreds of times a frame, and here each wait lasts until the
 * drawing thread gets round to answering.
 *
 * A PC's memory is always in step, so there is nothing to flush. What the wait
 * did do is keep the game from writing over commands that are yet to be drawn,
 * in the ring they are written to. So it only waits when it is a quarter of the
 * ring ahead. The first commands to a new ring, and those while a finished frame
 * is held for its time (gpu_backend.c), go the original way. */
void kick_off(void)
{
    extern volatile long g_frame_held, g_xbox_fence_strict;
    void sub_002FE4E0(void);
    static uint32_t last;                       /* where the commands ended, as written here */
    static int seen;                            /* the drawing thread has been up to there */
    const uint32_t dev = g_ecx, flags = MEM32(dev + 8), user = MEM32(dev + 0x1C20);
    const uint32_t ring = MEM32(dev + 0x24) & RAM, size = (MEM32(dev + 0x28) & RAM) - ring;
    const uint32_t end = MEM32(dev) & RAM;

    if (g_frame_held || (flags & 0x2004) || MEM32(0x00306F60) || MEM32(user + PUT) != last || end - ring >= size
        || (!seen && MEM32(user + GET) != last)) {
        sub_002FE4E0();
        last = MEM32(MEM32(dev + 0x1C20) + PUT);
        seen = 0;
        return;
    }
    seen = 1;
    g_xbox_fence_strict = 1;
    for (;;) {
        const uint32_t drawn = MEM32(user + GET) & RAM;
        if (drawn - ring >= size || (end + size - drawn) % size < size / 4)
            break;
        _mm_pause();
    }
    MEM32(user + PUT) = last = end;
    g_edx = end;
    g_ecx = user;
    g_eax = 0;
    g_esp += 4;
}

/* Direct3D's BlockOnTime: waits until the chip has got to a mark in the
 * commands. The original has the chip interrupt it, which nothing here does. */
void block_on_time(void)
{
    extern volatile long g_xbox_fence_strict;
    void sub_002FE6C0(void);
    void sub_002FE600(void);
    const uint32_t dev = MEM32(0x00307408), done = MEM32(dev + 0x30), mark = MEM32(g_esp + 4);
    int n = 0;

    if (!g_xbox_fence_strict) {
        sub_002FE6C0();
        return;
    }
    if (mark == MEM32(dev + 0x2C)) {            /* not even written yet */
        const uint32_t esi = g_esi, edi = g_edi;
        PUSH32(g_esp, 0);
        PUSH32(g_esp, 0x002FE6EFu);
        sub_002FE600();
        g_esi = esi;
        g_edi = edi;
    }
    /* marks count up: is this one further back than the last one reached? */
    while (MEM32(dev + 0x2C) - mark < MEM32(dev + 0x2C) - MEM32(done))
        if (++n < 2000)
            _mm_pause();
        else
            SwitchToThread();
    g_esp += 12;
}

/* Text that appears, waits and goes. */
void sub_0022A5D0(void)
{
    const float step = MEMF(TEXT_STEP);

    if (s_on)
        MEMF(TEXT_STEP) = 2 * MEMF(DT);
    gen_0022A5D0();
    MEMF(TEXT_STEP) = step;
}

/* Text in pages, and text that scrolls. Only its small steps are put right: a
 * larger change is a new page. */
void sub_00213440(void)
{
    const uint32_t box = MEM32(TEXT_BOX), mode = box ? MEM32(box + 0xA8) : 0;
    const float shown = box ? MEMF(box + 0xE4) : 0, scroll = box ? MEMF(box + 0xEC) : 0;
    const float frames = 60 * MEMF(DT);

    gen_00213440();
    if (!s_on || !box || MEM32(TEXT_BOX) != box || MEM32(box + 0xA8) != mode)
        return;
    if (fabsf(MEMF(box + 0xE4) - shown - 1 / 30.0f) < 1e-3f)
        MEMF(box + 0xE4) = shown + frames / 30;
    if (fabsf(scroll - MEMF(box + 0xEC) - 2.0f) < 1e-2f)
        MEMF(box + 0xEC) = scroll - 2 * frames;
}

/* One source of particles: their speed is multiplied by the drag every frame. */
void sub_00279340(void)
{
    const uint32_t drag = g_ecx + 0x110;
    const float was = MEMF(drag);

    if (!s_on || !(was > 0 && was < 1)) {
        gen_00279340();
        return;
    }
    MEMF(drag) = powf(was, 60 * MEMF(DT));
    gen_00279340();
    MEMF(drag) = was;
}

/* An enemy looking for a way round something: it tries a little further to the
 * side every frame, and starts over after 20. Between the original's frames it
 * goes on with the side it has. */
void enemy_avoid(void)
{
    void sub_0007B400(void);
    const uint32_t angle = g_ecx + 0x38C, tries = g_ecx + 0x390;
    const uint32_t was = MEM32(angle), n = MEM32(tries);

    sub_0007B400();
    if (s_on && !s_tick && MEM32(tries) == n + 1) {
        MEM32(angle) = was;
        MEM32(tries) = n;
    }
}

/* Something that spins up to its speed, by so much a frame. */
void game_spin_update(void)
{
    void sub_001A11C0(void);
    const uint32_t step = g_ecx + 0xE8;
    const float was = MEMF(step);

    if (s_on)
        MEMF(step) = was * 60 * MEMF(DT);
    sub_001A11C0();
    if (s_on)
        MEMF(step) = was;
}

/* An effect of four parts, each growing by 0.02 a frame. */
void game_grow_update(void)
{
    void sub_00135690(void);
    const uint32_t part = g_ecx + 0x94;
    float was[4];
    int i;

    for (i = 0; i < 4; i++)
        was[i] = MEMF(part + i * 0x28);
    sub_00135690();
    for (i = 0; s_on && i < 4; i++)
        if (fabsf(MEMF(part + i * 0x28) - was[i] - 0.02f) < 1e-4f)
            MEMF(part + i * 0x28) = was[i] + 0.02f * 60 * MEMF(DT);
}
