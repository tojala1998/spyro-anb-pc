/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See fight_saves.h.
 *
 * While nothing is going on, a picture of the level is taken twice a second:
 * where Spyro stands, which trigger boxes have been used, what the counters and
 * the spawners have got to, and what the scripts have told the doors and walls.
 * When a fight starts, the last picture is from just before it, so a load brings
 * it back untouched, with its doors still open; when it is over, the next one
 * has it won. Either is written to FightSave<n>.dat once the game has saved,
 * with a print of that save: with any other save the file is of no use, and the
 * game starts at its section as it always did. */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp/gen/recomp_types.h"
#include "dev.h"
#include "fight_saves.h"
#include "game_link.h"
#include "settings.h"
#include "setup.h"

#define PLAYER          0x003B5FA0u     /* what a save holds, as it is in memory */
#define PLAYER_PLAYED   0x1Cu           /* in it: the time played; before that, when it was saved */
#define PLAYER_SECTION  0x190u          /* the section to start from */
#define LOADED_SECTION  0x003B9E44u     /* the one being played; its name comes first */
#define CHECKPOINT      0x003B68C8u
#define CP_SPAWN_POS    0xECu
#define AUTOSAVE_STATE  0x0039EA68u
#define AUTOSAVE_CARD   0x003BA910u
#define AUTOSAVE_SLOT   0x0039EA64u
#define FRAME_TIME      0x0039F3C0u
#define THIS_OBJECT     0x003B9DE4u     /* whose script is running */
#define DELAYED         0x003B9DECu     /* lines waiting for their "delay" to pass */

#define OBJECTS         0x003BC470u     /* those with a number: 1024 of { number, object, ... } */
#define OBJECT_SLOTS    0x400u
#define OBJECT_STRIDE   0x28u
#define OBJ_MATRIX      0x0Cu
#define OBJ_FLAGS       0x14u
#define OBJ_ID          0x18u

#define TRIGGERS        0x003B9A28u     /* every trigger box, in a list */
#define TRIGGER_NEXT    0x9Cu
#define TRIGGER_ENTER   0xB0u           /* what it runs */
#define TRIGGER_EXIT    0xB4u
#define TRIGGER_TARGET  0xC0u
#define TRIGGER_ARMED   0x07000000u     /* of its flags: what it still answers to */

#define COUNTER_KIND    0x0036D958u
#define COUNTER_COUNT   0x58u
#define COUNTER_DONE    0x5Du

#define SPAWNER_CLASS   0x0036EEE0u     /* what a spawner starts with */
#define SP_STATE        0x10u           /* 0 while it lets enemies out */
#define SPAWNER_WITHIN  0x400u
#define SP_USED         0x1Cu           /* the places it has used */
#define SP_OUT          0x20u           /* how many have come out */
#define SP_TOTAL        0x24u           /* 0 is without end */
#define SP_LIVE         0x48u           /* those alive */
#define SP_BITS         0x4Cu

#define NEAR_SPYRO      3500.0f         /* a fight is with enemies this close */
#define NEAR_BOSS       7000.0f
#define PICTURE_EVERY   0.5f            /* seconds */
#define FIGHT_OVER      1.0f            /* without an enemy */
#define SAVE_TAKES      15.0f
#define WAITS_LONG      12.0f           /* whatever still waits then isn't the next wave */
#define ECHO_TIME       4.0f            /* doors that are put back run their scripts for this long */
#define SPOT_APART      400.0f          /* a second save of a fight starting, no closer than this... */
#define SAVE_APART      20.0f           /* ...or sooner */

#define MAX_TRIGGERS    400
#define MAX_COUNTERS    160
#define MAX_SPAWNERS    256
#define MAX_TOLD        600
#define MAX_LIVE        32
#define MAX_LATE        24
#define LATE_LINE       232

#define AT(va)          ((void *)XBOX_PTR(va))

typedef struct { uint32_t key, flags; float pos[3]; } Trigger;
typedef struct { int id; uint32_t count, done; } Counter;
typedef struct { int id; uint32_t part, state, used, out, bits; } Spawner;
typedef struct { int id; char verb[8], message[24]; } Told;     /* "send Open 12", "enable 12" */

typedef struct { int id; float left; char line[LATE_LINE]; } Late;    /* a line still to run, and whose */

typedef struct {
    uint32_t magic, size;
    uint32_t print;                     /* of the save it goes with */
    char section[24];
    float pos[4], axes[12];
    int ntriggers, ncounters, nspawners, ntold, nlate;
    Trigger triggers[MAX_TRIGGERS];
    Counter counters[MAX_COUNTERS];
    Spawner spawners[MAX_SPAWNERS];
    Told told[MAX_TOLD];
    Late late[MAX_LATE];
} World;

#define MAGIC           0x31574653u     /* "SFW1" */

void sub_0021D5B0(void);
void gen_00220710(void);
void gen_001614A0(void);

static uint32_t s_spawners[MAX_SPAWNERS], s_owners[MAX_SPAWNERS];
static int s_nspawners;
static Told s_told[MAX_TOLD];
static int s_ntold, s_told_full;
static Late s_late[MAX_LATE];            /* those put back: the game no longer has them */
static int s_nlate;
static World s_picture, s_loaded, s_writing;
static int s_have_picture, s_have_loaded, s_have_writing;
static uint8_t s_stamp[PLAYER_PLAYED];  /* day and time of the save before */
static uint32_t s_placed;               /* the axes of the checkpoint Spyro comes out of, which face our way for now... */
static float s_cp_axes[12];             /* ...and which way they did */
static int s_restoring;                 /* 1: ours are being told; 2: and this one is ours */
static float s_echo;                    /* what is left of ECHO_TIME */
static float s_since_picture, s_since_enemy, s_since_save = SAVE_APART;
static int s_fighting, s_picture_saved;
static float s_saved_at[3];             /* where the last save of ours is */

/* ---- looking at the level -------------------------------------------------- */
static uint32_t word_at(uint32_t va)
{
    return va ? MEM32(va) : 0;
}

static uint32_t object(int id)
{
    const uint32_t table = MEM32(OBJECTS);
    uint32_t i, at;

    for (i = 0; table && id > 0 && i < OBJECT_SLOTS; i++) {
        at = table + (((uint32_t)id + i) & (OBJECT_SLOTS - 1)) * OBJECT_STRIDE;
        if (MEM32(at) == (uint32_t)id)
            return MEM32(at + 4);
    }
    return 0;
}

static int position(uint32_t ob, float *pos)
{
    const uint32_t m = ob ? word_at(ob + OBJ_MATRIX) : 0;

    if (!m)
        return 0;
    memcpy(pos, AT(m + 0x30), 3 * sizeof *pos);
    return 1;
}

static float apart(const float *a, const float *b)
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

static uint32_t mix(uint32_t h, const void *data, size_t n)
{
    const uint8_t *p = data;

    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

static uint32_t mix_text(uint32_t h, uint32_t va)
{
    return va ? mix(h, AT(va), strnlen(AT(va), 4096) + 1) : mix(h, "", 1);
}

/* Most trigger boxes have no number: what they do tells them apart, and where
 * they are those that do the same. */
static uint32_t trigger_key(uint32_t t)
{
    uint32_t h = 2166136261u;

    h = mix(h, AT(t + OBJ_ID), 4);
    h = mix(h, AT(t + TRIGGER_TARGET), 4);
    h = mix_text(h, MEM32(t + TRIGGER_ENTER));
    return mix_text(h, MEM32(t + TRIGGER_EXIT));
}

/* The day and time a save was made, to the thousandth of a second: it is in the
 * save, and no two have the same. The rest can change while it is being written. */
static uint32_t save_print(const uint8_t *player)
{
    return mix(2166136261u, player, PLAYER_PLAYED);
}

/* The object a spawner is part of, if both are still there: the numbered one it lies in. */
static uint32_t owner(int i)
{
    const uint32_t sp = s_spawners[i], table = MEM32(OBJECTS);
    uint32_t k, ob = s_owners[i];

    if (MEM32(sp) != SPAWNER_CLASS || !table)
        return 0;
    if (ob && object((int)MEM32(ob + OBJ_ID)) == ob)
        return ob;
    for (k = ob = 0; k < OBJECT_SLOTS; k++) {
        const uint32_t at = MEM32(table + k * OBJECT_STRIDE + 4);
        if ((int32_t)MEM32(table + k * OBJECT_STRIDE) > 0 && at < sp && sp - at < SPAWNER_WITHIN && at > ob)
            ob = at;
    }
    s_owners[i] = ob;
    return ob;
}

static int live(uint32_t sp, uint32_t *out)
{
    uint32_t it = MEM32(sp + SP_LIVE);
    int n = 0;

    for (; it && MEM32(it) && n < MAX_LIVE; it += 4)
        out[n++] = MEM32(MEM32(it));
    return n;
}

void fight_spawner(uint32_t spawner)
{
    int i;

    for (i = 0; i < s_nspawners; i++)
        if (s_spawners[i] == spawner)
            return;
    if (s_nspawners < MAX_SPAWNERS) {
        s_owners[s_nspawners] = 0;
        s_spawners[s_nspawners++] = spawner;
    }
}

/* Where saving is left as it was: around a boss, whose fight is made up of more
 * than enemies that come out, in the levels that are only that or are flown
 * through, and in Munitions Forge, whose beetle nests never stop. */
static int by_the_game(const float *me)
{
    static const struct { const char *level; float at[3]; } BOSSES[] = {
        { "ice_",   {  -43878,  3119,  25879 } },
        { "earth_", {   13730,   669, -25551 } },
        { "elec_",  {  -98519, -1042,  38178 } },
        { "elec_",  { -162752, 59780,  38231 } },
    };
    const uint32_t name = word_at(word_at(LOADED_SECTION));
    const char *level = name ? (const char *)AT(name) : "";
    int i;

    if (!name || !_strnicmp(level, "speedway", 8) || !_strnicmp(level, "convex", 6) || !_strnicmp(level, "fire_", 5))
        return 1;
    for (i = 0; i < (int)(sizeof BOSSES / sizeof *BOSSES); i++)
        if (!_strnicmp(level, BOSSES[i].level, strlen(BOSSES[i].level)) && apart(me, BOSSES[i].at) < NEAR_BOSS)
            return 1;
    return 0;
}

/* An enemy close by, or on its way. */
static int fighting(const float *me)
{
    uint32_t enemy[MAX_LIVE];
    float pos[3];
    int i, k, n;

    for (i = 0; i < s_nspawners; i++) {
        const uint32_t sp = s_spawners[i], ob = owner(i);

        if (!ob)
            continue;
        n = live(sp, enemy);
        for (k = 0; k < n; k++)
            if (position(enemy[k], pos) && apart(pos, me) < NEAR_SPYRO)
                return (int)MEM32(ob + OBJ_ID);
        if (!n && !MEM32(sp + SP_STATE) && MEM32(sp + SP_OUT) && (!MEM32(sp + SP_TOTAL) || MEM32(sp + SP_OUT) < MEM32(sp + SP_TOTAL))
            && position(ob, pos) && apart(pos, me) < NEAR_SPYRO)
            return (int)MEM32(ob + OBJ_ID);
    }
    return 0;
}

static int take_picture(World *w, uint32_t spyro)
{
    const uint32_t m = word_at(spyro + OBJ_MATRIX), section = word_at(word_at(LOADED_SECTION)), table = MEM32(OBJECTS);
    uint32_t t, i, enemy[MAX_LIVE];
    int k;

    if (!m || !section || !table || s_told_full)
        return 0;
    memset(w, 0, offsetof(World, triggers));
    w->magic = MAGIC;
    w->size = sizeof *w;
    snprintf(w->section, sizeof w->section, "%s", (const char *)AT(section));
    memcpy(w->axes, AT(m), sizeof w->axes);
    memcpy(w->pos, AT(m + 0x30), sizeof w->pos);
    for (t = MEM32(TRIGGERS); t; t = MEM32(t + TRIGGER_NEXT)) {
        Trigger *to = &w->triggers[w->ntriggers++];
        if (w->ntriggers >= MAX_TRIGGERS)
            return 0;
        to->key = trigger_key(t);
        to->flags = MEM32(t + OBJ_FLAGS) & TRIGGER_ARMED;
        if (!position(t, to->pos))
            memset(to->pos, 0, sizeof to->pos);
    }
    for (i = 0; i < OBJECT_SLOTS; i++) {
        const uint32_t ob = MEM32(table + i * OBJECT_STRIDE + 4);
        Counter *to = &w->counters[w->ncounters];
        if ((int32_t)MEM32(table + i * OBJECT_STRIDE) <= 0 || !ob || MEM32(ob) != COUNTER_KIND)
            continue;
        if (++w->ncounters >= MAX_COUNTERS)
            return 0;
        to->id = (int)MEM32(ob + OBJ_ID);
        to->count = MEM32(ob + COUNTER_COUNT);
        to->done = MEM8(ob + COUNTER_DONE);
    }
    for (k = 0; k < s_nspawners; k++) {
        const uint32_t sp = s_spawners[k], ob = owner(k);
        Spawner *to = &w->spawners[w->nspawners];
        int alive;
        if (!ob)
            continue;
        w->nspawners++;
        alive = live(sp, enemy);        /* far away: they come out again */
        to->id = (int)MEM32(ob + OBJ_ID);
        to->part = sp - ob;
        to->state = alive ? 0 : MEM32(sp + SP_STATE);
        to->used = alive ? 0 : MEM32(sp + SP_USED);
        to->out = MEM32(sp + SP_OUT) - ((int)MEM32(sp + SP_OUT) >= alive ? alive : MEM32(sp + SP_OUT));
        to->bits = MEM8(sp + SP_BITS);
    }
    for (t = word_at(DELAYED); t && MEM32(t); t = t + 4) {
        const uint32_t d = MEM32(t), ob = MEM32(d + 8);
        Late *to = &w->late[w->nlate];
        if (w->nlate++ >= MAX_LATE - 1 || !MEM32(d) || strnlen(AT(MEM32(d)), LATE_LINE) >= LATE_LINE)
            return 0;
        to->id = ob ? (int)MEM32(ob + OBJ_ID) : 0;
        to->left = MEMF(d + 4);
        strcpy(to->line, AT(MEM32(d)));
    }
    for (k = 0; k < s_nlate; k++) {
        if (w->nlate >= MAX_LATE)
            return 0;
        w->late[w->nlate++] = s_late[k];
    }
    w->ntold = s_ntold;
    memcpy(w->told, s_told, s_ntold * sizeof *s_told);
    return 1;
}

/* ---- what the scripts say -------------------------------------------------- */
/* Messages that change an object for good. Others start something: a scene, an
 * enemy, a hint. */
static int lasting(const char *message)
{
    static const char *const M[] = {
        "UpdateOff", "UpdateOn", "DrawOff", "DrawOn", "CollideOff", "CollideOn", "FunctionOff", "FunctionOn",
        "SecondaryFunctionOff", "SecondaryFunctionOn", "Shatter", "Open", "Close", "Toggle", "Enable", "Disable", "Fall",
        "MoveForward", "MoveToStart", "MoveHome", "EnableExit", "DisableExit", "Lock", "Unlock1", "Unlock2", "Unlock3",
        "Unlocked", "Despawn", "Release", "BreakRock", "StopMoving", "Electrocute", "Burn",
        "Stage_01", "Stage_02", "Stage_03", "Stage_04", "Stage_05", "Stage_06", "Stage_07", "Stage_08", "Stage_09",
    };
    int i;

    for (i = 0; i < (int)(sizeof M / sizeof *M); i++)
        if (!_stricmp(message, M[i]))
            return 1;
    return 0;
}

/* What a kind of object keeps of what it is told. Some only take part while
 * something happens: being switched on or off for later is all that lasts. The
 * counters and spawners are put back themselves, and a checkpoint that is switched
 * on becomes the one to come back to. */
enum { KEEPS_ALL, KEEPS_SWITCH, KEEPS_NOTHING };

static int keeps(uint32_t ob)
{
    static const uint32_t KINDS[][2] = {
        { 0x0036B4EC, KEEPS_NOTHING }, { 0x0036C248, KEEPS_NOTHING },   /* EnemySpawner, SpawnPoint */
        { 0x0036D958, KEEPS_NOTHING }, { 0x0036D988, KEEPS_NOTHING },   /* CounterProp, ScriptedCounterProp */
        { 0x0036D048, KEEPS_NOTHING }, { 0x0036B538, KEEPS_NOTHING },   /* drop boxes, ElementalCombatController */
        { 0x0036B020, KEEPS_NOTHING },                                  /* Checkpoint */
        { 0x0036B34C, KEEPS_SWITCH }, { 0x00365D54, KEEPS_SWITCH },     /* CutSceneProp, EventCamera */
        { 0x0036C160, KEEPS_SWITCH },                                   /* ScriptProp */
        { 0x0036AF6C, KEEPS_SWITCH }, { 0x0036AF9C, KEEPS_SWITCH },     /* SparxHint, SparxPath */
    };
    int i;

    for (i = 0; i < (int)(sizeof KINDS / sizeof *KINDS); i++)
        if (MEM32(ob) == KINDS[i][0])
            return (int)KINDS[i][1];
    return KEEPS_ALL;
}

static void tell(const char *verb, const char *message, int id)
{
    Told t = { 0 };
    const uint32_t ob = object(id);
    const int all = ob ? keeps(ob) : KEEPS_NOTHING;
    int i;

    if (id <= 2 || all == KEEPS_NOTHING     /* 1 and 2 are the player's */
        || (all == KEEPS_SWITCH && message[0] && _stricmp(message, "Enable") && _stricmp(message, "Disable")))
        return;
    t.id = id;
    snprintf(t.verb, sizeof t.verb, "%s", verb);
    snprintf(t.message, sizeof t.message, "%s", message);
    for (i = 0; i < s_ntold; i++)
        if (s_told[i].id == id && !_stricmp(s_told[i].verb, t.verb) && !_stricmp(s_told[i].message, t.message)
            && _stricmp(message, "Toggle")) {              /* the last time counts */
            memmove(&s_told[i], &s_told[i + 1], (--s_ntold - i) * sizeof *s_told);
            break;
        }
    if (s_ntold < MAX_TOLD)
        s_told[s_ntold++] = t;
    else
        s_told_full = 1;
}

void fight_send(uint32_t argc, uint32_t argv)
{
    char message[24];
    uint32_t i;

    if (argc < 3)
        return;
    snprintf(message, sizeof message, "%s", (const char *)AT(MEM32(argv + 4)));
    if (lasting(message))
        for (i = 2; i < argc && i < 64; i++)
            tell("send", message, atoi(AT(MEM32(argv + 4 * i))));
}

void game_enable(void)
{
    const uint32_t argc = MEM32(g_esp + 4), argv = MEM32(g_esp + 8);
    uint32_t i;

    for (i = 1; i < argc && i < 64; i++)
        tell(_stricmp(AT(MEM32(argv)), "enable") ? "disable" : "enable", "", atoi(AT(MEM32(argv + 4 * i))));
    sub_0021D5B0();
}

/* A line of script runs. What putting a level back sets off has happened before:
 * a wall that breaks must not send out the enemies behind it again. */
void sub_00220710(void)
{
    const uint32_t line = MEM32(g_esp + 4), ob = MEM32(THIS_OBJECT), empty = (g_esp - 2048) & ~15u;
    int echo = s_restoring == 1, i;

    if (s_restoring == 2)
        s_restoring = 1;                /* what it sets off isn't ours */
    else if (!echo && s_echo > 0 && ob && s_have_loaded)
        for (i = 0; i < s_loaded.ntold && !echo; i++)
            echo = s_loaded.told[i].id == (int)MEM32(ob + OBJ_ID);
    if (echo) {
        fprintf(stderr, "[fight] an echo of %d: %.60s\n", ob ? (int)MEM32(ob + OBJ_ID) : 0, line ? (const char *)AT(line) : "");
        MEM8(empty) = 0;
        MEM32(g_esp + 4) = empty;
    }
    gen_00220710();
}

/* ---- putting it back ------------------------------------------------------- */
static void restore(const World *w)
{
    static uint8_t used[MAX_TRIGGERS];
    uint32_t t;
    int i, best, set = 0, lost = 0;
    char line[64];

    memset(used, 0, sizeof used);
    for (t = MEM32(TRIGGERS); t; t = MEM32(t + TRIGGER_NEXT)) {
        const uint32_t key = trigger_key(t);
        float pos[3] = { 0 }, d, least = 1e30f;
        position(t, pos);
        for (best = -1, i = 0; i < w->ntriggers; i++)
            if (!used[i] && w->triggers[i].key == key && (d = apart(pos, w->triggers[i].pos)) < least) {
                least = d;
                best = i;
            }
        if (best < 0) {
            lost++;
            continue;
        }
        used[best] = 1;
        set += (MEM32(t + OBJ_FLAGS) & TRIGGER_ARMED) != w->triggers[best].flags;
        MEM32(t + OBJ_FLAGS) = (MEM32(t + OBJ_FLAGS) & ~TRIGGER_ARMED) | w->triggers[best].flags;
    }
    for (i = 0; i < w->ncounters; i++) {
        const uint32_t ob = object(w->counters[i].id);
        if (ob && MEM32(ob) == COUNTER_KIND) {
            MEM32(ob + COUNTER_COUNT) = w->counters[i].count;
            MEM8(ob + COUNTER_DONE) = (uint8_t)w->counters[i].done;
        }
    }
    for (i = 0; i < s_nspawners; i++) {
        const uint32_t sp = s_spawners[i], ob = owner(i);
        int k;
        for (k = 0; ob && k < w->nspawners; k++) {
            const Spawner *s = &w->spawners[k];
            if (s->id != (int)MEM32(ob + OBJ_ID) || s->part != sp - ob)
                continue;
            MEM32(sp + SP_STATE) = s->state;
            MEM32(sp + SP_USED) = s->used;
            MEM32(sp + SP_OUT) = s->out;
            MEM8(sp + SP_BITS) = (uint8_t)s->bits;
            break;
        }
    }
    s_echo = ECHO_TIME;
    s_ntold = 0;
    for (i = 0; i < w->ntold; i++) {
        const Told *s = &w->told[i];
        if (!object(s->id))
            continue;
        snprintf(line, sizeof line, "%s %s%s%d", s->verb, s->message, s->message[0] ? " " : "", s->id);
        s_restoring = 2;
        game_script(line);
        s_restoring = 0;
    }
    /* a level sets some lines waiting as it begins: those of the picture stand for them */
    for (t = word_at(DELAYED); t && MEM32(t); t += 4)
        if (MEM32(MEM32(t)))
            MEM8(MEM32(MEM32(t))) = 0;
    s_nlate = w->nlate;
    memcpy(s_late, w->late, sizeof s_late);
    fprintf(stderr, "[fight] put back: %d of %d triggers changed, %d unknown, %d counters, %d spawners, %d told, %d late\n", set,
            w->ntriggers, lost, w->ncounters, w->nspawners, w->ntold, w->nlate);
}

/* The lines that were waiting. */
static void late(float dt)
{
    int i;

    for (i = 0; i < s_nlate; i++) {
        const uint32_t esp = g_esp, eax = g_eax, whose = MEM32(THIS_OBJECT), text = (g_esp - 512) & ~15u;
        const int fp = g_fp_top;
        Late l = s_late[i];
        if ((s_late[i].left -= dt) > 0)
            continue;
        memmove(&s_late[i], &s_late[i + 1], (--s_nlate - i) * sizeof *s_late);
        i--;
        strcpy(AT(text), l.line);
        MEM32(THIS_OBJECT) = object(l.id);
        g_esp = text;
        PUSH32(g_esp, text);
        PUSH32(g_esp, 0x0021D47Du);
        gen_00220710();
        MEM32(THIS_OBJECT) = whose;
        g_esp = esp;
        g_fp_top = fp;
        g_eax = eax;
    }
}

/* Where a checkpoint has Spyro come out. A level asks when it has been built, for
 * the place to load the surroundings of; then it puts him there. */
void sub_001614A0(void)
{
    const uint32_t cp = g_ecx, section = word_at(word_at(LOADED_SECTION));

    if (s_have_loaded && !s_placed && cp && cp == MEM32(CHECKPOINT) && section && !_stricmp(AT(section), s_loaded.section)) {
        s_placed = word_at(cp + OBJ_MATRIX);
        if (s_placed) {
            memcpy(s_cp_axes, AT(s_placed), sizeof s_cp_axes);
            memcpy(AT(s_placed), s_loaded.axes, sizeof s_cp_axes);
        }
        game_start_from(s_loaded.pos, s_loaded.axes);
    }
    gen_001614A0();
}

/* ---- the file -------------------------------------------------------------- */
static int path(wchar_t *p, int slot, int half)
{
    wchar_t dir[MAX_PATH];

    return setup_saves_dir(dir) && _snwprintf_s(p, MAX_PATH, _TRUNCATE, L"%ls\\FightSave%d.dat%ls", dir, slot + 1, half ? L".new" : L"") > 0;
}

static void write_file(int slot)
{
    wchar_t half[MAX_PATH], whole[MAX_PATH];
    FILE *f;
    int ok;

    if (!path(half, slot, 1) || !path(whole, slot, 0) || !(f = _wfopen(half, L"wb")))
        return;
    ok = fwrite(&s_writing, sizeof s_writing, 1, f) == 1;
    if (fclose(f) || !ok || !MoveFileExW(half, whole, MOVEFILE_REPLACE_EXISTING))
        fprintf(stderr, "[fight] FightSave%d.dat could not be written\n", slot + 1);
    else
        fprintf(stderr, "[fight] FightSave%d.dat: %s at %.0f %.0f %.0f\n", slot + 1, s_writing.section, s_writing.pos[0],
                s_writing.pos[1], s_writing.pos[2]);
}

static int good(const World *w)
{
    int i;

    if (w->magic != MAGIC || w->size != sizeof *w || w->ntriggers < 0 || w->ntriggers > MAX_TRIGGERS || w->ncounters < 0
        || w->ncounters > MAX_COUNTERS || w->nspawners < 0 || w->nspawners > MAX_SPAWNERS || w->ntold < 0 || w->ntold > MAX_TOLD
        || w->nlate < 0 || w->nlate > MAX_LATE
        || !memchr(w->section, 0, sizeof w->section))
        return 0;
    for (i = 0; i < 4; i++)
        if (!isfinite(w->pos[i]))
            return 0;
    for (i = 0; i < w->nlate; i++)
        if (!memchr(w->late[i].line, 0, sizeof w->late[i].line) || !isfinite(w->late[i].left))
            return 0;
    for (i = 0; i < w->ntold; i++)
        if (!memchr(w->told[i].verb, 0, sizeof w->told[i].verb) || !memchr(w->told[i].message, 0, sizeof w->told[i].message))
            return 0;
    return 1;
}

static char s_proven[32];               /* the section the save itself has */

void fight_loading(uint32_t save, int slot)
{
    wchar_t p[MAX_PATH];
    FILE *f;

    s_have_loaded = s_have_writing = s_have_picture = s_fighting = 0;
    s_echo = 0;
    s_placed = 0;
    if (!save || slot < 0 || !g_settings.extra_checkpoints || !path(p, slot, 0) || !(f = _wfopen(p, L"rb")))
        return;
    if (fread(&s_loaded, sizeof s_loaded, 1, f) != 1 || !good(&s_loaded))
        fprintf(stderr, "[fight] FightSave%d.dat is not one of ours\n", slot + 1);
    else if (s_loaded.print != save_print(AT(save)))
        fprintf(stderr, "[fight] FightSave%d.dat goes with another save\n", slot + 1);
    else {
        s_have_loaded = 1;
        snprintf(s_proven, sizeof s_proven, "%s", (const char *)AT(save + PLAYER_SECTION));
        strcpy(AT(save + PLAYER_SECTION), s_loaded.section);
        strcpy(AT(save + 0x20), s_loaded.section);
        fprintf(stderr, "[fight] back to %s at %.0f %.0f %.0f (the save has %s)\n", s_loaded.section, s_loaded.pos[0],
                s_loaded.pos[1], s_loaded.pos[2], s_proven);
    }
    fclose(f);
}

/* ---- the fights ------------------------------------------------------------ */
static void save(const char *why)
{
    char line[64];

    if (!s_have_picture || s_picture_saved || !MEM32(AUTOSAVE_CARD) || MEM32(AUTOSAVE_STATE) || dev_session())
        return;
    s_writing = s_picture;
    s_have_writing = s_picture_saved = 1;
    memcpy(s_saved_at, s_picture.pos, sizeof s_saved_at);
    s_since_save = 0;
    memcpy(s_stamp, AT(PLAYER), sizeof s_stamp);
    fprintf(stderr, "[fight] %s: saving\n", why);
    snprintf(line, sizeof line, "autosave %s", (const char *)AT(PLAYER + PLAYER_SECTION));
    game_script(line);
}

/* A level has been built when the list of its trigger boxes ends in another one:
 * new ones go to the front. */
void fight_level_update(void)
{
    static uint32_t last_end;
    uint32_t t, end = 0;
    int i, n;

    for (t = MEM32(TRIGGERS); t; t = MEM32(t + TRIGGER_NEXT))
        end = t;
    if (end != last_end) {
        last_end = end;
        s_ntold = s_nlate = s_told_full = s_have_picture = s_fighting = 0;
        s_since_picture = s_since_enemy = 0;
        for (i = n = 0; i < s_nspawners; i++)
            if (MEM32(s_spawners[i]) == SPAWNER_CLASS) {
                s_owners[n] = 0;
                s_spawners[n++] = s_spawners[i];
            }
        s_nspawners = n;
    }
    if (s_have_loaded && s_echo <= 0 && end && MEM32(OBJECTS) && word_at(CHECKPOINT)) {
        const uint32_t section = word_at(word_at(LOADED_SECTION));
        if (section && !_stricmp(AT(section), s_loaded.section)) {
            restore(&s_loaded);
            if (s_placed)
                memcpy(AT(s_placed), s_cp_axes, sizeof s_cp_axes);
        } else {
            fprintf(stderr, "[fight] not the level expected: %s\n", section ? (const char *)AT(section) : "none");
            s_have_loaded = 0;
        }
        if (s_proven[0]) {              /* what the levels go by to save only further on */
            strcpy(AT(PLAYER + PLAYER_SECTION), s_proven);
            strcpy(AT(PLAYER + 0x20), s_proven);
            s_proven[0] = 0;
        }
    }
    if (s_have_writing && s_since_save > SAVE_TAKES)
        s_have_writing = 0;             /* it failed: the next save is another one */
    /* saved once it bears another time than before */
    if (s_have_writing && (MEM32(AUTOSAVE_STATE) == 0 || MEM32(AUTOSAVE_STATE) == 4) && memcmp(s_stamp, AT(PLAYER), sizeof s_stamp)) {
        s_have_writing = 0;
        if (MEM32(AUTOSAVE_CARD) && MEM32(AUTOSAVE_SLOT) < 3) {
            s_writing.print = save_print(AT(PLAYER));
            write_file((int)MEM32(AUTOSAVE_SLOT));
        }
    }
}

void fight_spyro_update(uint32_t spyro)
{
    float me[3];
    const float dt = MEMF(FRAME_TIME);
    int with, calm;

    if (!position(spyro, me))
        return;
    if (s_echo > 0 && (s_echo -= dt) <= 0)
        s_have_loaded = 0;
    if (!g_settings.extra_checkpoints && !s_nlate)
        return;
    s_since_picture += dt;
    s_since_enemy += dt;
    s_since_save += dt;
    if (by_the_game(me)) {
        s_have_picture = s_fighting = 0;
        if (game_in_play())
            late(dt);
        return;
    }
    with = fighting(me);
    if (with)
        s_since_enemy = 0;
    if (with && !s_fighting && g_settings.extra_checkpoints) {
        s_fighting = 1;
        fprintf(stderr, "[fight] starts, with %d\n", with);
        game_checkpoint_soon(1);
        if (s_since_save > SAVE_APART || apart(s_picture.pos, s_saved_at) > SPOT_APART)
            save("before a fight");
    }
    if (game_in_play())
        late(dt);
    /* between two waves nobody is there, but a line is waiting to send them */
    calm = !with && s_echo <= 0 && s_since_enemy > FIGHT_OVER && game_in_play() && game_standing(spyro)
        && (!s_fighting || (!word_at(word_at(DELAYED)) && !s_nlate) || s_since_enemy > WAITS_LONG);
    if (!calm || !g_settings.extra_checkpoints || (s_since_picture < PICTURE_EVERY && !s_fighting))
        return;
    s_since_picture = 0;
    s_have_picture = take_picture(&s_picture, spyro);
    s_picture_saved = 0;
    if (s_fighting) {                   /* no more waves to come: it is over */
        s_fighting = 0;
        fprintf(stderr, "[fight] over\n");
        game_checkpoint_soon(0);
        save("after a fight");
    }
}
