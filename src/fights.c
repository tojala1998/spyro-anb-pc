/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See fights.h. */
#include <stdio.h>
#include <string.h>

#include "recomp/gen/recomp_types.h"
#include "fights.h"
#include "settings.h"

#define LOADED_SECTION  0x003B9E44u     /* the one being played; its name comes first */

#define SPAWNER_AT      0x90u           /* where in its object it sits */
#define SPAWNER_TOTAL   0x24u           /* 0 is without end */
#define OBJECT_ID       0x18u
#define COUNTER_SIZE    0x54u
#define DROPBOX_SPAWNER 0x1C4u
#define DROPBOX_TOTAL   0x200u
#define ENEMY_POINT     0x9ECu          /* where it came out, which knows the spawner */
#define FROM_DEATH      0x0006E152u     /* an enemy's gems, after it falls */
#define FROM_BURST      0x000B0958u     /* and when it goes all at once */

void sub_0023B010(void);
void sub_0018F110(void);
void sub_001A3530(void);
void gen_0023B950(void);                /* a spawner hears that one of its enemies is gone */
void gen_000ED1D0(void);                /* gems burst out: how many of each kind, where, how big */

enum { SPAWNER, COUNTER, DROPBOX };

/* The game's number, and the one for Shorter and for Short. A drop box with
 * none doesn't come, and the one before it answers for its gems. */
static const struct { const char *level; int kind, id, total[FIGHTS_COUNT]; } CUTS[] = {
    /* The village under attack: four sets of soldiers, with leaders looking on. */
    { "swamp_", SPAWNER,  408, {  6, 3, 1 } },
    { "swamp_", COUNTER,  878, {  8, 5, 3 } },      /* 407's two, and 408 */
    { "swamp_", SPAWNER,  409, {  6, 3, 2 } },
    { "swamp_", COUNTER,  879, {  6, 3, 2 } },
    { "swamp_", SPAWNER,  418, {  3, 2, 2 } },
    { "swamp_", SPAWNER,  419, {  6, 2, 1 } },
    /* The first ambush. */
    { "swamp_", SPAWNER,  423, {  3, 3, 2 } },
    { "swamp_", COUNTER,  886, {  5, 5, 4 } },      /* 423 and two leaders */
    { "swamp_", SPAWNER,  424, { 12, 3, 1 } },
    { "swamp_", SPAWNER,  444, {  4, 2, 1 } },
    { "swamp_", COUNTER,  882, { 18, 9, 6 } },      /* those of 886, 424, and one for 444 */
    { "swamp_", SPAWNER,  410, {  2, 1, 1 } },
    { "swamp_", SPAWNER,  388, {  2, 1, 1 } },
    /* The bulb spiders. */
    { "swamp_", SPAWNER,  371, {  8, 4, 2 } },
    { "swamp_", COUNTER,  880, { 13, 9, 7 } },      /* 370's three, 371 and two switches */
    /* The second ambush. */
    { "swamp_", SPAWNER, 2947, {  6, 3, 2 } },
    { "swamp_", SPAWNER, 2948, {  3, 2, 1 } },
    /* The last stand before the temple. */
    { "swamp_", SPAWNER,  415, {  2, 2, 1 } },
    { "swamp_", SPAWNER,  416, {  6, 3, 2 } },
    { "swamp_", COUNTER,  883, {  9, 6, 4 } },      /* 415, 416 and a leader */

    /* Concurrent Skies, the first ambush: four waves. */
    { "elec_",  SPAWNER,  436, {  2, 1, 1 } },
    { "elec_",  SPAWNER, 2857, {  9, 4, 3 } },
    { "elec_",  SPAWNER,  437, {  4, 2, 1 } },
    { "elec_",  SPAWNER, 2858, {  9, 4, 3 } },
    { "elec_",  SPAWNER,  438, {  3, 2, 1 } },
    { "elec_",  SPAWNER, 2859, {  3, 2, 1 } },
    { "elec_",  DROPBOX, 1205, {  2, 2, 1 } },
    { "elec_",  DROPBOX, 1206, {  2, 1, 0 } },
    { "elec_",  DROPBOX, 1207, {  3, 0, 0 } },
    { "elec_",  COUNTER, 3181, {  6, 5, 4 } },      /* 438, 2859, a dreadwing and the boxes */
    { "elec_",  SPAWNER,  445, {  2, 2, 1 } },      /* the last wave */
    { "elec_",  SPAWNER,  409, {  6, 3, 2 } },
    { "elec_",  COUNTER,  882, {  9, 6, 4 } },      /* 443's one, 445 and 409 */
};
#define NCUTS (int)(sizeof CUTS / sizeof *CUTS)

static uint32_t s_self[NCUTS];          /* the object, while it is a shorter fight's */
static int s_length[NCUTS];             /* the setting it was loaded with */
static int s_paid[NCUTS];               /* how many of its enemies left their gems */

static uint32_t s_gone, s_gone_from;    /* the last enemy its spawner let go of */

static int in_level(const char *level)
{
    const uint32_t section = MEM32(LOADED_SECTION), name = section ? MEM32(section) : 0;

    return name && !_strnicmp((const char *)XBOX_PTR(name), level, strlen(level));
}

/* The number the game has just loaded, or the shorter fight's. */
static uint32_t cut(int kind, int id, uint32_t self, uint32_t loaded)
{
    const int length = g_settings.fight_length;
    int i;

    for (i = 0; i < NCUTS; i++) {
        if (CUTS[i].kind != kind || CUTS[i].id != id || !in_level(CUTS[i].level))
            continue;
        s_self[i] = 0;
        s_length[i] = FIGHTS_ORIGINAL;
        if (length == FIGHTS_ORIGINAL || loaded != (uint32_t)CUTS[i].total[FIGHTS_ORIGINAL])
            break;
        s_self[i] = self;
        s_length[i] = length;
        s_paid[i] = 0;
        /* a box that doesn't come still has to be built */
        return CUTS[i].total[length] ? CUTS[i].total[length] : loaded;
    }
    return loaded;
}

/* A loader is given one line of an object's data at a time, the ID before the
 * numbers. */
static void load(void (*loader)(void), int kind, uint32_t field)
{
    const uint32_t self = g_ecx, was = MEM32(self + field);
    const uint32_t object = kind == SPAWNER ? self - SPAWNER_AT : self;
    uint32_t now;

    loader();
    now = MEM32(self + field);
    if (now != was)
        MEM32(self + field) = cut(kind, (int)MEM32(object + OBJECT_ID), self, now);
}

void game_spawner_load(void)
{
    load(sub_0023B010, SPAWNER, SPAWNER_TOTAL);
}

void game_counter_load(void)
{
    load(sub_0018F110, COUNTER, COUNTER_SIZE);
}

void game_dropbox_load(void)
{
    load(sub_001A3530, DROPBOX, DROPBOX_TOTAL);
}

int fights_skip(const char *message, int id)
{
    int i;

    if (_stricmp(message, "FunctionOn"))
        return 0;
    for (i = 0; i < NCUTS; i++)
        if (CUTS[i].kind == DROPBOX && CUTS[i].id == id && s_self[i] && !CUTS[i].total[s_length[i]] && in_level(CUTS[i].level))
            return 1;
    return 0;
}

/* How many enemies' upgrade gems this one leaves. */
static int stands_for(uint32_t enemy, int burst)
{
    const uint32_t point = enemy ? MEM32(enemy + ENEMY_POINT) : 0;
    const uint32_t from = burst && enemy == s_gone ? s_gone_from : point ? MEM32(point) : 0;
    int i, j;

    for (i = 0; from && i < NCUTS; i++) {
        const int now = s_self[i] ? CUTS[i].total[s_length[i]] : 0;
        int whole = CUTS[i].total[FIGHTS_ORIGINAL], k;
        uint32_t spawner = s_self[i];

        if (!now || CUTS[i].kind == COUNTER || !in_level(CUTS[i].level))
            continue;
        if (CUTS[i].kind == DROPBOX) {
            spawner = MEM32(spawner + DROPBOX_SPAWNER);
            for (j = i + 1; j < NCUTS && CUTS[j].kind == DROPBOX && !CUTS[j].total[s_length[i]]; j++)
                whole += CUTS[j].total[FIGHTS_ORIGINAL];
        }
        if (spawner != from)
            continue;
        k = s_paid[i]++ % now;
        return whole * (k + 1) / now - whole * k / now;
    }
    return 1;
}

/* One that bursts leaves its gems after this, when it belongs to nobody. */
void sub_0023B950(void)
{
    s_gone = MEM32(g_esp + 4);
    s_gone_from = g_ecx;
    gen_0023B950();
}

void sub_000ED1D0(void)
{
    const uint32_t from = MEM32(g_esp), upgrades = MEM32(g_esp + 4) + 4;    /* after health */
    uint32_t enemy = 0, own;
    int times;

    if (from == FROM_DEATH)
        enemy = MEM32(g_ebp - 24);
    else if (from == FROM_BURST)
        enemy = MEM32(MEM32(g_ebp - 20) + 0xC);
    times = stands_for(enemy, from == FROM_BURST);
    own = MEM32(upgrades);
    if (times != 1)
        MEM32(upgrades) = own * times;
    gen_000ED1D0();
    if (times != 1)
        MEM32(upgrades) = own;
}
