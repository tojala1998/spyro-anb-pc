/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See save_settings.h.
 *
 * The game keeps its options in the save, and writes that only at its autosaves:
 * loading brought back what they were then, and a change made since was lost. Here
 * SaveSettings.ini has the last word. The port's own settings of the kind stay in
 * the files they are read from (spyro.ini, mkb.ini, controller.ini), which hold
 * those of the save played last, so that editing one still works; loading another
 * save writes that one's into them.
 *
 * A new game starts with the original's controls and what the port adds to them,
 * whatever the other saves have. */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp/gen/recomp_types.h"
#include "dev.h"
#include "fight_saves.h"
#include "hid_sony.h"
#include "save_settings.h"
#include "settings.h"
#include "setup.h"

#define PLAYER          0x003B5FA0u     /* what a save holds, as it is in memory */
#define OPT_SLOWMO      0x40u           /* in it: floats, 0 to 1 */
#define OPT_SOUND       0x44u
#define OPT_MUSIC       0x48u
#define OPT_SUBTITLES   0x50u           /* and bytes */
#define OPT_VIBRATION   0x52u
#define OPT_FLIGHT      0x53u
#define OPT_CAMERA_X    0x54u

#define GAME_STATE      0x003B33F4u
#define STATE_MENU      5u              /* the title screen's menus */
#define STATE_IN_GAME   7u
#define LOADING_SLOT    0x0039EB68u     /* picked on the load screen: 0 to 2 */
#define AUTOSAVE_CARD   0x003BA910u     /* set once there is a slot to save to, */
#define AUTOSAVE_SLOT   0x0039EA64u     /* which is this one */

#define SLOTS           3
#define PADS_MAX        32
#define SETTLE_MS       100             /* a slider being held, or controller.ini written line by line */

typedef struct {
    int slowmo;                         /* percent */
    int vibration, flight, camera_x, camera_y;
    int mouse_speed, mouse_invert;
    int npads;                          /* 0: no layout known */
    DWORD pads[PADS_MAX];
} Set;

void gen_0014B010(void);
void gen_0014B1B0(void);

static SRWLOCK s_lock = SRWLOCK_INIT;
#define OLDER       SLOTS               /* after the slots: what saves from before the file were played with */

static Set s_sets[SLOTS + 1], s_now;        /* as the file has them; and in the game, last looked */
static Set s_new;                       /* a new game's */
static int s_found;                     /* there is a file: some game has been played before */
static int s_have[SLOTS + 1], s_read;
static int s_last;                      /* the slot played last, from 1; 0: a game that isn't saved */
static int s_slot;                      /* the one being played */
static volatile LONG s_ready;
static int s_started;                   /* the game has made its options */
static int s_dirty;
static DWORD s_changed;

/* ---- the file ------------------------------------------------------------ */
static const char *path(void)
{
    static char p[MAX_PATH * 3];
    wchar_t dir[MAX_PATH], file[MAX_PATH];

    if (!p[0] && setup_saves_dir(dir)) {
        _snwprintf_s(file, MAX_PATH, _TRUNCATE, L"%ls\\SaveSettings.ini", dir);
        if (!WideCharToMultiByte(CP_ACP, 0, file, -1, p, sizeof p, NULL, NULL))
            p[0] = 0;
    }
    return p;
}

/* "Cross, L1" or "None", as controller.ini has it. */
static void targets_text(DWORD map, char *out, size_t cap)
{
    int i;
    size_t n = 0;

    out[0] = 0;
    for (i = 0; i < sony_target_count(); i++)
        if ((map >> i & 1) && n < cap)
            n += (size_t)snprintf(out + n, cap - n, "%s%s", n ? ", " : "", sony_button_name(i));
    if (!n)
        snprintf(out, cap, "None");
}

static DWORD targets_read(char *text)
{
    DWORD map = 0;
    char *tok, *ctx = NULL;
    int i;

    for (tok = strtok_s(text, ", \t\r\n", &ctx); tok; tok = strtok_s(NULL, ", \t\r\n", &ctx))
        for (i = 0; i < sony_target_count(); i++)
            if (!_stricmp(tok, sony_button_name(i)))
                map |= 1u << i;
    return map;
}

static void read_line(Set *s, const char *key, char *value)
{
    static const struct { const char *key; size_t at; } K[] = {
        { "SlowMotion", offsetof(Set, slowmo) }, { "Vibration", offsetof(Set, vibration) },
        { "InvertFlight", offsetof(Set, flight) }, { "InvertCameraX", offsetof(Set, camera_x) },
        { "InvertCameraY", offsetof(Set, camera_y) }, { "MouseSpeed", offsetof(Set, mouse_speed) },
        { "InvertMouse", offsetof(Set, mouse_invert) },
    };
    int i;

    for (i = 0; i < (int)(sizeof K / sizeof *K); i++)
        if (!_stricmp(key, K[i].key)) {
            *(int *)((char *)s + K[i].at) = atoi(value);
            return;
        }
    for (i = 0; i < PADS_MAX && sony_button_name(i); i++)
        if (!_stricmp(key, sony_button_name(i))) {
            s->pads[i] = targets_read(value);
            s->npads = s->npads > i + 1 ? s->npads : i + 1;
        }
}

static void read_file(void)
{
    char line[256], key[64], *eq;
    FILE *f;
    int in = 0;

    if (s_read)
        return;
    s_read = 1;
    f = fopen(path(), "r");
    if (!f)
        return;
    s_found = 1;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '[') {
            if (!strncmp(line, "[Older saves]", 13))
                in = OLDER + 1;
            else if (sscanf(line, "[Game %d]", &in) != 1 || in < 1 || in > SLOTS)
                in = 0;
            if (in) {
                Set *s = &s_sets[in - 1];
                memset(s, 0, sizeof *s);
                s->slowmo = -1;                 /* a line that is missing: as the save has it */
                s->vibration = s->flight = s->camera_x = s->camera_y = s->mouse_speed = s->mouse_invert = -1;
                s_have[in - 1] = 1;
            }
            continue;
        }
        eq = strchr(line, '=');
        if (!eq || sscanf(line, " %63[A-Za-z0-9]", key) != 1)
            continue;
        if (in)
            read_line(&s_sets[in - 1], key, eq + 1);
        else if (!_stricmp(key, "Last"))
            s_last = atoi(eq + 1);
    }
    fclose(f);
    if (s_last < 0 || s_last > SLOTS || (s_last && !s_have[s_last - 1]))
        s_last = 0;
}

/* Beside the old one first: a game that dies halfway leaves that. */
static void write_file(void)
{
    char half[MAX_PATH * 3 + 8], text[256];
    FILE *f;
    int i, k, ok;

    snprintf(half, sizeof half, "%s.new", path());
    f = path()[0] ? fopen(half, "w") : NULL;
    if (!f)
        return;
    fprintf(f, "; The camera and controls of each save. The game writes this as they change;\n"
               "; change them in the game, once the save is loaded.\n"
               "Last = %d\n", s_last);
    for (i = 0; i <= OLDER; i++) {
        const Set *s = &s_sets[i];
        if (!s_have[i])
            continue;
        if (i == OLDER)
            fprintf(f, "\n; for a save from before this file, the first time it is loaded\n[Older saves]\n");
        else
            fprintf(f, "\n[Game %d]\n", i + 1);
        fprintf(f, "InvertCameraX = %d\nInvertCameraY = %d\nInvertFlight = %d\nVibration = %d\nSlowMotion = %d\n"
                   "MouseSpeed = %d\nInvertMouse = %d\n", s->camera_x, s->camera_y, s->flight, s->vibration, s->slowmo,
                s->mouse_speed, s->mouse_invert);
        for (k = 0; k < s->npads; k++) {
            targets_text(s->pads[k], text, sizeof text);
            fprintf(f, "%s = %s\n", sony_button_name(k), text);
        }
    }
    ok = !ferror(f);
    if (fclose(f) || !ok || !MoveFileExA(half, path(), MOVEFILE_REPLACE_EXISTING))
        fprintf(stderr, "[settings] SaveSettings.ini could not be written\n");
}

/* ---- the game's and the port's ------------------------------------------- */
static int percent(uint32_t va)
{
    return (int)floorf(MEMF(va) * 100 + 0.5f);
}

static void set_percent(uint32_t va, int v)
{
    if (v >= 0 && v <= 100 && percent(va) != v)
        MEMF(va) = v / 100.0f;
}

static void set_flag(uint32_t va, int v)
{
    if (v >= 0)
        MEM8(va) = (uint8_t)(v != 0);
}

/* As it is now. A layout no controller.ini has been read for stays what it was. */
static void look(Set *s)
{
    int i;

    s->slowmo = percent(PLAYER + OPT_SLOWMO);
    s->vibration = MEM8(PLAYER + OPT_VIBRATION) != 0;
    s->flight = MEM8(PLAYER + OPT_FLIGHT) != 0;
    s->camera_x = MEM8(PLAYER + OPT_CAMERA_X) != 0;
    s->camera_y = g_settings.invert_camera_y != 0;
    menu_mouse_get(&s->mouse_speed, &s->mouse_invert);
    if (sony_map_version()) {
        for (i = 0; i < PADS_MAX && sony_button_name(i); i++)
            s->pads[i] = sony_map_get(i);
        s->npads = i;
    }
}

/* The options of a save, in the game or in what is about to be copied into it. */
static void put_game(uint32_t player, const Set *s)
{
    set_percent(player + OPT_SLOWMO, s->slowmo);
    set_flag(player + OPT_VIBRATION, s->vibration);
    set_flag(player + OPT_FLIGHT, s->flight);
    set_flag(player + OPT_CAMERA_X, s->camera_x);
}

static void put_port(const Set *s)
{
    int i, speed, invert;
    char text[256];

    if (s->camera_y >= 0 && s->camera_y != (g_settings.invert_camera_y != 0)) {
        g_settings.invert_camera_y = s->camera_y != 0;
        settings_set_int("InvertCameraY", g_settings.invert_camera_y);
    }
    menu_mouse_get(&speed, &invert);
    menu_mouse_set(s->mouse_speed > 0 ? s->mouse_speed : speed, s->mouse_invert >= 0 ? s->mouse_invert : invert);
    for (i = 0; i < s->npads && sony_map_version(); i++)
        if (sony_map_get(i) != s->pads[i]) {
            sony_map_set(i, s->pads[i]);
            targets_text(s->pads[i], text, sizeof text);
            settings_set_pad(sony_button_name(i), text);
        }
}

/* The game's options as it has just made them, and the port's own defaults. */
static void look_new(void)
{
    char to[64];
    int i;

    look(&s_new);
    s_new.camera_y = 0;
    s_new.mouse_speed = 10;
    s_new.mouse_invert = 0;
    s_new.npads = 0;
    for (i = 0; i < PADS_MAX && sony_button_name(i); i++) {
        s_new.pads[i] = settings_default_pad(sony_button_name(i), to, sizeof to) ? targets_read(to) : 0;
        s_new.npads = i + 1;
    }
}

/* Sound and subtitles, for every save alike. Until they have been set once, those
 * of the save count. */
static void put_shared(uint32_t player)
{
    set_percent(player + OPT_SOUND, g_settings.sound_volume);
    set_percent(player + OPT_MUSIC, g_settings.music_volume);
    set_flag(player + OPT_SUBTITLES, g_settings.subtitles);
}

enum { SHARED_LOOK, SHARED_CHANGED, SHARED_ALL };

/* Those that have changed since the last look go into spyro.ini, or all of them. */
static void keep_shared(int which)
{
    static int seen[3];
    const int now[] = { percent(PLAYER + OPT_SOUND), percent(PLAYER + OPT_MUSIC), MEM8(PLAYER + OPT_SUBTITLES) != 0 };
    int *const kept[] = { &g_settings.sound_volume, &g_settings.music_volume, &g_settings.subtitles };
    static const char *const KEYS[] = { "SoundVolume", "MusicVolume", "Subtitles" };
    int i;

    for (i = 0; i < 3; i++) {
        if ((which == SHARED_ALL || (which == SHARED_CHANGED && now[i] != seen[i])) && *kept[i] != now[i]) {
            *kept[i] = now[i];
            settings_set_int(KEYS[i], now[i]);
        }
        seen[i] = now[i];
    }
}

/* Before the first game with this file: what the port has now is what the saves
 * there are were played with. They have the game's own options themselves. */
static void keep_older(void)
{
    Set *s = &s_sets[OLDER];

    if (s_found)
        return;
    look(s);
    s->slowmo = s->vibration = s->flight = s->camera_x = -1;
    s_have[OLDER] = 1;
}

/* Playing this slot from here on, with the settings there are. */
static void play(int slot)
{
    s_slot = s_last = slot;
    look(&s_now);
    if (slot) {
        if (!s_now.npads && s_have[slot - 1]) {
            memcpy(s_now.pads, s_sets[slot - 1].pads, sizeof s_now.pads);
            s_now.npads = s_sets[slot - 1].npads;
        }
        s_sets[slot - 1] = s_now;
        s_have[slot - 1] = 1;
    }
    write_file();
    s_found = 1;
    s_dirty = 0;
    fprintf(stderr, "[settings] those of %s\n", slot == 1 ? "game 1" : slot == 2 ? "game 2" : slot ? "game 3" : "a game that isn't saved");
}

/* ---- as the game goes ---------------------------------------------------- */
/* The game starts: its options as they are made. */
void sub_0014B010(void)
{
    gen_0014B010();
    AcquireSRWLockExclusive(&s_lock);
    read_file();
    look_new();
    put_shared(PLAYER);
    keep_shared(SHARED_LOOK);
    s_started = 1;
    ReleaseSRWLockExclusive(&s_lock);
}

/* Load(save): the argument is copied over what is in memory. */
void sub_0014B1B0(void)
{
    const uint32_t save = MEM32(g_esp + 4), slot = MEM32(LOADING_SLOT);
    const int known = slot < SLOTS;
    int had;

    AcquireSRWLockExclusive(&s_lock);
    read_file();
    had = known && s_have[slot];
    keep_older();
    if (save) {
        put_shared(save);
        if (had)
            put_game(save, &s_sets[slot]);
    }
    if (had && s_last != (int)slot + 1)
        put_port(&s_sets[slot]);        /* else the files have them, with what was edited since */
    else if (!had && s_have[OLDER])
        put_port(&s_sets[OLDER]);
    ReleaseSRWLockExclusive(&s_lock);

    fight_loading(save, known ? (int)slot : -1);
    gen_0014B1B0();

    AcquireSRWLockExclusive(&s_lock);
    keep_shared(SHARED_ALL);
    play(known ? (int)slot + 1 : 0);
    InterlockedExchange(&s_ready, 1);
    ReleaseSRWLockExclusive(&s_lock);
}

int save_settings_ready(void)
{
    return s_ready != 0;
}

void save_settings_watch(void)
{
    static uint32_t was;
    const uint32_t at = MEM32(GAME_STATE), state = at ? MEM32(at) : 0;
    const int slot = MEM32(AUTOSAVE_CARD) && MEM32(AUTOSAVE_SLOT) < SLOTS ? (int)MEM32(AUTOSAVE_SLOT) + 1 : 0;
    Set now;

    if (!s_started)
        return;
    AcquireSRWLockExclusive(&s_lock);
    keep_shared(SHARED_CHANGED);
    if (state == STATE_MENU && was != STATE_MENU) {
        if (s_dirty && s_ready && s_slot) {
            s_sets[s_slot - 1] = s_now;
            write_file();
        }
        s_dirty = 0;
        InterlockedExchange(&s_ready, 0);       /* back at the title screen */
    }
    was = state;
    if (!s_ready && state == STATE_IN_GAME) {   /* a new game */
        keep_older();
        if (!dev_jumped()) {
            put_game(PLAYER, &s_new);
            put_port(&s_new);
        } else if (s_last)                      /* a look around a level, as in the game played last */
            put_game(PLAYER, &s_sets[s_last - 1]);
        play(slot);
        InterlockedExchange(&s_ready, 1);
    } else if (s_ready && slot && slot != s_slot && state == STATE_IN_GAME)
        play(slot);                             /* it has only now been given a slot */
    if (s_ready) {
        now = s_now;
        look(&now);
        if (memcmp(&now, &s_now, sizeof now)) {
            s_now = now;
            s_dirty = 1;
            s_changed = GetTickCount();
        } else if (s_dirty && GetTickCount() - s_changed >= SETTLE_MS) {
            s_dirty = 0;
            if (s_slot) {
                s_sets[s_slot - 1] = s_now;
                write_file();
            }
        }
    }
    ReleaseSRWLockExclusive(&s_lock);
}

int save_camera_x_inverted(void)
{
    return s_started && MEM8(PLAYER + OPT_CAMERA_X) != 0;
}

void save_camera_x_invert(int on)
{
    if (s_started)
        MEM8(PLAYER + OPT_CAMERA_X) = (uint8_t)(on != 0);
}

/* ---- the game's Options screen --------------------------------------------- */
#define GROUP       0xCCu               /* the screen's entries */
#define RET         0x00026030u
enum { UI_SHOW = 2, UI_HIDE = 3, UI_ENABLE = 4, UI_DISABLE = 5 };

void sub_002309A0(void);
void sub_002656D0(void);                /* an entry by its name */
void sub_001EED80(void);                /* tells it something */

static uint32_t call(void (*fn)(void), uint32_t self, uint32_t arg)
{
    const uint32_t esp = g_esp;
    const int fp = g_fp_top;

    g_ecx = self;
    PUSH32(g_esp, arg);
    PUSH32(g_esp, RET);
    fn();
    g_esp = esp;
    g_fp_top = fp;
    return g_eax;
}

/* Those of a save are only there once one is loaded. They are the last four, so
 * nothing is left standing below a gap. The game hides entries the same way. */
void game_options_shown(void)
{
    static const char *const NAMES[] = { "Vibration", "InvertY", "InvertX", "SlowMoChance" };
    const uint32_t screen = g_ecx, group = MEM32(screen + GROUP);
    const int ready = save_settings_ready();
    uint32_t esp, eax, entry;
    int i;

    sub_002309A0();
    if (!group)
        return;
    esp = g_esp;
    eax = g_eax;
    g_esp = (esp - 64) & ~3u;
    for (i = 0; i < 4; i++) {
        const uint32_t name = g_esp;
        strcpy((char *)XBOX_PTR(name), NAMES[i]);
        g_esp = name - 16;
        entry = call(sub_002656D0, group, name);
        if (entry) {
            call(sub_001EED80, entry, ready ? UI_ENABLE : UI_DISABLE);
            call(sub_001EED80, entry, ready ? UI_SHOW : UI_HIDE);
        }
        g_esp = name;
    }
    g_esp = esp;
    g_eax = eax;
}
