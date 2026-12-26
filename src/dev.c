/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/*
 * The Developer tab: see dev.h.
 *
 * Going to a level does what the game's own level select did, which is still
 * in it but never shown: progress goes back to a new game's, the story so far
 * is marked as seen, and the level is asked for. The player's progress is put
 * aside first, and the game is made to forget the save slot, so that nothing
 * written on the way can touch the save.
 */
#include <windows.h>
#include <xinput.h>
#include <stdio.h>
#include <string.h>

#include "recomp/gen/recomp_types.h"
#include "dev.h"
#include "game_link.h"

#define PROGRESS        0x003B5FA0u     /* all that a save holds */
#define PROGRESS_SIZE   0x1B0u
#define OPTIONS         0x40u           /* in it, the game's options */
#define OPTIONS_SIZE    0x20u
#define SAVED_NAME      0x003B6130u     /* in it: the section to start from */
#define STATS           0x003B6010u     /* and health, magic, attacks and moves */
#define STORY           0x003B610Au     /* and 32 flags */
#define SAVE_SLOT       0x003BA910u     /* 0: nothing is saved */
#define SAVE_STATE      0x0039EA68u     /* 0: no autosave under way */
#define GAME_STATE      0x003B33F4u
#define LEVELS          0x003B3744u     /* who loads them */
#define SKIP_OPENING    0x003B374Cu
#define PLAYTHROUGH     0x003B9E30u
#define INVINCIBLE      0x003B37CCu
#define ENDLESS_MAGIC   0x003B37CDu
#define SPYRO           0x003B3454u
#define PAUSED          0x003B37ADu
#define RET             0x00026030u

void xbox_InputPress(WORD buttons, DWORD ms);           /* the runtime's */
void sub_0002F160(void);                /* a section by its name */
void sub_0002F6D0(void);                /* go to it */
void sub_0014B090(void);                /* progress back to a new game's */
void sub_0014AAF0(void);                /* every move, breath and fury */

static const struct { const char *prefix, *name; int sections; } LEVELS_[] = {
    { "swamp_", "Swamp", 7 },
    { "speedway1_", "First Flight", 1 },
    { "ice_", "Dante's Freezer", 7 },
    { "earth_", "Tall Plains", 7 },
    { "fire_", "Munitions Forge", 9 },
    { "speedway2_", "Escape From Cynder", 1 },
    { "elec_", "Concurrent Skies", 6 },
    { "convex_", "Convexity", 1 },
};
#define NLEVELS (int)(sizeof LEVELS_ / sizeof *LEVELS_)

int g_dev_on[DEV_SWITCHES];
float g_dev_speed = 1;

static volatile LONG s_asked;           /* what + 1 */
static int s_level, s_section, s_session;
static int s_waited;                    /* updates, for the pause menu to close */
static int s_there, s_left;            /* the level came up; and was left for the main menu */
static const char *volatile s_said = "";
static uint8_t s_progress[PROGRESS_SIZE];
static uint32_t s_slot;

int dev_level_count(void) { return NLEVELS; }
const char *dev_level_name(int level) { return LEVELS_[level].name; }
int dev_section_count(int level) { return LEVELS_[level].sections; }
const char *dev_said(void) { return s_said; }
int dev_session(void) { return s_session; }
int dev_jumped(void) { return s_session && !s_left; }
int dev_busy(void) { return s_asked != 0; }

void dev_ask(int what, int level, int section)
{
    s_level = level;
    s_section = section;
    s_said = "";
    InterlockedExchange(&s_asked, what + 1);
}

/* One of the game's functions, with up to one argument on the stack. */
static uint32_t call(void (*fn)(void), uint32_t ecx, const uint32_t *arg)
{
    const uint32_t esp = g_esp;
    const int fp = g_fp_top;

    g_ecx = ecx;
    if (arg)
        PUSH32(g_esp, *arg);
    PUSH32(g_esp, RET);
    fn();
    g_esp = esp;
    g_fp_top = fp;
    return g_eax;
}

static int go(const char *name)
{
    const uint32_t esp = g_esp, at = (g_esp - 64) & ~3u;
    uint32_t section;

    strncpy((char *)XBOX_PTR(at), name, 32);
    g_esp = at;
    section = call(sub_0002F160, 0, &at);
    if (section)
        call(sub_0002F6D0, MEM32(LEVELS), &section);
    g_esp = esp;
    fprintf(stderr, "[dev] %s: %s\n", name, section ? "going" : "no such section");
    return section != 0;
}

static void go_to(int level, int section)
{
    const char *prefix = LEVELS_[level].prefix;
    char name[32];
    int i;

    if (!s_session) {
        memcpy(s_progress, XBOX_PTR(PROGRESS), PROGRESS_SIZE);
        s_slot = MEM32(SAVE_SLOT);
        s_session = 1;
    }
    s_there = s_left = 0;
    MEM32(SAVE_SLOT) = 0;
    MEM8(PLAYTHROUGH) = 0;
    MEM8(SKIP_OPENING) = 1;
    call(sub_0014B090, PROGRESS, NULL);
    if (level)                          /* the swamp hands them out as it goes */
        call(sub_0014AAF0, STATS, NULL);

    /* What has been seen by then: the levels' openings, but for this one's at
     * its start, and what stands open in the later sections. */
    for (i = 25; i < 32; i++)
        MEM8(STORY + i) = 1;
    if (section == 1) {
        static const char *const opening[] = { "speedway1_", "swamp_", "ice_", "earth_", "fire_", "elec_", "convex_" };
        for (i = 0; i < 7; i++)
            if (!strcmp(prefix, opening[i]))
                MEM8(STORY + 25 + i) = 0;
    }
    if (!strcmp(prefix, "ice_")) {
        MEM8(STORY + 24) = section >= 3;
        MEM8(STORY + 23) = section >= 5;
    }
    if (!strcmp(prefix, "earth_") && section > 4)
        MEM8(STORY + 10) = MEM8(STORY + 11) = MEM8(STORY + 12) = 1;
    if (!strcmp(prefix, "swamp_") && section == 7)
        MEM8(STORY + 1) = 1;

    snprintf(name, sizeof name, "%s%02d", prefix, section);
    strcpy((char *)XBOX_PTR(SAVED_NAME), name);         /* the extra checkpoints go by it */
    s_said = go(name) ? "" : "That section could not be found.";
}

/* Back to the player's own game, as it was when they left it. */
static void go_back(void)
{
    char name[32];

    if (!s_session) {
        s_said = "You are in your own game already.";
        return;
    }
    memcpy(s_progress + OPTIONS, XBOX_PTR(PROGRESS + OPTIONS), OPTIONS_SIZE);   /* what was changed there stays */
    memcpy(XBOX_PTR(PROGRESS), s_progress, PROGRESS_SIZE);
    strncpy(name, (const char *)XBOX_PTR(SAVED_NAME), sizeof name - 1);
    name[sizeof name - 1] = 0;
    if (!*name || !go(name)) {
        s_said = "There is no save to go back to. Load one from the main menu.";
        return;
    }
    MEM8(SKIP_OPENING) = 1;
    MEM32(SAVE_SLOT) = s_slot;
    s_session = s_there = s_left = 0;
}

void dev_update(void)
{
    static int was[DEV_SWITCHES];
    const uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx;
    const uint32_t at = MEM32(GAME_STATE), state = at ? MEM32(at) : 0;
    const int playing = state == 7, menus = state == 5;
    int what;

    /* Over once the player loads or saves a game, or starts one from the main menu. */
    s_left |= s_there && menus;
    s_there |= s_session && playing;
    if (s_session && playing && (MEM32(SAVE_SLOT) || s_left) && !s_asked)
        s_session = s_there = s_left = 0;
    if (g_dev_on[DEV_GOD] || was[DEV_GOD])
        MEM8(INVINCIBLE) = (uint8_t)(was[DEV_GOD] = g_dev_on[DEV_GOD]);
    if (g_dev_on[DEV_MAGIC] || was[DEV_MAGIC])
        MEM8(ENDLESS_MAGIC) = (uint8_t)(was[DEV_MAGIC] = g_dev_on[DEV_MAGIC]);
    if (g_dev_on[DEV_FURY] && playing)
        game_script("stat_fury 9999");

    if (!s_asked || MEM32(SAVE_STATE))                  /* let a save finish first */
        return;
    /* The pause menu would stay up over the new place. Start closes it. */
    if (playing && MEM8(PAUSED) && (s_asked == DEV_GO + 1 || s_asked == DEV_BACK + 1 || s_asked == DEV_RESPAWN + 1)) {
        if (!s_waited)
            xbox_InputPress(XINPUT_GAMEPAD_START, 120);
        if (++s_waited < 240)
            return;
    }
    s_waited = 0;
    what = (int)InterlockedExchange(&s_asked, 0) - 1;
    if (what < 0)
        return;
    if (!playing && !(menus && (what == DEV_GO || what == DEV_BACK)))
        s_said = "Not here: this needs the game to be running.";
    else if (what == DEV_GO)
        go_to(s_level, s_section);
    else if (what == DEV_BACK)
        go_back();
    else if (what == DEV_REFILL) {
        game_script("stat_health 9999;stat_magic 9999;stat_fury 9999");
        s_said = "Filled.";
    } else if (what == DEV_UNLOCK) {
        call(sub_0014AAF0, STATS, NULL);
        s_said = "Every move, breath and fury is yours.";
    } else if (what == DEV_HERE)
        s_said = game_checkpoint_here() ? "Set." : "There is no checkpoint to move yet.";
    else
        s_said = game_go_to_checkpoint() ? "" : "There is no checkpoint yet.";
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
}

/* ---- the pause menu ----------------------------------------------------- */
#define GROUP       0xC4u               /* the screen's buttons */
#define SELECTED    0x64u               /* in it: the one with the marker */
#define TEXT_SAVE   0x0038BD7Cu         /* "SaveGame", the button that says Enable Autosave */
#define TEXT_GO_ON  0x0038BDA8u         /* "Continue" */

void sub_00232F60(void);
void sub_002656D0(void);                /* a button by its name */
void sub_001EED80(void);                /* tells it something: */
enum { UI_SHOW = 2, UI_HIDE = 3, UI_DISABLE = 5 };
void sub_00265440(void);                /* moves the marker */

static void tell(uint32_t button, uint32_t what)
{
    call(sub_001EED80, button, &what);
}

/* The pause menu coming up. "Enable Autosave" picks a slot to save to, so once
 * there is one the button has nothing left to do, and it goes. It stays for a
 * game started without saving, whose only way to a slot it is. */
void game_pause_shown(void)
{
    const uint32_t group = MEM32(g_ecx + GROUP), save = TEXT_SAVE, go_on = TEXT_GO_ON, first = 0, ecx = g_ecx;
    const int hide = MEM32(SAVE_SLOT) || s_session;
    uint32_t button, eax;

    button = call(sub_002656D0, group, &go_on);
    if (button) {                       /* up against the others: before the marker is put on it */
        MEMF(button + 0x2C) = hide ? 100.0f : 60.0f;
        MEM16(button + 0x58) |= 4;
    }
    g_ecx = ecx;
    sub_00232F60();
    eax = g_eax;
    button = call(sub_002656D0, group, &save);
    if (button && hide) {
        tell(button, UI_DISABLE);
        tell(button, UI_HIDE);
        if (MEM32(group + SELECTED) == 1)
            call(sub_00265440, group, &first);
    } else if (button)
        tell(button, UI_SHOW);
    g_eax = eax;
}
