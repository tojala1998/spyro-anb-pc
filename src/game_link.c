/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See game_link.h. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp/gen/recomp_types.h"
#include "extras.h"
#include "fights.h"
#include "game_link.h"
#include "prompts.h"
#include "settings.h"

/* ---- saving ------------------------------------------------------------ */
#define AUTOSAVE_STATE  0x0039EA68u     /* autosave_state: 0 idle, 1 asked for, 2-3 writing, 4 written */
#define AUTOSAVE_CARD   0x003BA910u     /* autosaveCard: set once the player has picked a save slot */
#define GAME_STATE      0x003B33F4u     /* gGMState's current state; its first word is the state's number */
#define IN_GAME         7u

static int s_waiting;           /* for a save of the game's own to finish first */
static DWORD s_began;

/* A word of the game's memory, or 0 through a pointer that isn't one. Its heap
 * is seen at 0x80000000 and up, its own image from 0x10000. */
static uint32_t word(uint32_t va)
{
    const uint32_t at = va & 0x7FFFFFFFu;
    return at >= 0x10000u && at < 0x04000000u ? MEM32(va) : 0;
}

int game_save_ready(void)
{
    if (word(word(GAME_STATE)) != IN_GAME)
        return SAVE_NOT_PLAYING;
    return word(AUTOSAVE_CARD) ? SAVE_READY : SAVE_NO_SLOT;
}

/* Autosave_Activate, which is only this: idle becomes asked for. The game's
 * own thread does the rest at its next update. */
static int activate(void)
{
    return InterlockedCompareExchange((volatile LONG *)XBOX_PTR(AUTOSAVE_STATE), 1, 0) == 0;
}

void game_save_start(void)
{
    s_began = GetTickCount();
    s_waiting = !activate();
}

int game_save_poll(void)
{
    uint32_t st;

    if (GetTickCount() - s_began > 12000) {
        /* Never picked up: take the request back. */
        InterlockedCompareExchange((volatile LONG *)XBOX_PTR(AUTOSAVE_STATE), 0, 1);
        fprintf(stderr, "[save] gave up, state %u\n", word(AUTOSAVE_STATE));
        return SAVE_FAILED;
    }
    if (s_waiting) {
        s_waiting = !activate();
        return SAVE_BUSY;
    }
    st = MEM32(AUTOSAVE_STATE);
    if (st == 4 || (st == 0 && word(AUTOSAVE_CARD))) {
        fprintf(stderr, "[save] done in %lu ms\n", GetTickCount() - s_began);
        return SAVE_DONE;
    }
    if (st == 0) {              /* Autosave_Abort and Autosave_Error let go of the card */
        fprintf(stderr, "[save] the game reported an error\n");
        return SAVE_FAILED;
    }
    return SAVE_BUSY;
}

/* ---- skipping and pausing cutscenes ------------------------------------- */
#define PLAYER_INPUT    0x003B376Cu     /* the player's pad: its number, then two "ignore it" bytes */
#define PADS            0x003CBC68u     /* 0x78 each: this frame's buttons, and at +0x12 the last frame's */
#define PAD_START       0x10
#define PAUSED          0x003B37ADu
#define NO_PAUSE        0x003B37AEu     /* the game won't pause while this is set */
#define SCENES          0x003B3454u     /* the cutscene system */
#define ANALOG_A        0               /* of the buttons that tell how hard they are pressed */
#define ANALOG_SKIP     6               /* the one the game skips with */

/* The game's own rule: not in the first three seconds, while the scene may
 * still be loading. A button held for long enough before then counts once they
 * are up. */
#define SKIP_FROM       3.0f
#define SKIP_HOLD_MS    1000u

typedef struct { int holding; DWORD held, at; float last; } Skip;

static int pressed_now(uint32_t pad, int button)
{
    pad = PADS + pad * 0x78;
    return (MEM16(pad) & button) && !(MEM16(pad + 0x12) & button);
}

/* A, or Cross: 1 while it is down, 2 in the frame it went down. */
static int skip_button(uint32_t pad)
{
    pad = PADS + pad * 0x78;
    return MEM8(pad + 2 + ANALOG_A) <= 30 ? 0 : MEM8(pad + 0x14 + ANALOG_A) <= 30 ? 2 : 1;
}

/* Once per frame of a scene t seconds in; 1 when it is to be skipped now. Only
 * a press made in this scene counts, not one from the jump before it. */
static int skip_now(Skip *s, float t, int button)
{
    const DWORD now = GetTickCount(), passed = now - s->at;

    s->at = now;
    if (t < s->last)
        s->holding = 0;                 /* another one */
    s->last = t;
    if (!button || !g_settings.skip_cutscenes)
        s->holding = 0;
    else if (button == 2) {
        s->holding = 1;
        s->held = 0;
    } else if (s->holding)
        s->held += passed < 250 ? passed : 250;     /* the game may have stood still */
    if (!s->holding)
        return 0;
    if (s->held < SKIP_HOLD_MS || t < SKIP_FROM) {
        menu_skip(s->held < SKIP_HOLD_MS ? (float)s->held / SKIP_HOLD_MS : 1);
        return 0;
    }
    s->holding = 0;
    menu_skip(-1);
    return 1;
}

void sub_000D27F0(void);
void sub_00268C40(void);
void sub_00266970(void);                /* UIEvent::Send */

/* In a level the game lets a button end a cutscene, running every event the
 * rest of it would have, but only where the scene allows it. This presses that
 * button for all of them, once A has been held. */
void game_cutscene_update(void)
{
    static Skip skip;
    const uint32_t self = g_ecx, in = word(PLAYER_INPUT), kind = MEM32(self + 0x74);
    uint32_t p, pad = in && MEM32(in) < 4 ? MEM32(in) : 0;
    uint8_t now, before, allowed;
    float t = 0;

    if (kind == 2) {                    /* a movie */
        p = word(self + 0x84);
        if (word(p))
            t = MEMF(p + 8);
    } else if ((p = word(self + 0x78)) != 0)
        t = MEMF(p + 0x23C);            /* played by the engine */

    if (!skip_now(&skip, t, in && kind != 1 && !MEM8(in + 4) && !MEM8(in + 5) ? skip_button(pad) : 0)) {
        sub_000D27F0();
        return;
    }
    fprintf(stderr, "[game] cutscene skipped at %.1f s (kind %u, the game %s it)\n", t, kind,
            MEM8(self + 0x88) ? "allows" : "does not offer");
    pad = PADS + pad * 0x78;
    now = MEM8(pad + 2 + ANALOG_SKIP);
    before = MEM8(pad + 0x14 + ANALOG_SKIP);
    allowed = MEM8(self + 0x88);
    MEM8(pad + 2 + ANALOG_SKIP) = 255;  /* pressed, for this one call */
    MEM8(pad + 0x14 + ANALOG_SKIP) = 0;
    MEM8(self + 0x88) = 1;
    sub_000D27F0();
    MEM8(pad + 2 + ANALOG_SKIP) = now;
    MEM8(pad + 0x14 + ANALOG_SKIP) = before;
    MEM8(self + 0x88) = allowed;
}

/* A movie screen has an event for any button and one for the end of the movie.
 * Where nothing listens to the first, holding A sends the second, and Start
 * pauses. */
void game_movie_update(void)
{
    static Skip skip;
    const uint32_t self = g_ecx, movie = word(self + 0xE0);
    const float t = word(movie) ? MEMF(movie + 8) : 0;
    int button = 0, start = 0, ours, b;
    uint32_t i;

    for (i = 0; i < 4; i++) {
        b = skip_button(i);
        button = b > button ? b : button;
        start |= pressed_now(i, PAD_START);
    }
    sub_00268C40();
    ours = movie && word(self + 0xE0) == movie && !MEM32(self + 0xD0) && MEM32(self + 0xC4);
    if (ours && (extras_pause_due() || start))
        menu_pause();
    if (skip_now(&skip, t, ours ? button : 0)) {
        fprintf(stderr, "[game] movie skipped at %.1f s\n", t);
        g_ecx = self + 0xC4;
        PUSH32(g_esp, 0x00268FFFu);     /* the return address the game's own call leaves */
        sub_00266970();
    }
}

/* ---- the camera ----------------------------------------------------------- */
#define PAD_RIGHT_Y     0x10

void sub_00036A60(void);

/* The right stick moving the camera. The game can turn its left and right
 * around; this turns its up and down around, for the camera alone. */
void game_camera_adjust(void)
{
    const uint32_t in = word(PLAYER_INPUT), pad = PADS + (in && MEM32(in) < 4 ? MEM32(in) : 0) * 0x78;
    const int16_t y = (int16_t)MEM16(pad + PAD_RIGHT_Y);

    if (g_settings.invert_camera_y)
        MEM16(pad + PAD_RIGHT_Y) = (uint16_t)(y == -32768 ? 32767 : -y);
    sub_00036A60();
    MEM16(pad + PAD_RIGHT_Y) = (uint16_t)y;
}

/* The game keeps its options in the save. Starting puts them back to what they
 * were made with, and loading a save to what they were when it was written, so a
 * change made since the last save was lost. Left and right for the camera is the
 * one players notice: it is kept in spyro.ini as well, and goes into the game when
 * it starts and into every save as it is loaded. */
#define PLAYER          0x003B5FA0u     /* what a save holds, as it is in memory */
#define PLAYER_INVERT_X 0x54u           /* a byte of it: cam_invertx */

void gen_0014B010(void);
void gen_0014B1B0(void);

static int s_options_ready, s_invert_x;

int game_camera_x_inverted(void)
{
    return s_options_ready ? MEM8(PLAYER + PLAYER_INVERT_X) != 0 : g_settings.invert_camera_x > 0;
}

static void keep_invert_x(int on)
{
    s_invert_x = on;
    if (g_settings.invert_camera_x != on) {
        g_settings.invert_camera_x = on;
        settings_set_int("InvertCameraX", on);
    }
}

void game_camera_x_invert(int on)
{
    keep_invert_x(on);
    if (s_options_ready)
        MEM8(PLAYER + PLAYER_INVERT_X) = (uint8_t)on;
}

/* Changed in the game's own menu. While ours is up the game stands still. */
void game_options_watch(void)
{
    if (s_options_ready && !menu_up() && game_camera_x_inverted() != s_invert_x)
        keep_invert_x(game_camera_x_inverted());
}

/* The game starts: the options as they are made. */
void sub_0014B010(void)
{
    gen_0014B010();
    if (g_settings.invert_camera_x >= 0)
        MEM8(PLAYER + PLAYER_INVERT_X) = (uint8_t)g_settings.invert_camera_x;
    s_options_ready = 1;
    s_invert_x = game_camera_x_inverted();
}

/* Load(save): the argument is copied over what is in memory. */
void sub_0014B1B0(void)
{
    const uint32_t save = MEM32(g_esp + 4);

    game_options_watch();
    if (save && g_settings.invert_camera_x >= 0)
        MEM8(save + PLAYER_INVERT_X) = (uint8_t)g_settings.invert_camera_x;
    gen_0014B1B0();
    s_invert_x = game_camera_x_inverted();
}

/* ---- more autosaves, and more places to come back to ----------------------
 * The levels are run by lines of script, each a few commands in a row, and
 * "send <message> <object>..." is how one makes something happen. Every section
 * of a level has a place to start from after loading, but only some of them
 * save; and dying goes back to the last checkpoint touched, which can be a long
 * way. The moments below are when a level itself says that something is done. */
#define SAVED_SECTION   0x003B6130u     /* the section a load starts from, as "swamp_01" */
#define CHECKPOINT      0x003B68C8u     /* CheckPoint::pCurrentCheckPoint */
#define CAMERAS         0x003B3454u     /* who has the camera; asked whether a scene is running */

#define CP_SPAWN_POS    0xECu           /* where it puts Spyro: x, y, z, w */
#define PROP_MATRIX     0x0Cu           /* of any object: three axes, then its position at 0x30 */

#define AT(va)          ((void *)XBOX_PTR(va))

typedef struct {
    const char *level;                  /* the section names start with this */
    const char *message;
    int id;                             /* the first object it is sent to */
    int save;                           /* the section to save, or 0: come back here after dying */
    const char *first;                  /* a line of script to run before saving */
} Moment;

static const Moment s_moments[] = {
    /* swamp */
    { "swamp_",  "CutsceneBegin",         469, 2, "task 26 1" },  /* the end of the tutorial path */
    { "swamp_",  "FunctionOn",           1344, 4 },  /* past the ambush */
    { "swamp_",  "FunctionOn",            426, 6 },  /* into the gem hall */
    { "swamp_",  "TeleportHeroToHere",    586, 0 },  /* the ambush won */
    { "swamp_",  "TeleportHeroToHere",    579, 0 },  /* the cave fight won */
    { "swamp_",  "Enable",               4331, 0 },  /* the second ambush won */
    { "swamp_",  "Enable",                313, 0 },  /* the two switches of the exit door */
    { "swamp_",  "TeleportHeroToHere",    581, 0 },  /* the pillar puzzle solved */
    { "swamp_",  "FunctionOn",           1036, 0 },  /* the growth fight won */
    /* ice */
    { "ice_",    "FunctionOn",           1687, 2 },  /* the first courtyards are clear */
    { "ice_",    "FunctionOn",            605, 6 },  /* the last arena */
    { "ice_",    "FunctionOff",          3967, 0 },  /* the bridge and its catapult */
    { "ice_",    "Shatter",              3934, 0 },  /* the second siege tower */
    { "ice_",    "functionoff",          2996, 0 },  /* a commander dead, the ice wall down */
    { "ice_",    "enable",               4692, 0 },  /* the captains' yard won */
    /* earth */
    { "Earth_",  "FunctionOn",            118, 2 },  /* past the rubble */
    { "Earth_",  "FunctionOn",            595, 3 },  /* the bridge */
    { "Earth_",  "FunctionOn",            107, 5 },  /* past the frozen river */
    { "Earth_",  "FunctionOff",          1034, 0 },  /* the first water wheel turns */
    { "Earth_",  "FunctionOff",          1035, 0 },  /* the second water wheel turns */
    { "Earth_",  "FunctionOff",          1036, 0 },  /* the third water wheel turns */
    { "Earth_",  "FunctionOff",          2133, 0 },  /* four boulders rolled, the bamboo gate opens */
    { "Earth_",  "FunctionOff",          4184, 0 },  /* the fight by the frozen river won */
    { "Earth_",  "FunctionOff",          4181, 0 },  /* a totem broken, its door opens */
    { "Earth_",  "FunctionOff",          4179, 0 },  /* the other totem, its door opens */
    { "Earth_",  "FunctionOff",          1041, 0 },  /* the enemy before the last doors dead */
    /* fire */
    { "fire_",   "FunctionOn",            129, 2 },  /* above the beetle nest */
    { "fire_",   "FunctionOn",            100, 4 },  /* into the mole cave */
    { "fire_",   "TriggerChildren",       111, 5 },  /* past the fire wall */
    { "fire_",   "FunctionOn",            542, 7 },  /* out of the slave camp */
    { "fire_",   "FunctionOff",          1427, 0 },  /* the enemy leader on the beach dead, fire wall down */
    { "fire_",   "FunctionOff",          1028, 0 },  /* the mole cave, its way out is clear */
    { "fire_",   "enable",                315, 0 },  /* the commander before the boss door dead */
    { "fire_",   "FunctionOff",          1661, 0 },  /* the commander in the caves dead, fire wall down */
    /* elec */
    { "elec_",   "FunctionOn",           3831, 2 },  /* past the first door */
    { "elec_",   "TriggerChildren",       410, 0 },  /* the first door west opens */
    { "elec_",   "Enable",                315, 0 },  /* the second portcullis beaten */
    { "elec_",   "FunctionOn",           1142, 0 },  /* the door to section 03 opens */
    { "elec_",   "FunctionOn",           2130, 0 },  /* door 1141 opens */
    { "elec_",   "FunctionOff",          3482, 0 },  /* the first electric fences are off */
    { "elec_",   "FunctionOff",           772, 0 },  /* the fence after section 04 is off */
    { "elec_",   "FunctionOn",           1143, 0 },  /* the door to section 04 opens */
    { "elec_",   "FunctionOff",          1791, 0 },  /* an electric wall is off */
    { "elec_",   "FunctionOff",          1793, 0 },  /* another electric wall is off */
};

void sub_0021D380(void);                /* CmdSend */
void sub_00220710(void);                /* runs a line of script */
void sub_0014DBE0(void);                /* Spyro::Update */
void sub_00029490(void);                /* a level's update */
void sub_00163720(void);                /* SpyroDeathState::SpawnUpdate */
void sub_00152130(void);                /* whether a scene has the camera */

#define SPYRO_STATES    0x5Cu           /* his state machine's states... */
#define SPYRO_STATE     0x60u           /* ...and the number of the one he is in */
#define ON_GROUND       1u              /* what a state says of itself; 2 in the air, 0 hurt or dying */
#define STILL_TIME      0.5f            /* seconds */
#define FRAME_TIME      0x0039F3C0u     /* seconds since the last frame */

static struct { uint32_t cp; int due, quiet; float still, y; } s_mark;  /* asked for, not yet set */
static struct { uint32_t cp; float pos[4], axes[12]; } s_back;      /* the last one set */

void game_script(const char *line)
{
    const uint32_t esp = g_esp, eax = g_eax, text = (g_esp - 64) & ~3u;
    const int fp = g_fp_top;

    snprintf((char *)XBOX_PTR(text), 64, "%s", line);
    g_esp = text;
    PUSH32(g_esp, text);
    PUSH32(g_esp, 0x0021D47Du);         /* a return address inside CmdSend */
    sub_00220710();
    g_esp = esp;
    g_fp_top = fp;
    g_eax = eax;
}

/* How far into its level a section is. They are played in order, but for the
 * forge's. */
static int place(const char *level, int section)
{
    static const char forge[] = "145967238";
    const char *at = section > 0 && section < 10 && !_stricmp(level, "fire_") ? strchr(forge, '0' + section) : NULL;

    return at ? (int)(at - forge) + 1 : section;
}

/* Saves a section with the command the levels themselves use, unless the player
 * is already further on: some of these places can be walked into again. */
static void autosave(const Moment *m)
{
    char line[32];

    if (place(m->level, m->save) <= place(m->level, atoi((const char *)XBOX_PTR(SAVED_SECTION) + strlen(m->level))))
        return;
    if (m->first)
        game_script(m->first);
    snprintf(line, sizeof line, "autosave %s%02d", m->level, m->save);
    fprintf(stderr, "[game] %s\n", line);
    game_script(line);
}

void game_send(void)
{
    const uint32_t argc = MEM32(g_esp + 4), argv = MEM32(g_esp + 8);
    char message[24] = "";
    uint32_t to[16], left[16], keep = 0;
    int id = 0;
    size_t i, n;

    if (argc > 2) {
        snprintf(message, sizeof message, "%s", (const char *)XBOX_PTR(MEM32(argv + 4)));
        id = atoi((const char *)XBOX_PTR(MEM32(argv + 8)));
    }
    /* leave out those that a reduced fight does without */
    for (i = 2; i < argc && i < sizeof to / sizeof *to; i++) {
        to[i] = MEM32(argv + 4 * i);
        if (!fights_skip(message, atoi((const char *)XBOX_PTR(to[i]))))
            left[keep++] = to[i];
    }
    if (argc > i || keep + 2 == i)
        sub_0021D380();
    else {
        MEM32(g_esp + 4) = keep + 2;
        for (n = 0; n < keep; n++)
            MEM32(argv + 8 + 4 * n) = left[n];
        sub_0021D380();
        for (n = 2; n < i; n++)
            MEM32(argv + 4 * n) = to[n];
    }
    for (i = 0; i < sizeof s_moments / sizeof *s_moments; i++) {
        const Moment *m = &s_moments[i];
        if (id != m->id || _stricmp(message, m->message)
            || _strnicmp((const char *)XBOX_PTR(SAVED_SECTION), m->level, strlen(m->level)))
            continue;
        if (!g_settings.extra_checkpoints)
            break;
        if (m->save)
            autosave(m);
        else {
            s_mark.cp = word(CHECKPOINT);
            s_mark.due = s_mark.cp != 0;
            s_mark.quiet = 0;
            s_mark.still = 0;
        }
        break;
    }
}

static int on_ground(uint32_t self)
{
    const uint32_t states = word(self + SPYRO_STATES), now = word(self + SPYRO_STATE);

    return states && now < 15 && word(word(states + now * 4) + 0xC) == ON_GROUND;
}

void sub_0014D480(void);                /* a place for the state below to fill in */
void sub_0016D750(void);                /* the states' change of state */
#define STATES          0x58u           /* of Spyro */
#define DYING           10u

static volatile LONG s_return;

int game_checkpoint_here(void)
{
    s_mark.cp = word(CHECKPOINT);
    s_mark.still = STILL_TIME;
    s_mark.quiet = 1;                   /* the menu says so */
    s_mark.due = s_mark.cp != 0;
    return s_mark.due;
}

int game_go_to_checkpoint(void)
{
    s_return = word(CHECKPOINT) != 0;
    return s_return;
}

/* The way back from dying, without the dying. */
static void go_to_checkpoint(uint32_t self)
{
    const uint32_t esp = g_esp, eax = g_eax, at = (g_esp - 1024) & ~15u;
    const int fp = g_fp_top;

    g_esp = at;
    g_ecx = at;
    PUSH32(g_esp, 0x0014DD00u);
    sub_0014D480();
    g_esp = at;
    PUSH32(g_esp, at);
    PUSH32(g_esp, DYING);
    PUSH32(g_esp, 0x0014DD00u);
    g_ecx = self + STATES;
    sub_0016D750();
    g_esp = esp;
    g_fp_top = fp;
    g_eax = eax;
}

int game_in_scene(void)
{
    const uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx, cameras = word(CAMERAS);
    int busy = 0;

    if (cameras) {
        g_ecx = cameras;
        PUSH32(g_esp, 0x0014DD00u);
        sub_00152130();
        busy = (g_eax & 0xFF) != 0;
    }
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
    return busy;
}

int game_scene_on(void)
{
    const uint32_t scenes = word(SCENES);

    /* Kind 1 plays behind the game: only the camera tells whether it is a scene.
     * The others go from 0, idle, through loading and playing to the end. */
    return game_in_scene() || (scenes && MEM32(scenes + 0x74) != 1 && (int32_t)MEM32(scenes + 0x24) > 0);
}

int game_in_play(void)
{
    const uint32_t state = word(GAME_STATE);
    return state && MEM32(state) == IN_GAME && !MEM8(PAUSED) && !game_scene_on();
}

/* A frame of the game in a level. This is where Start opens the pause menu. In
 * a scene it would do so in some and nothing in others, so there the whole game
 * is stopped instead, the way the settings menu does it. The same goes for the
 * moments around a scene in which the game refuses to pause. */
void game_level_update(void)
{
    const uint32_t in = word(PLAYER_INPUT);
    const int start = in && MEM32(in) < 4 && pressed_now(MEM32(in), PAD_START);
    uint16_t held[4];
    uint32_t i;

    if (MEM8(PAUSED) || (!game_scene_on() && !MEM8(NO_PAUSE))) {
        sub_00029490();
        return;
    }
    if (extras_pause_due() || start)
        menu_pause();
    for (i = 0; i < 4; i++) {
        held[i] = MEM16(PADS + i * 0x78) & PAD_START;
        MEM16(PADS + i * 0x78) &= ~PAD_START;
    }
    sub_00029490();
    for (i = 0; i < 4; i++)
        MEM16(PADS + i * 0x78) |= held[i];
}

/* Every frame of Spyro's. A moment often comes with Spyro in the air, a scene
 * to watch or a jump to another place, so the spot is taken once he has stood
 * at one height for half a second with the player in control. */
void game_spyro_update(void)
{
    const uint32_t self = g_ecx;
    uint32_t m;
    int busy;

    sub_0014DBE0();
    if (InterlockedExchange(&s_return, 0))
        go_to_checkpoint(self);
    extras_spyro_update();
    if (!s_mark.due)
        return;
    if (word(CHECKPOINT) != s_mark.cp) {        /* touched another: that one is newer */
        s_mark.due = 0;
        return;
    }
    busy = game_in_scene();
    m = word(self + PROP_MATRIX);
    if (busy || !m || word(word(GAME_STATE)) != IN_GAME || !on_ground(self) || MEMF(m + 0x34) - s_mark.y > 1.0f
        || MEMF(m + 0x34) - s_mark.y < -1.0f) {
        s_mark.still = 0;
        s_mark.y = m ? MEMF(m + 0x34) : 0;
        return;
    }
    s_mark.still += MEMF(FRAME_TIME);
    if (s_mark.still < STILL_TIME)
        return;
    s_mark.due = 0;
    if (g_settings.checkpoint_notes && !s_mark.quiet)
        menu_note("Checkpoint reached");
    s_back.cp = s_mark.cp;
    memcpy(s_back.axes, AT(m), sizeof s_back.axes);
    memcpy(s_back.pos, AT(m + 0x30), sizeof s_back.pos);
    memcpy(AT(s_back.cp + CP_SPAWN_POS), s_back.pos, sizeof s_back.pos);
    fprintf(stderr, "[game] dying now comes back to %.0f %.0f %.0f\n", s_back.pos[0], s_back.pos[1], s_back.pos[2]);
}

/* Coming back at the checkpoint, facing the way the checkpoint does. For a spot
 * of ours that is the way Spyro faced there. */
void game_respawn(void)
{
    const uint32_t self = g_ecx, cp = word(CHECKPOINT), m = cp ? word(cp + PROP_MATRIX) : 0;
    float axes[12];
    const int ours = m && cp == s_back.cp && !memcmp(AT(cp + CP_SPAWN_POS), s_back.pos, sizeof s_back.pos);

    if (ours) {
        memcpy(axes, AT(m), sizeof axes);
        memcpy(AT(m), s_back.axes, sizeof axes);
    }
    g_ecx = self;
    sub_00163720();
    if (ours)
        memcpy(AT(m), axes, sizeof axes);
}
