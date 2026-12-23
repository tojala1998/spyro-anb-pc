/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See extras.h. */
#include <windows.h>
#include <xinput.h>
#include <stdio.h>

#include "recomp/gen/recomp_types.h"
#include "dev.h"
#include "extras.h"
#include "game_link.h"
#include "menu.h"
#include "settings.h"

#define GAME_STATE      0x003B33F4u     /* its current state; the first word is the state's number */
#define IN_GAME         7u
#define ELEMENT         0x003B60F8u     /* the breath in use */
#define HEALTH          0x003B6010u     /* and after it the most he can have */
#define SAVE_STATE      0x0039EA68u     /* 0: no autosave under way */
#define DEGREES         0.01745329f

void sub_00280D00(void);
void sub_001504F0(void);
void sub_0022D810(void);

/* The runtime's (xboxrecomp). */
void xa2_set_volume(float volume);
void sony_light(LONG rgb);
void xbox_InputPress(WORD buttons, DWORD ms);
DWORD xbox_InputSetState(DWORD port, const XINPUT_VIBRATION *vibration);
void mcpx_apu_hold(int hold);
void xbox_FrameCountersHold(int hold);

static int playing(void)
{
    const uint32_t at = MEM32(GAME_STATE);
    return at && MEM32(at) == IN_GAME;
}

volatile float g_view_angle, g_view_near, g_view_far;

/* The camera's angle, from top to bottom and in radians, is the first argument.
 * Scenes are framed for the angle they were made with, so they keep it. */
void set_perspective(void)
{
    const float angle = MEMF(g_esp + 4);

    if (MEM32(g_esp) == 0x0002EC1Bu && g_settings.field_of_view && angle > 0 && playing() && !game_in_scene()) {
        const float wide = angle + g_settings.field_of_view * DEGREES;
        MEMF(g_esp + 4) = wide < 120 * DEGREES ? wide : 120 * DEGREES;
    }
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

    if ((hold != HOLD_NONE) != was) {
        was = hold != HOLD_NONE;
        mcpx_apu_hold(was);
        xbox_FrameCountersHold(was);
        for (i = 0; was && i < XUSER_MAX_COUNT; i++)
            xbox_InputSetState(i, &still);
    }
    return hold;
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

/* The pause menu comes up the way it always does, from Start. Pressed in a scene
 * that would skip it, so it waits for the scene to end. */
void extras_spyro_update(void)
{
    if (s_pause && !game_in_scene()) {
        InterlockedExchange(&s_pause, 0);
        xbox_InputPress(XINPUT_GAMEPAD_START, 120);
    }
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
