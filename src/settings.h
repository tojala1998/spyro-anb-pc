/*
 * spyro.ini, beside the .exe: the player's settings.
 *
 * Read once at startup, before the window and the input layer come up. A
 * missing file is written with the defaults and a comment per key, so there
 * is always one to edit. Environment variables of the same meaning
 * (RECOMP_GPU_SCALE, RECOMP_MKB) still win, for test runs.
 */
#ifndef SPYRO_SETTINGS_H
#define SPYRO_SETTINGS_H

/* How the game sits on the screen. Exclusive takes the monitor over; borderless
 * is a window that covers it. */
enum { DISPLAY_WINDOWED, DISPLAY_BORDERLESS, DISPLAY_EXCLUSIVE, DISPLAY_COUNT };
/* The spyro.ini spelling ("Windowed", "Borderless", "Exclusive"). */
const char *settings_display_name(int mode);

/* The render resolutions on offer, by height; the first, 0, is Auto. */
#define SETTINGS_RESOLUTIONS 7
extern const int g_render_heights[SETTINGS_RESOLUTIONS];
/* The pixels a RenderResolution draws, for a picture of this shape (width by
 * height). Auto fills a screen or window of area_w x area_h. */
void settings_render_size(int height, float shape, int area_w, int area_h, int *w, int *h);
/* The picture's shape: the screen's or window's own, or always 16:9. */
enum { ASPECT_FIT, ASPECT_16_9, ASPECT_COUNT };
#define WIDE (16.0f / 9.0f)

/* The performance overlay, each level adding to the one before, and its corner. */
enum { OVERLAY_OFF, OVERLAY_FPS, OVERLAY_FRAME_TIMES, OVERLAY_GRAPH, OVERLAY_BREAKDOWN, OVERLAY_FULL, OVERLAY_COUNT };
enum { CORNER_TOP_LEFT, CORNER_TOP_RIGHT, CORNER_BOTTOM_LEFT, CORNER_BOTTOM_RIGHT, CORNER_COUNT };
const char *settings_overlay_name(int level);
const char *settings_corner_name(int corner);

/* Off tears; On waits for the monitor; VRR is for G-Sync and FreeSync; Even
 * shows every frame for the same whole number of the monitor's refreshes. */
enum { VSYNC_OFF, VSYNC_ON, VSYNC_VRR, VSYNC_EVEN, VSYNC_COUNT };
const char *settings_vsync_name(int mode);
#define FRAME_RATE_MIN 30
#define FRAME_RATE_MAX 500
#define FRAME_RATE_MONITOR (-2)
void settings_set_frame_rate(int rate);
/* Whether the game may run at another rate than the original's. */
int settings_frame_rate_unlocked(void);

/* While the player is in another window: the game goes on, goes on silently, or
 * pauses. */
enum { AWAY_PLAY, AWAY_MUTE, AWAY_PAUSE, AWAY_COUNT };
const char *settings_away_name(int what);
/* What hits take from Spyro. The game's own is the first. */
enum { DAMAGE_NORMAL, DAMAGE_QUARTER, DAMAGE_HALF, DAMAGE_MORE, DAMAGE_DOUBLE, DAMAGE_COUNT };
const char *settings_damage_name(int damage);
#define FIELD_OF_VIEW_MAX 40
/* Darker creases and corners. Medium works at half the render resolution. */
enum { OCCLUSION_OFF, OCCLUSION_MEDIUM, OCCLUSION_HIGH, OCCLUSION_COUNT };
const char *settings_occlusion_name(int level);
#define GLOW_MAX 100

typedef struct {
    int display_mode;       /* DISPLAY_* */
    int last_full;          /* the fullscreen DISPLAY_* that F11 goes back to */
    int monitor;            /* the display the game was last on, 0 = the main one */
    int window_width;       /* client area while windowed */
    int window_height;
    int render_height;      /* lines the game is drawn with; 0 = the screen's or window's */
    int frame_rate;         /* 0 the original's, -1 no limit, FRAME_RATE_MONITOR, or frames per second */
    int vsync;              /* VSYNC_* */
    int field_of_view;      /* degrees added to the camera's own, 0 to FIELD_OF_VIEW_MAX */
    int texture_filter;     /* anisotropy: 2, 4, 8 or 16, or 0 for the game's own */
    int antialiasing;       /* SMAA on the edges */
    int sharp_scaling;      /* a better filter from the render resolution to the window's */
    int sharpness;          /* percent, 0 to 100 */
    int glow;               /* light spilling from bright things, percent, 0 to GLOW_MAX */
    int occlusion;          /* OCCLUSION_* */
    int widescreen;         /* the game's own 16:9 mode */
    int aspect;             /* ASPECT_*, in that mode */
    int keyboard_mouse;     /* keyboard and mouse act as player 1 */
    int button_prompts;     /* PROMPTS_*: which controller's buttons the prompts show */
    int overlay;            /* OVERLAY_*: the performance numbers on screen */
    int overlay_corner;     /* CORNER_* */
    int hide_hud;           /* no health and magic on screen */
    int checkpoint_notes;   /* say so when one of the extra checkpoints is reached */
    int when_away;          /* AWAY_* */
    int damage;             /* DAMAGE_* */
    int reduced_enemies;    /* fewer come in the long fights (fights.h) */
    int weaker_enemies;     /* the tough ones have less health and armour */
    int light_bar;          /* a PlayStation controller's shows the breath in use */
    int invert_camera_y;    /* pushing the right stick up looks the other way */
    int sound_volume;       /* the game's own options, percent; -1: never set, as the save has it */
    int music_volume;
    int subtitles;          /* and 0 or 1 */
    int skip_cutscenes;     /* Start ends any cutscene */
    int extra_checkpoints;  /* more autosaves, and more places to come back to after dying */
    int skip_intros;        /* straight to the title screen, no logo movies */
    int language;           /* LANG_*: the game's text language */
    int pal;                /* report a European (PAL, 60 Hz) console */
    int log;                /* write spyro.log beside the game */
} SpyroSettings;

extern SpyroSettings g_settings;

/* The languages the game's data has a Translations.<name>.txt for. Auto
 * follows Windows' display language and falls back to English. */
enum { LANGUAGE_AUTO, LANGUAGE_ENGLISH, LANGUAGE_FRENCH, LANGUAGE_SPANISH,
       LANGUAGE_GERMAN, LANGUAGE_ITALIAN, LANGUAGE_DUTCH, LANGUAGE_COUNT };
/* The spyro.ini spelling of a LANGUAGE_* ("Auto", "English", ...). */
const char *settings_language_name(int language);
/* LANGUAGE_AUTO resolved to the language it stands for. */
int settings_language_resolve(int language);

/* Button prompts for a controller: Auto shows PlayStation buttons while a
 * Sony controller is connected, Switch buttons for a Nintendo one, and Xbox
 * buttons for any other. */
enum { PROMPTS_AUTO, PROMPTS_XBOX, PROMPTS_PLAYSTATION, PROMPTS_SWITCH, PROMPTS_COUNT };
const char *settings_prompts_name(int prompts);

void settings_load(void);
/* Writes one key back to the file, keeping everything else in it. */
void settings_set_int(const char *key, int value);
void settings_set_str(const char *key, const char *value);

/* mkb.ini, the keyboard and mouse layout beside the .exe: written with the
 * game's layout when missing, and read by the runtime's input layer. */
void settings_ensure_mkb(void);
void settings_set_mkb(const char *key, const char *value);
double settings_get_mkb(const char *key, double dflt);

/* controller.ini, the PlayStation button layout, written with the one above. */
void settings_set_pad(const char *button, const char *value);
/* What a fresh controller.ini maps a button to. Returns 0 when it has none. */
int settings_default_pad(const char *button, char *out, size_t cap);

#endif
