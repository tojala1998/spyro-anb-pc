/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See fights.h. */
#include <stdio.h>
#include <string.h>

#include "recomp/gen/recomp_types.h"
#include "fights.h"
#include "fight_saves.h"
#include "settings.h"

#define LOADED_SECTION  0x003B9E44u     /* the one being played; its name comes first */

#define SPAWNER_AT      0x90u           /* where in its object it sits */
#define SPAWNER_TOTAL   0x24u           /* 0 is without end */
#define SPAWNER_AT_ONCE 0x28u
#define OBJECT_ID       0x18u
#define COUNTER_SIZE    0x54u
#define DROPBOX_SPAWNER 0x1C4u
#define DROPBOX_TOTAL   0x200u
#define ENEMY_POINT     0x9ECu          /* where it came out, which knows the spawner */
#define GENERATOR_CLASS 0x50u           /* a siege tower or a gate: what its kind has in common */
#define GENERATOR_WAVE  0x7Cu           /* and the wave it is at */
#define CLASS_WAVES     0x14u           /* how many in all, how many at once, ... */
#define WAVE_SIZE       0x14u
#define CHALLENGE_SPAWNER 0xC4u         /* an elemental challenge: an enemy at each of a wave's places */
#define CHALLENGE_WAVES 0x2DCu
#define CHALLENGE_NEXT  0x360u
#define CHALLENGE_MADE  0x001A60E7u     /* where it sets its spawner up, */
#define CHALLENGE_LEFT  0x001A62EFu     /* and asks whether any of a wave are left */
#define ENEMY_KIND      0x9DCu          /* what all enemies of a kind have in common */
#define KIND_BY_LEVEL   0x1D6u          /* its health is a part of the level's, not a number of its own */
#define KIND_HEALTH     0x1D8u          /* those parts, or */
#define KIND_ARMOUR     0x1DCu
#define KIND_OWN_HEALTH 0xE8u           /* that number */
#define ENEMY_BEGINS    0x0006606Fu     /* an enemy is made ready, before it gets its health */
#define FROM_DEATH      0x0006E152u     /* an enemy's gems, after it falls */
#define FROM_BURST      0x000B0958u     /* and when it goes all at once */

void sub_0023B010(void);
void sub_0018F110(void);
void sub_001A3530(void);
void sub_00238ED0(void);
void gen_0023B950(void);                /* a spawner hears that one of its enemies is gone */
void gen_0023B180(void);                /* sets a spawner up: in all, at once, ... */
void gen_0023BE80(void);                /* how many of its enemies are left */
void gen_0003A700(void);
void gen_000ED1D0(void);                /* gems burst out: how many of each kind, where, how big */

enum { VANILLA, REDUCED, SETTINGS };

/* What a row's numbers are: how many a spawner has in all, or lets out at ONCE; how
 * many a counter waits for; how many are in a drop box. WAVE is one of all the
 * level's towers or gates, by its place in their list. SCRIPT is one that brings an
 * enemy, and is left out at 0. */
enum { SPAWNER, ONCE, COUNTER, DROPBOX, WAVE, WAVE_ONCE, SCRIPT };

/* The game's number, and the reduced one: as a rule every wave of a fight, once.
 * A spawner or a drop box with none doesn't come, and the one before it answers
 * for its gems. */
static const struct { const char *level; int kind, id, total[SETTINGS]; } CUTS[] = {
    /* The village under attack: three waves of five. */
    { "swamp_", SPAWNER,    408, {  6,  3 } },
    { "swamp_", COUNTER,    878, {  8,  5 } },      /* 407's two, and 408 */
    { "swamp_", ONCE,       409, {  3,  5 } },
    { "swamp_", SPAWNER,    409, {  6,  5 } },
    { "swamp_", COUNTER,    879, {  6,  5 } },
    { "swamp_", ONCE,       418, {  3,  5 } },
    { "swamp_", SPAWNER,    418, {  3,  5 } },
    { "swamp_", SPAWNER,    419, {  6,  0 } },
    { "swamp_", COUNTER,    881, {  2,  1 } },      /* 418 and 419 */
    /* The first ambush: three waves. */
    { "swamp_", ONCE,       424, {  3,  5 } },
    { "swamp_", SPAWNER,    424, { 12,  5 } },
    { "swamp_", SPAWNER,    444, {  4,  1 } },
    { "swamp_", COUNTER,    882, { 18, 11 } },      /* 423's three, two leaders, 424, and one for 444 */
    { "swamp_", SPAWNER,    387, {  1,  1 } },
    { "swamp_", SPAWNER,    388, {  2,  0 } },
    /* The bulb spiders. */
    { "swamp_", SPAWNER,    371, {  8,  2 } },
    { "swamp_", COUNTER,    880, { 13,  7 } },      /* 370's three, 371 and two switches */
    /* The second ambush. */
    { "swamp_", SPAWNER,   2947, {  6,  3 } },
    { "swamp_", SPAWNER,   2948, {  3,  1 } },
    /* Soldiers who come one at a time. */
    { "swamp_", SPAWNER,   1346, {  4,  2 } },

    /* Concurrent Skies, before the first ambush. */
    { "elec_",  SPAWNER,   1344, {  6,  3 } },
    /* The first ambush. Its boxes and its last wave are as they were. */
    { "elec_",  SPAWNER,    436, {  2,  1 } },
    { "elec_",  SPAWNER,   2857, {  9,  3 } },
    { "elec_",  SPAWNER,    437, {  4,  2 } },
    { "elec_",  SPAWNER,   2858, {  9,  3 } },
    { "elec_",  SPAWNER,    438, {  3,  1 } },
    { "elec_",  SPAWNER,   2859, {  3,  1 } },
    /* The gates. */
    { "elec_",  WAVE,         1, {  6,  3 } },
    { "elec_",  WAVE,         3, {  9,  3 } },
    { "elec_",  WAVE,         5, {  6,  3 } },
    { "elec_",  WAVE,         7, {  6,  3 } },
    /* The second ambush. */
    { "elec_",  SPAWNER,   2877, {  6,  3 } },
    { "elec_",  SPAWNER,   3508, {  2,  1 } },
    { "elec_",  SPAWNER,   2878, {  8,  4 } },
    { "elec_",  SPAWNER,   3509, {  4,  2 } },
    /* The third. */
    { "elec_",  SPAWNER,   3528, {  2,  1 } },
    { "elec_",  SPAWNER,   3529, {  3,  2 } },
    { "elec_",  SPAWNER,   2888, {  2,  2 } },
    { "elec_",  DROPBOX,   1872, {  3,  0 } },
    { "elec_",  COUNTER,   3210, {  3,  2 } },      /* 3529, 2888 and the box */
    /* The rest of the citadel. */
    { "elec_",  SPAWNER,   1346, {  9,  3 } },
    { "elec_",  SPAWNER,   3547, {  3,  1 } },
    /* The conduits, four and then four more: a script brings each. */
    { "elec_",  SPAWNER,    786, {  1,  1 } },
    { "elec_",  SPAWNER,    790, {  1,  0 } },
    { "elec_",  SCRIPT,    1956, {  1,  0 } },
    { "elec_",  SPAWNER,    787, {  1,  1 } },
    { "elec_",  SPAWNER,    791, {  1,  0 } },
    { "elec_",  SCRIPT,    1957, {  1,  0 } },
    { "elec_",  SPAWNER,    788, {  1,  1 } },
    { "elec_",  SPAWNER,    792, {  1,  0 } },
    { "elec_",  SCRIPT,    1958, {  1,  0 } },
    { "elec_",  SPAWNER,    789, {  1,  1 } },
    { "elec_",  SPAWNER,    793, {  1,  0 } },
    { "elec_",  SCRIPT,    1959, {  1,  0 } },
    { "elec_",  COUNTER,    880, {  8,  4 } },      /* the conduits */
    /* The yard, and the fight on top of the elevator. */
    { "elec_",  SPAWNER,    416, {  9,  3 } },
    { "elec_",  SPAWNER,    539, {  4,  2 } },
    { "elec_",  SPAWNER,   1336, {  6,  3 } },
    { "elec_",  SPAWNER,   3537, {  3,  1 } },

    /* Dante's Freezer. */
    { "ice_",   SPAWNER,   1295, { 12,  6 } },
    /* Six boxes, two after two. */
    { "ice_",   DROPBOX,   2484, {  3,  3 } },
    { "ice_",   DROPBOX,   2486, {  3,  0 } },
    { "ice_",   DROPBOX,   2489, {  3,  0 } },
    { "ice_",   DROPBOX,   2485, {  3,  3 } },
    { "ice_",   DROPBOX,   2487, {  3,  0 } },
    { "ice_",   DROPBOX,   2488, {  3,  0 } },
    /* The siege towers: three that never run out, and the one in the caves. */
    { "ice_",   WAVE_ONCE,    0, {  4,  2 } },
    { "ice_",   WAVE,         1, { 10,  3 } },
    /* The ship, the fortress and the last stand. */
    { "ice_",   SPAWNER,   3952, {  8,  4 } },
    { "ice_",   SPAWNER,   3060, {  6,  3 } },
    { "ice_",   SPAWNER,   2845, {  8,  4 } },

    /* Tall Plains, the second village. */
    { "earth_", SPAWNER,    105, {  6,  3 } },

    /* Munitions Forge: a fight of three waves, without the third. */
    { "fire_",  SPAWNER,   1347, {  2,  2 } },
    { "fire_",  SPAWNER,   1350, {  2,  0 } },
    { "fire_",  SPAWNER,   1348, {  2,  2 } },
    { "fire_",  SPAWNER,   1351, {  1,  0 } },
    { "fire_",  SPAWNER,   1352, {  1,  0 } },
    { "fire_",  SPAWNER,   1349, {  1,  1 } },
    { "fire_",  SPAWNER,   1354, {  1,  0 } },
    { "fire_",  SCRIPT,    1660, {  1,  0 } },      /* the camera that shows it */
};
#define NCUTS (int)(sizeof CUTS / sizeof *CUTS)

static uint32_t s_self[NCUTS];          /* the object, while it is a reduced fight's */
static int s_length[NCUTS];             /* the setting it was loaded with */
static int s_loaded;                    /* and the level as a whole */
static int s_paid[NCUTS];               /* how many of its enemies left their gems */

/* An elemental challenge has three or four waves of two to six. The last of four
 * is only more of the same; what the others bring is waited for later on. */
#define WAVES_LEFT 3
static struct { uint32_t spawner; int rest, paid; } s_challenge[16];    /* the reduced ones, and who the last wave had */
static int s_challenges;
#define ENDLESS_CHALLENGE 2999          /* in Dante's Freezer: starts over until the leader there falls */
static int s_endless;                   /* how often it has started */

static uint32_t s_generator;            /* what tells a tower or gate from other spawners */
static uint32_t s_gone, s_gone_from;    /* the last enemy its spawner let go of */

static int in_level(const char *level)
{
    const uint32_t section = MEM32(LOADED_SECTION), name = section ? MEM32(section) : 0;

    return name && !_strnicmp((const char *)XBOX_PTR(name), level, strlen(level));
}

/* The number the game has just loaded, or the reduced one. */
static uint32_t cut(int kind, int id, uint32_t self, uint32_t loaded)
{
    const int length = g_settings.reduced_enemies;
    int i;

    for (i = 0; i < NCUTS; i++) {
        if (CUTS[i].kind != kind || CUTS[i].id != id || !in_level(CUTS[i].level))
            continue;
        s_self[i] = 0;
        s_length[i] = VANILLA;
        s_loaded = length;
        if (length == VANILLA || loaded != (uint32_t)CUTS[i].total[VANILLA])
            break;
        s_self[i] = self;
        s_length[i] = length;
        s_paid[i] = 0;
        /* what doesn't come still has to be built: with none it would be endless */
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
    const uint32_t self = g_ecx, once = MEM32(self + SPAWNER_AT_ONCE);

    fight_spawner(self);
    load(sub_0023B010, SPAWNER, SPAWNER_TOTAL);
    if (MEM32(self + SPAWNER_AT_ONCE) != once)
        MEM32(self + SPAWNER_AT_ONCE) = cut(ONCE, (int)MEM32(self - SPAWNER_AT + OBJECT_ID), self, MEM32(self + SPAWNER_AT_ONCE));
}

void game_counter_load(void)
{
    load(sub_0018F110, COUNTER, COUNTER_SIZE);
}

void game_dropbox_load(void)
{
    load(sub_001A3530, DROPBOX, DROPBOX_TOTAL);
}

/* The waves belong to the kind of tower or gate and stay loaded between levels,
 * so every one that is built puts them right. */
void game_generator_load(void)
{
    const uint32_t kind = MEM32(g_ecx + GENERATOR_CLASS), waves = kind ? MEM32(kind + CLASS_WAVES) : 0;
    const int length = g_settings.reduced_enemies;
    int i;

    s_generator = MEM32(g_ecx);
    for (i = 0; waves && i < NCUTS; i++) {
        const int *total = CUTS[i].total;
        const uint32_t at = waves + CUTS[i].id * WAVE_SIZE + (CUTS[i].kind == WAVE_ONCE ? 4 : 0);
        int now;

        if ((CUTS[i].kind != WAVE && CUTS[i].kind != WAVE_ONCE) || !in_level(CUTS[i].level))
            continue;
        now = (int)MEM32(at);
        if (now != total[VANILLA] && now != total[REDUCED])
            continue;
        s_length[i] = length;
        MEM32(at) = total[length];
    }
    sub_00238ED0();
}

static int challenge(uint32_t spawner)
{
    int i;

    for (i = 0; i < 16; i++)
        if (spawner && s_challenge[i].spawner == spawner)
            return i;
    return -1;
}

void sub_0023B180(void)
{
    if (MEM32(g_esp) == CHALLENGE_MADE) {
        int i = challenge(g_ecx);

        if (i < 0)
            i = s_challenges++ % 16;
        memset(&s_challenge[i], 0, sizeof s_challenge[i]);
        s_endless = 0;
        if (g_settings.reduced_enemies)
            s_challenge[i].spawner = g_ecx;
    }
    fight_spawner(g_ecx);
    gen_0023B180();
}

/* How many places a wave has. */
static int wave_size(uint32_t wave)
{
    return wave ? (int)MEM32(MEM32(MEM32(wave + 0x54) + 0x18) + 0x20) : 0;
}

void sub_0023BE80(void)
{
    const int i = MEM32(g_esp) == CHALLENGE_LEFT ? challenge(g_ecx) : -1;

    if (i >= 0) {
        const uint32_t last = g_ecx - CHALLENGE_SPAWNER + CHALLENGE_WAVES + 4 * WAVES_LEFT;

        if (MEM32(last)) {
            s_challenge[i].rest = wave_size(MEM32(last));
            MEM32(last) = 0;
        }
    }
    gen_0023BE80();
}

int fights_skip(const char *message, int id)
{
    int i;

    if (_stricmp(message, "FunctionOn"))
        return 0;
    if (id == ENDLESS_CHALLENGE && s_loaded != VANILLA && in_level("ice_") && s_endless++)
        return 1;
    for (i = 0; i < NCUTS; i++) {
        if (CUTS[i].id != id || !in_level(CUTS[i].level))
            continue;
        if (CUTS[i].kind == SCRIPT && !CUTS[i].total[s_loaded])
            return 1;
        if ((CUTS[i].kind == SPAWNER || CUTS[i].kind == DROPBOX) && s_self[i] && !CUTS[i].total[s_length[i]])
            return 1;
    }
    return 0;
}

/* How many enemies' upgrade gems this one leaves. */
static int stands_for(uint32_t enemy, int burst)
{
    const uint32_t point = enemy ? MEM32(enemy + ENEMY_POINT) : 0;
    const uint32_t from = burst && enemy == s_gone ? s_gone_from : point ? MEM32(point) : 0;
    const int generator = from && s_generator && MEM32(from) == s_generator;
    int i, j;

    if ((i = challenge(from)) >= 0) {
        const uint32_t self = from - CHALLENGE_SPAWNER;
        const int wave = (int)MEM32(self + CHALLENGE_NEXT) - 1;
        int whole, now, k;

        if (wave < 0 || wave >= WAVES_LEFT)
            return 1;
        whole = wave_size(MEM32(self + CHALLENGE_WAVES + 4 * wave));
        now = whole;
        if (now < 1)
            return 1;
        if (wave == WAVES_LEFT - 1)
            whole += s_challenge[i].rest;
        k = s_challenge[i].paid++ % now;
        return whole * (k + 1) / now - whole * k / now;
    }
    for (i = 0; from && i < NCUTS; i++) {
        const int now = CUTS[i].total[s_length[i]];
        int whole = CUTS[i].total[VANILLA], k;

        if (!now || !in_level(CUTS[i].level))
            continue;
        if (CUTS[i].kind == WAVE) {
            if (!generator || MEM32(from + GENERATOR_WAVE) != (uint32_t)CUTS[i].id)
                continue;
        } else if (CUTS[i].kind == SPAWNER || CUTS[i].kind == DROPBOX) {
            if (!s_self[i] || from != (CUTS[i].kind == DROPBOX ? MEM32(s_self[i] + DROPBOX_SPAWNER) : s_self[i]))
                continue;
            for (j = i + 1; j < NCUTS && (CUTS[j].kind == SPAWNER || CUTS[j].kind == DROPBOX) && !CUTS[j].total[s_length[i]]; j++)
                whole += CUTS[j].total[VANILLA];
        } else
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

/* The tough ones, by the health and armour the game gives them, and the weaker
 * ones. A soldier has 0.75 and nothing. The bosses have numbers of their own,
 * which are none of these. */
static const struct { float health, armour, weak_health, weak_armour; } TOUGH[] = {
    { 2.0f,  2.857f, 0.94f,  1.34f },   /* Ice Ogre */
    { 2.0f,  2.0f,   0.99f,  0.99f },   /* commander */
    { 2.0f,  0.0f,   1.31f,  0.0f },    /* Ice Captain, dreadwing */
    { 1.0f,  1.0f,   0.66f,  0.66f },   /* leader */
    { 1.55f, 0.0f,   1.13f,  0.0f },    /* Growth */
    { 1.5f,  0.0f,   1.125f, 0.0f },    /* Rubble Brute, Crystal Brute, Buffalo Beetle, Conduit */
};
static const float TOUGH_OWN[][2] = { { 40.0f, 26.25f }, { 30.0f, 22.5f } };    /* Convexity's two */

static int is(float a, float b)
{
    return a > b - 0.002f && a < b + 0.002f;
}

/* Puts the numbers of a kind of enemy right just before one of them reads its
 * own from there, so the bar over its head fits too. */
static void toughness(uint32_t kind)
{
    const int weaker = g_settings.weaker_enemies;
    int i;

    if (!kind)
        return;
    if (MEM8(kind + KIND_BY_LEVEL)) {
        const float health = MEMF(kind + KIND_HEALTH), armour = MEMF(kind + KIND_ARMOUR);

        for (i = 0; i < (int)(sizeof TOUGH / sizeof *TOUGH); i++)
            if ((is(health, TOUGH[i].health) && is(armour, TOUGH[i].armour))
                || (is(health, TOUGH[i].weak_health) && is(armour, TOUGH[i].weak_armour))) {
                MEMF(kind + KIND_HEALTH) = weaker ? TOUGH[i].weak_health : TOUGH[i].health;
                MEMF(kind + KIND_ARMOUR) = weaker ? TOUGH[i].weak_armour : TOUGH[i].armour;
                return;
            }
    } else if (in_level("convex")) {
        for (i = 0; i < 2; i++)
            if (is(MEMF(kind + KIND_OWN_HEALTH), TOUGH_OWN[i][!weaker]))
                MEMF(kind + KIND_OWN_HEALTH) = TOUGH_OWN[i][weaker];
    }
}

void sub_0003A700(void)
{
    if (MEM32(g_esp) == ENEMY_BEGINS)
        toughness(MEM32(g_ecx + ENEMY_KIND));
    gen_0003A700();
}
