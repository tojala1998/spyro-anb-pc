/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See extras.h. */
#include <windows.h>
#include <xinput.h>
#include <math.h>
#include <stdio.h>

#include "recomp/gen/recomp_types.h"
#include "dev.h"
#include "extras.h"
#include "game_link.h"
#include "save_settings.h"
#include "menu.h"
#include "settings.h"

#define GAME_STATE      0x003B33F4u     /* its current state; the first word is the state's number */
#define IN_GAME         7u
#define ELEMENT         0x003B60F8u     /* the breath in use */
#define HEALTH          0x003B6010u     /* and after it the most he can have */
#define SAVE_STATE      0x0039EA68u     /* 0: no autosave under way */
#define DEGREES         0.01745329f
#define VIEW            0x0039F6A8u     /* -> the camera's numbers */
#define VIEW_ASPECT     0x60u
#define VIEW_CANVAS     0x64u           /* x, y, width and height of what 2D drawing covers */
#define VIEW_CHANGES    0x003C8088u

void sub_00280D00(void);
void gen_00280DA0(void);
void gen_00297FE0(void);
void gen_002E1E91(void);
void sub_001504F0(void);
void sub_0022D810(void);

/* The runtime's (xboxrecomp). */
void xa2_set_volume(float volume);
void sony_light(LONG rgb);
void sony_map_plain(int on);
void xbox_InputPress(WORD buttons, DWORD ms);
DWORD xbox_InputSetState(DWORD port, const XINPUT_VIBRATION *vibration);
void mcpx_apu_hold(int hold);
void xbox_FrameCountersHold(int hold);
void xbox_SystemTimeHold(int hold);
void xbox_SystemTimeFor(uint32_t caller, PLARGE_INTEGER time);

static int playing(void)
{
    const uint32_t at = MEM32(GAME_STATE);
    return at && MEM32(at) == IN_GAME;
}

volatile float g_view_angle, g_view_near, g_view_far;
volatile float g_picture_shape;

/* ---- any shape of screen ------------------------------------------------- */
/* In widescreen the game puts what is flat, from the health to the menus, on a
 * canvas of 856 x 512 around the 640 x 512 of 4:3. A wider picture gets a wider
 * canvas and a taller one a taller, so everything stays where it was in the
 * middle 16:9, in the shape it had. */
static const float CANVAS[4] = { -108, 0, 856, 512 };

static int same(uint32_t at, const float *r)
{
    return MEMF(at) == r[0] && MEMF(at + 4) == r[1] && MEMF(at + 8) == r[2] && MEMF(at + 12) == r[3];
}

static void fit_canvas(void)
{
    static float last[4];
    const uint32_t view = MEM32(VIEW), at = view + VIEW_CANVAS;
    const float shape = g_picture_shape;
    float r[4];
    int i;

    if (!view || shape <= 0)
        return;
    memcpy(r, CANVAS, sizeof r);
    if (shape > WIDE) {
        r[2] = CANVAS[2] * shape / WIDE;
        r[0] = 320 - r[2] / 2;
    } else if (shape < WIDE) {
        r[3] = CANVAS[3] * WIDE / shape;
        r[1] = 256 - r[3] / 2;
    }
    if (same(at, CANVAS) || same(at, last)) {       /* not one made for something else */
        for (i = 0; i < 4; i++)
            MEMF(at + i * 4) = r[i];
        memcpy(last, r, sizeof last);
    }
    MEMF(view + VIEW_ASPECT) = shape;
    MEM32(VIEW_CHANGES)++;
}

/* From here on the game draws flat things. */
void sub_00280DA0(void)
{
    gen_00280DA0();
    fit_canvas();
}

/* A corner of something flat: x, y, z. The fades to black and the shade behind
 * menus go to the edges of 16:9 by number; they have to reach those of the screen. */
void sub_00297FE0(void)
{
    const uint32_t from = MEM32(g_esp), view = MEM32(VIEW);

    if (g_picture_shape > 0 && view
        && ((from >= 0x00027B50u && from < 0x00027C30u) || (from >= 0x002285B0u && from < 0x002289C0u)
            || (from >= 0x00269040u && from < 0x002691C0u))) {
        const uint32_t at = view + VIEW_CANVAS;
        const float x = MEMF(g_esp + 4), y = MEMF(g_esp + 8);
        if (x == CANVAS[0])
            MEMF(g_esp + 4) = MEMF(at);
        else if (x == CANVAS[0] + CANVAS[2])
            MEMF(g_esp + 4) = MEMF(at) + MEMF(at + 8);
        if (y == 0)
            MEMF(g_esp + 8) = MEMF(at + 4);
        else if (y == CANVAS[3])
            MEMF(g_esp + 8) = MEMF(at + 4) + MEMF(at + 12);
    }
    /* The picture behind the pause menu covers the screen, whatever that cuts off. */
    if (g_picture_shape > 0 && from >= 0x002339A0u && from < 0x00233CC0u) {
        const float k = g_picture_shape > WIDE ? g_picture_shape / WIDE : WIDE / g_picture_shape;
        MEMF(g_esp + 4) = 320 + (MEMF(g_esp + 4) - 320) * k;
        MEMF(g_esp + 8) = 256 + (MEMF(g_esp + 8) - 256) * k;
    }
    gen_00297FE0();
}

/* The camera's angle, from top to bottom and in radians, is the first argument
 * (0: as it was). Scenes are framed for the angle they were made with, so they
 * keep it. A screen taller than 16:9 shows more above and below, not less at the
 * sides. */
void set_perspective(void)
{
    const float angle = MEMF(g_esp + 4);

    if (MEM32(g_esp) == 0x0002EC1Bu && g_settings.field_of_view && angle > 0 && playing() && !game_in_scene()) {
        const float wide = angle + g_settings.field_of_view * DEGREES;
        MEMF(g_esp + 4) = wide < 120 * DEGREES ? wide : 120 * DEGREES;
    }
    if (angle > 0 && g_picture_shape > 0 && g_picture_shape < WIDE)
        MEMF(g_esp + 4) = 2 * atanf(tanf(MEMF(g_esp + 4) / 2) * WIDE / g_picture_shape);
    fit_canvas();
    if (MEM32(g_esp) == 0x0002EC1Bu) {
        g_view_angle = MEMF(g_esp + 4);
        g_view_near = MEMF(g_esp + 8);
        g_view_far = MEMF(g_esp + 12);
    }
    sub_00280D00();
}

/* Health, magic and the element, in the corner of the screen. */
void game_hud_draw(void)
{
    if (g_settings.hide_hud) {
        g_esp += 4;
        return;
    }
    sub_0022D810();
}

/* The hit's strength is the first argument. */
void take_damage(void)
{
    static const float times[DAMAGE_COUNT] = { 1, 0.25f, 0.5f, 1.5f, 2 };
    const float hit = MEMF(g_esp + 4);

    if (hit > 0)
        MEMF(g_esp + 4) = hit * times[g_settings.damage];
    sub_001504F0();
}

/* ---- behind the menu ----------------------------------------------------- */
/* The Developer tab's jumps need the game to run, and so does a save. */
int extras_hold(void)
{
    static const XINPUT_VIBRATION still;
    static int was;
    const int hold = !menu_up() || dev_busy() ? HOLD_NONE : MEM32(SAVE_STATE) ? HOLD_SAVING : HOLD_ALL;
    DWORD i;

    save_settings_watch();
    sony_map_plain(menu_up() || !game_in_play());       /* a remapped button is for playing */
    if ((hold != HOLD_NONE) != was) {
        was = hold != HOLD_NONE;
        mcpx_apu_hold(was);
        xbox_FrameCountersHold(was);
        xbox_SystemTimeHold(was);
        for (i = 0; was && i < XUSER_MAX_COUNT; i++)
            xbox_InputSetState(i, &still);
    }
    return hold;
}

/* QueryPerformanceCounter(at). A movie sets its pictures against its sound by this
 * one, and its sound comes from DirectSound, whose clock stands still while the
 * game is held (main.c). So the movie gets that same clock, at the rate of the
 * console's counter: left to run on, it put every picture and packet after a pause
 * out by as long as the pause had been. */
#define MOVIES_FROM     0x00334460u
#define MOVIES_TO       0x0035C1E4u
#define DIRECTSOUND     0x00315DC0u

void sub_002E1E91(void)
{
    static LONGLONG start;
    const uint32_t from = MEM32(g_esp), at = MEM32(g_esp + 4);
    LARGE_INTEGER now;
    uint64_t count;

    if (from < MOVIES_FROM || from >= MOVIES_TO) {
        gen_002E1E91();
        return;
    }
    xbox_SystemTimeFor(DIRECTSOUND, &now);
    if (!start)
        start = now.QuadPart - 1;
    count = (uint64_t)(now.QuadPart - start) * 220 / 3;     /* 100 ns to 733.3 MHz */
    MEM32(at) = (uint32_t)count;
    MEM32(at + 4) = (uint32_t)(count >> 32);
    g_eax = 1;
    g_esp += 8;
}

/* ---- in another window --------------------------------------------------- */
static volatile LONG s_away, s_pause;

void extras_apply_away(void)
{
    xa2_set_volume(s_away && g_settings.when_away != AWAY_PLAY ? 0.0f : 1.0f);
}

void extras_away(int away)
{
    InterlockedExchange(&s_away, away);
    InterlockedExchange(&s_pause, away && g_settings.when_away == AWAY_PAUSE);
    extras_apply_away();
}

int extras_pause_due(void)
{
    return InterlockedExchange(&s_pause, 0) != 0;
}

/* The pause menu comes up the way it always does, from Start. A scene asks for
 * itself (game_link.c). */
void extras_spyro_update(void)
{
    if (s_pause && !game_scene_on() && extras_pause_due())
        xbox_InputPress(XINPUT_GAMEPAD_START, 120);
}

/* ---- the light bar ------------------------------------------------------- */
void extras_update(void)
{
    static const LONG colour[] = { 0xFF2800, 0xFFC000, 0x0060FF, 0x18FF10 };   /* fire, electricity, ice, earth */
    static int was;
    LONG light = 0x6010FF;              /* Spyro's own purple, outside the levels */

    if (!g_settings.light_bar) {
        if (was)
            sony_light(0x000040);       /* what a controller has by itself */
        was = 0;
        return;
    }
    was = 1;
    if (playing()) {
        const uint32_t element = MEM32(ELEMENT);
        if (element < 4)
            light = colour[element];
        if (MEMF(HEALTH) < MEMF(HEALTH + 4) * 0.25f && GetTickCount() / 350 % 2)
            light = 0x300000;
    }
    sony_light(light);
}
