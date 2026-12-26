/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/*
 * What the port draws over the game: the settings menu (F1, or L3 and R3
 * together), the quit prompt (the PS button, or the menu's last tab) and the
 * performance overlay.
 *
 * Drawn with RmlUi (MIT) through its own Direct3D 11 renderer, the way the
 * Demon's Souls port Soulbrandt does its menu; the layout and code here are
 * this port's own. The look is res/ui/menu.rcss.
 *
 * Whatever can change while the game runs does so at once. The rest is read by
 * the game only as it starts, and says "(require restart)". Every change is
 * saved to spyro.ini, mkb.ini or controller.ini as it is made.
 *
 * The menu reads the controller's own buttons, before any remapping, so a
 * layout that turns Cross off can still be put right from here. The game goes
 * on running behind it but sees a controller at rest (xbox_InputOverlay).
 *
 * Everything here runs on the render thread, which also owns the window. RmlUi
 * starts the first time any of the three is wanted.
 */
#include <windows.h>

#include <xinput.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <RmlUi/Core.h>
#include "RmlUi_Renderer_DX11.h"

#include "backup.h"
#include "dev.h"
#include "extras.h"
#include "game_link.h"
#include "menu.h"
#include "perf.h"
#include "prompts.h"
#include "save_settings.h"
extern "C" {
#include "hid_sony.h"
#include "mkb_input.h"
#include "settings.h"
#include "setup.h"
}

using Rml::String;
using Rml::CreateString;

namespace {

/* ---- the settings ------------------------------------------------------ */
enum { TAB_DISPLAY, TAB_INTERFACE, TAB_GAME, TAB_CONTROLS, TAB_BUTTONS, TAB_DEV, TAB_QUIT, TAB_COUNT };
const char *const TABS[TAB_COUNT] = { "Display", "Interface", "Game", "Controls", "Buttons", "Developer", "Save &amp; Quit" };

/* LIVE applies as it is changed. RESTART does not until the next start.
 * MAYBE is for one nobody has been able to check. */
enum When { LIVE, RESTART, MAYBE };
const char *const WHEN[] = { "", "(require restart)", "(may require restart)" };

/* CHOICE lists its choices beside the description; PICK has too many, or ones
 * that say nothing new (On, Off). Both open as a dropdown. */
enum Kind { CHOICE, PICK, SLIDER, ACTION };

struct Item {
    int tab;
    String label, help;
    When when;
    int count;                      /* choices; 0 for an ACTION */
    int (*get)(int arg);            /* the current choice */
    void (*set)(int arg, int v);
    String (*text)(int arg, int v); /* a choice in words */
    int arg;
    Kind kind;
    bool (*shown)() = nullptr;      /* a row that comes and goes */
    const char *(*about)(int v) = nullptr;  /* a few words on a CHOICE's choice */
};

SpyroSettings s_start;              /* as the game was started with */
double s_speed;
int s_invert;
int s_nbuttons;
String s_button_text;

void save_flag(int *v, const char *key, int n)
{
    *v = n;
    settings_set_int(key, n);
}

String on_off(int, int v) { return v ? "On" : "Off"; }

/* 16:9, 16:10, 21:9 and 32:9. Those no monitor has room for are left out (add_items). */
const int ALL_SIZES[][2] = {
    { 1280, 720 }, { 1280, 800 }, { 1600, 900 }, { 1680, 1050 }, { 1920, 1080 }, { 1920, 1200 }, { 2560, 1080 },
    { 2560, 1440 }, { 2560, 1600 }, { 3440, 1440 }, { 3840, 1600 }, { 3840, 2160 }, { 5120, 1440 }, { 5120, 2160 },
};
int SIZES[sizeof ALL_SIZES / sizeof *ALL_SIZES][2], NSIZES;

int size_get(int)
{
    for (int i = 0; i < NSIZES; i++)
        if (SIZES[i][0] == g_settings.window_width && SIZES[i][1] == g_settings.window_height)
            return i;
    return -1;                      /* a size of the player's own */
}

void size_set(int, int v)
{
    g_settings.window_width = SIZES[v][0];
    g_settings.window_height = SIZES[v][1];
    settings_set_int("WindowWidth", g_settings.window_width);
    settings_set_int("WindowHeight", g_settings.window_height);
    gpu_apply_window();
}

String size_text(int, int v)
{
    if (v < 0)
        return CreateString("%d × %d", g_settings.window_width, g_settings.window_height);
    return CreateString("%d × %d", SIZES[v][0], SIZES[v][1]);
}

String monitor_text(int, int v)
{
    int w, h;
    if (!gpu_monitor_size(v, &w, &h))
        return CreateString("Monitor %d", v);
    return CreateString(v ? "Monitor %d (%d × %d)" : "Monitor %d, main (%d × %d)", v, w, h);
}

/* The frame rates on offer. The last row is a number of the player's own. */
const int RATES[] = { FRAME_RATE_MONITOR, 0, 60, 75, 90, 100, 120, 144, 165, 240, -1 };
const int RATE_CUSTOM = (int)(sizeof RATES / sizeof *RATES), RATE_COUNT = RATE_CUSTOM + 1;
bool s_custom_rate;

int rate_index(int rate)
{
    for (int i = 0; i < RATE_CUSTOM; i++)
        if (RATES[i] == rate)
            return i;
    return -1;
}

int rate_get(int) { return s_custom_rate ? RATE_CUSTOM : rate_index(g_settings.frame_rate); }

void rate_set(int, int v)
{
    s_custom_rate = v == RATE_CUSTOM;
    if (!s_custom_rate)
        settings_set_frame_rate(RATES[v]);
    else if (g_settings.frame_rate <= 0)
        settings_set_frame_rate(60);
}

String rate_text(int, int v)
{
    return v == RATE_CUSTOM ? "Custom" : RATES[v] == FRAME_RATE_MONITOR ? CreateString("Match monitor (%d)", (int)(gpu_refresh_rate() + 0.5))
         : !RATES[v] ? "Original" : RATES[v] < 0 ? "Unlimited" : CreateString("%d", RATES[v]);
}

int resolution_get(int)
{
    for (int i = 0; i < SETTINGS_RESOLUTIONS; i++)
        if (g_render_heights[i] == g_settings.render_height)
            return i;
    return -1;                      /* one of the player's own, from spyro.ini */
}

void resolution_set(int, int v)
{
    g_settings.render_height = g_render_heights[v];
    settings_set_str("RenderResolution", v ? CreateString("%d", g_render_heights[v]).c_str() : "Auto");
    gpu_apply_resolution();
}

String resolution_text(int, int v)
{
    int height = v < 0 ? g_settings.render_height : g_render_heights[v], w, h;
    gpu_render_size(height, &w, &h);
    return CreateString(!height ? "Auto (%d × %d)" : height == 480 ? "%d × %d (original)"
                        : height == 2160 ? "%d × %d (4K)" : height == 2880 ? "%d × %d (5K)" : "%d × %d", w, h);
}

/* ---- the controller's buttons ------------------------------------------ */
String button_label(const char *name)
{
    static const struct { const char *name, *label; } L[] = {
        { "Up", "D-pad up" }, { "Right", "D-pad right" }, { "Down", "D-pad down" }, { "Left", "D-pad left" },
        { "Touchpad", "Touchpad click" }, { "PS", "PS button" },
        { "FnLeft", "Edge: left Fn" }, { "FnRight", "Edge: right Fn" },
        { "BackLeft", "Edge: left back button" }, { "BackRight", "Edge: right back button" },
    };
    for (const auto &l : L)
        if (!strcmp(name, l.name))
            return l.label;
    return name;
}

/* What a button can do in the game, and the button that does it there. The game
 * has no use for R1, L3, R3 and Create. */
const struct { const char *name, *does; } JOBS[] = {
    { "None", "Nothing" },
    { "Cross", "Jump, glide" }, { "Circle", "Melee attack" }, { "Square", "Breath" }, { "Triangle", "Long-range breath" },
    { "L1", "Fury" }, { "R2", "Charge, speed up" }, { "L2", "Strafe, slow down" },
    { "Up", "Choose fire" }, { "Right", "Choose electricity" }, { "Down", "Choose ice" }, { "Left", "Choose earth" },
    { "Options", "Pause" },
};
const int NJOBS = (int)(sizeof JOBS / sizeof *JOBS);

DWORD job_bit(int job)
{
    for (int i = 0; i < sony_target_count(); i++)
        if (!strcmp(sony_button_name(i), JOBS[job].name))
            return 1u << i;
    return 0;
}

int button_get(int b)
{
    const DWORD map = sony_map_get(b);
    int job = 0;
    for (int i = 1; i < NJOBS; i++)
        if (map & job_bit(i)) {
            if (job)
                return -1;              /* several at once, from controller.ini */
            job = i;
        }
    return job;
}

void button_set(int b, int v)
{
    sony_map_set(b, job_bit(v));
    settings_set_pad(sony_button_name(b), JOBS[v].name);
}

String button_value(int b, int v)
{
    String t;
    if (v >= 0)
        return JOBS[v].does;
    for (int i = 1; i < NJOBS; i++)
        if (sony_map_get(b) & job_bit(i))
            t += (t.empty() ? "" : " + ") + String(JOBS[i].does);
    return t;
}

void buttons_reset(int, int)
{
    for (int b = 0; b < s_nbuttons; b++) {
        char to[32];
        DWORD map = 0;
        if (!settings_default_pad(sony_button_name(b), to, sizeof to))
            continue;
        for (int i = 0; i < sony_target_count(); i++)
            if (!strcmp(to, sony_button_name(i)))
                map = 1u << i;
        sony_map_set(b, map);
        settings_set_pad(sony_button_name(b), to);
    }
}

/* The mouse moves the camera through the right stick, so turning the stick around
 * would turn the mouse around too. Its own setting has to come out as chosen. */
void invert_mouse()
{
    mkb_set_option("invert_y", (s_invert != 0) != (g_settings.invert_camera_y != 0) ? "1" : "0");
}

}

void menu_mouse_get(int *speed, int *invert)
{
    *speed = (int)(s_speed * 10.0 + 0.5);
    *invert = s_invert != 0;
}

void menu_mouse_set(int speed, int invert)
{
    if (speed != (int)(s_speed * 10.0 + 0.5)) {
        char t[16];
        s_speed = speed / 10.0;
        snprintf(t, sizeof t, "%.1f", s_speed);
        settings_set_mkb("sens", t);
        mkb_set_option("sens", t);
    }
    if (invert != (s_invert != 0)) {
        s_invert = invert != 0;
        settings_set_mkb("invert_y", s_invert ? "1" : "0");
    }
    invert_mouse();
}

namespace {
void save_now();
void ask_open(int then);

/* What happens once the game has closed. */
enum { THEN_QUIT, THEN_RESTART, THEN_FILES, THEN_DUBS, THEN_RESTORE };

const int FILTERS[] = { 0, 2, 4, 8, 16 };

/* From gentle to harsh. */
const int DAMAGES[DAMAGE_COUNT] = { DAMAGE_QUARTER, DAMAGE_HALF, DAMAGE_NORMAL, DAMAGE_MORE, DAMAGE_DOUBLE };
const char *const DAMAGE_TEXT[DAMAGE_COUNT] = { "A quarter", "Half", "Normal", "One and a half", "Double" };

int damage_get(int)
{
    for (int i = 0; i < DAMAGE_COUNT; i++)
        if (DAMAGES[i] == g_settings.damage)
            return i;
    return 0;
}

/* The backups of the saves, as they were when the game started. */
char s_backups[BACKUPS][BACKUP_NAME];
int s_nbackups, s_backup;

/* "2026-12-22_14.05.09" as "2026-12-22, 14:05". */
String backup_text(int, int v)
{
    String t = s_backups[v];
    return t.substr(0, 10) + ", " + t.substr(11, 2) + ":" + t.substr(14, 2);
}

Rml::Vector<Item> s_items;

/* The Developer tab's choices. */
const float SPEEDS[] = { 0.1f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
const int NSPEEDS = (int)(sizeof SPEEDS / sizeof *SPEEDS);
int s_dev_level, s_dev_section;
bool s_close;                       /* the menu is to close once this has worked */

void add_items()
{
    auto flag = [](int tab, const char *label, const char *help, When when, int (*get)(int), void (*set)(int, int)) {
        s_items.push_back({ tab, label, help, when, 2, get, set, on_off, 0, PICK });
    };
    /* The one just added belongs to a save (save_settings.h). */
    auto of_save = [] { s_items.back().shown = [] { return save_settings_ready() != 0; }; };

    NSIZES = 0;
    for (const auto &size : ALL_SIZES) {
        int w, h, fits = !NSIZES;
        for (int i = 0; i < gpu_monitor_count(); i++)
            fits |= gpu_monitor_size(i, &w, &h) && size[0] <= w && size[1] <= h;
        if (fits) {
            SIZES[NSIZES][0] = size[0];
            SIZES[NSIZES++][1] = size[1];
        }
    }

    s_items.push_back({ TAB_DISPLAY, "Display mode",
        "How the game sits on your screen. F11 switches to a window and back.",
        LIVE, DISPLAY_COUNT, [](int) { return g_settings.display_mode; },
        [](int, int v) {
            if (v == DISPLAY_WINDOWED && g_settings.display_mode != DISPLAY_WINDOWED) {
                g_settings.last_full = g_settings.display_mode;
                settings_set_str("LastFullscreen", settings_display_name(g_settings.last_full));
            }
            g_settings.display_mode = v;
            settings_set_str("DisplayMode", settings_display_name(v));
            gpu_apply_display();
        },
        [](int, int v) { return String(settings_display_name(v)); }, 0, CHOICE, nullptr,
        [](int v) {
            return v == DISPLAY_WINDOWED ? "A window you can move and resize."
                 : v == DISPLAY_BORDERLESS ? "Fills the monitor, and is quick to switch away from."
                                           : "Gives the game the monitor to itself.";
        } });
    s_items.push_back({ TAB_DISPLAY, "Window size", "You can also drag the window's edges to any size or shape. The picture fits itself to it.",
        LIVE, NSIZES, size_get, size_set, size_text, 0, PICK,
        [] { return g_settings.display_mode == DISPLAY_WINDOWED; } });
    s_items.push_back({ TAB_DISPLAY, "Monitor",
        "The screen the game is on. It opens again on the one you closed it on, so this is only a quick way to switch.",
        LIVE, gpu_monitor_count(), [](int) { return g_settings.monitor; },
        [](int, int v) { save_flag(&g_settings.monitor, "Monitor", v); gpu_apply_window(); }, monitor_text, 0, PICK });
    s_items.push_back({ TAB_DISPLAY, "Render resolution",
        "How many pixels the game is drawn with. Auto matches your screen, or the window. Above that, the picture is scaled down "
        "to fit, which smooths jagged edges but needs a faster graphics card.",
        LIVE, SETTINGS_RESOLUTIONS, resolution_get, resolution_set, resolution_text, 0, PICK });
    s_custom_rate = rate_index(g_settings.frame_rate) < 0;
    s_items.push_back({ TAB_DISPLAY, "Frame rate",
        "How many frames per second the game runs at. Match monitor follows its refresh rate. Original is the Xbox's 60. Higher "
        "is smoother and answers faster, and needs a faster PC. If something in the game moves too fast or too slow, go back to Original.",
        LIVE, RATE_COUNT, rate_get, rate_set, rate_text, 0, PICK });
    s_items.push_back({ TAB_DISPLAY, "Custom frame rate", "Hold left or right to move faster.",
        LIVE, FRAME_RATE_MAX - FRAME_RATE_MIN + 1,
        [](int) { return Rml::Math::Max(g_settings.frame_rate, FRAME_RATE_MIN) - FRAME_RATE_MIN; },
        [](int, int v) { settings_set_frame_rate(v + FRAME_RATE_MIN); },
        [](int, int v) { return CreateString("%d", v + FRAME_RATE_MIN); }, 0, SLIDER, [] { return s_custom_rate; } });
    s_items.push_back({ TAB_DISPLAY, "VSync", "How the game's frames and the monitor's refreshes go together.",
        LIVE, VSYNC_COUNT, [](int) { return g_settings.vsync; },
        [](int, int v) { g_settings.vsync = v; settings_set_str("VSync", settings_vsync_name(v)); },
        [](int, int v) {
            static const char *const T[VSYNC_COUNT] = { "Off", "On", "VRR", "Even frames" };
            return String(T[v]);
        }, 0, CHOICE, nullptr,
        [](int v) {
            static const char *const T[VSYNC_COUNT] = {
                "The least input lag. The picture can tear.",
                "Never tears. Can add a little input lag.",
                "For a G-Sync or FreeSync monitor: it follows the game. Keeps just under its top speed.",
                "Never tears, and every frame stays up equally long. Rounds the frame rate to fit the monitor.",
            };
            return T[v];
        } });
    s_items.push_back({ TAB_DISPLAY, "Field of view",
        "A wider view of the levels, in degrees more than the game's own 53 from top to bottom. Cutscenes keep the view they were made for.",
        LIVE, FIELD_OF_VIEW_MAX / 5 + 1, [](int) { return g_settings.field_of_view / 5; },
        [](int, int v) { g_settings.field_of_view = v * 5; settings_set_int("FieldOfView", v * 5); },
        [](int, int v) { return v ? CreateString("+%d°", v * 5) : String("Original"); }, 0, SLIDER });
    s_items.push_back({ TAB_DISPLAY, "Texture filtering",
        "Keeps the ground and walls clear and steady where you see them far away or at a slant. 16x costs next to nothing on a graphics card of the last ten years.",
        LIVE, (int)(sizeof FILTERS / sizeof *FILTERS),
        [](int) { for (int i = 0; i < 5; i++) if (FILTERS[i] == g_settings.texture_filter) return i; return 0; },
        [](int, int v) { g_settings.texture_filter = FILTERS[v]; settings_set_int("TextureFiltering", FILTERS[v]); },
        [](int, int v) { return v ? CreateString("%dx", FILTERS[v]) : String("Original"); }, 0, PICK });
    s_items.push_back({ TAB_DISPLAY, "Anti-aliasing",
        "Smooths jagged edges in the levels. Health, magic and text stay as they are.",
        LIVE, 2, [](int) { return g_settings.antialiasing; },
        [](int, int v) { g_settings.antialiasing = v; settings_set_str("AntiAliasing", v ? "SMAA" : "Off"); },
        [](int, int v) { return String(v ? "SMAA" : "Off"); }, 0, PICK });
    s_items.push_back({ TAB_DISPLAY, "Ambient occlusion",
        "Soft shade in corners, in creases and where things touch. The original has none.",
        LIVE, OCCLUSION_COUNT, [](int) { return g_settings.occlusion; },
        [](int, int v) { g_settings.occlusion = v; settings_set_str("AmbientOcclusion", settings_occlusion_name(v)); },
        [](int, int v) { return String(settings_occlusion_name(v)); }, 0, CHOICE, nullptr,
        [](int v) {
            return v == OCCLUSION_OFF ? "As on the Xbox."
                 : v == OCCLUSION_MEDIUM ? "Worked out at half the render resolution."
                                         : "Finer, and needs a faster graphics card.";
        } });
    s_items.push_back({ TAB_DISPLAY, "Glow", "Light spilling from bright things, such as fire, magic and crystals. The Xbox game had none.",
        LIVE, GLOW_MAX / 10 + 1, [](int) { return (g_settings.glow + 5) / 10; },
        [](int, int v) { g_settings.glow = v * 10; settings_set_int("Glow", v * 10); },
        [](int, int v) { return v ? CreateString("%d%%", v * 10) : String("Off"); }, 0, SLIDER });
    s_items.push_back({ TAB_DISPLAY, "Sharpness",
        "Brings out the detail in the levels. High settings can look harsh.",
        LIVE, 21, [](int) { return (g_settings.sharpness + 2) / 5; },
        [](int, int v) { g_settings.sharpness = v * 5; settings_set_int("Sharpness", v * 5); },
        [](int, int v) { return v ? CreateString("%d%%", v * 5) : String("Off"); }, 0, SLIDER });
    s_items.push_back({ TAB_DISPLAY, "Scaling",
        "How the picture is fitted to your screen when the render resolution is not the same.",
        LIVE, 2, [](int) { return g_settings.sharp_scaling; },
        [](int, int v) { g_settings.sharp_scaling = v; settings_set_str("Scaling", v ? "Sharp" : "Smooth"); },
        [](int, int v) { return String(v ? "Sharp" : "Smooth"); }, 0, CHOICE, nullptr,
        [](int v) { return v ? "Keeps detail, and smooths edges best from a high render resolution." : "Softer. How this port did it before."; } });
    if (g_picture_shape > 0)
        s_items.push_back({ TAB_DISPLAY, "Aspect ratio", "The shape of the picture.", LIVE, ASPECT_COUNT,
            [](int) { return g_settings.aspect; },
            [](int, int v) { g_settings.aspect = v; settings_set_str("AspectRatio", v == ASPECT_16_9 ? "16:9" : "Auto"); },
            [](int, int v) { return String(v == ASPECT_16_9 ? "16:9" : "Auto"); }, 0, CHOICE, nullptr,
            [](int v) {
                return v == ASPECT_16_9 ? "The Xbox's widescreen, with black bars where it doesn't fit."
                                        : "Fills any screen or window. You see more of the world on an ultrawide or 16:10 one.";
            } });
    s_items.push_back({ TAB_DISPLAY, "Widescreen", "The game's own widescreen mode, or the original 4:3 picture.", RESTART, 2,
        [](int) { return g_settings.widescreen; }, [](int, int v) { save_flag(&g_settings.widescreen, "Widescreen", v); },
        [](int, int v) { return String(v ? "On" : "Original 4:3"); }, 0, CHOICE });

    s_items.push_back({ TAB_INTERFACE, "Performance overlay",
        "Shows how the game is running while you play. Each level adds to the one before.", LIVE, OVERLAY_COUNT,
        [](int) { return g_settings.overlay; },
        [](int, int v) { g_settings.overlay = v; settings_set_str("PerformanceOverlay", settings_overlay_name(v)); },
        [](int, int v) {
            static const char *const T[OVERLAY_COUNT] = { "Off", "FPS", "FPS and frame times", "Graph", "Breakdown", "Full debug" };
            return String(T[v]);
        }, 0, CHOICE, nullptr,
        [](int v) {
            static const char *const T[OVERLAY_COUNT] = {
                "", "Frames per second.", "The average, the slowest 1% and the worst.", "The last four seconds, frame by frame.",
                "Where each frame's time goes, and the graphics card's share.",
                "Draws, textures, resolution, memory, processor and graphics card.",
            };
            return T[v];
        } });
    s_items.push_back({ TAB_INTERFACE, "Overlay position", "The corner the performance overlay sits in.", LIVE, CORNER_COUNT,
        [](int) { return g_settings.overlay_corner; },
        [](int, int v) { g_settings.overlay_corner = v; settings_set_str("OverlayPosition", settings_corner_name(v)); },
        [](int, int v) {
            static const char *const T[CORNER_COUNT] = { "Top left", "Top right", "Bottom left", "Bottom right" };
            return String(T[v]);
        }, 0, CHOICE });

    flag(TAB_INTERFACE, "Health and magic display", "The game's own display in the corner. F10 switches it at any time.", LIVE,
         [](int) { return (int)!g_settings.hide_hud; },
         [](int, int v) { g_settings.hide_hud = !v; settings_set_int("HUD", v); });
    flag(TAB_INTERFACE, "Checkpoint messages", "Says so when you reach one of the extra checkpoints (Game tab).", LIVE,
         [](int) { return g_settings.checkpoint_notes; },
         [](int, int v) { save_flag(&g_settings.checkpoint_notes, "CheckpointNotes", v); });
    s_items.push_back({ TAB_INTERFACE, "Open screenshots folder",
        "F12 takes a screenshot of the game, without this menu or the performance overlay. They are kept in a folder beside the game.",
        LIVE, 0, nullptr, [](int, int) { setup_open_shots(); }, nullptr, 0, ACTION });

    s_items.push_back({ TAB_GAME, "Button prompts",
        "Whose buttons the game shows. Auto goes by the controller you have connected.", LIVE, PROMPTS_COUNT,
        [](int) { return g_settings.button_prompts; },
        [](int, int v) { g_settings.button_prompts = v; settings_set_str("ButtonPrompts", settings_prompts_name(v)); },
        [](int, int v) { return String(settings_prompts_name(v)); }, 0, CHOICE });
    flag(TAB_GAME, "Skip cutscenes",
         "Hold Cross (A on an Xbox controller, Space on the keyboard) for a second to end any cutscene, even one the "
         "game doesn't let you skip. Off leaves it to the game.", LIVE,
         [](int) { return g_settings.skip_cutscenes; },
         [](int, int v) { save_flag(&g_settings.skip_cutscenes, "SkipCutscenes", v); });
    flag(TAB_GAME, "Extra checkpoints",
         "Saves before and after each fight; dying or loading brings you back there. Not in Munitions Forge or at bosses. "
         "Stuck after loading? Turn this off and load again: the section starts over.", LIVE,
         [](int) { return g_settings.extra_checkpoints; },
         [](int, int v) { save_flag(&g_settings.extra_checkpoints, "ExtraCheckpoints", v); });
    flag(TAB_GAME, "Reduced enemies",
         "The long fights end sooner: a wave is as big as ever, but fewer enemies come after it. Off is the game's own number. "
         "A change counts from the next time a level loads.", LIVE,
         [](int) { return g_settings.reduced_enemies; },
         [](int, int v) { save_flag(&g_settings.reduced_enemies, "ReducedEnemies", v); });
    flag(TAB_GAME, "Weaker enemies",
         "Makes the game easier: the tough enemies, such as leaders, commanders, brutes and dreadwings, take fewer hits. Soldiers "
         "and bosses stay as they are. Counts for enemies that appear from then on.", LIVE,
         [](int) { return g_settings.weaker_enemies; },
         [](int, int v) { save_flag(&g_settings.weaker_enemies, "WeakerEnemies", v); });
    s_items.push_back({ TAB_GAME, "Damage to Spyro", "How much health a hit takes, against the game's own.", LIVE, DAMAGE_COUNT,
        damage_get, [](int, int v) { g_settings.damage = DAMAGES[v]; settings_set_str("Damage", settings_damage_name(g_settings.damage)); },
        [](int, int v) { return String(DAMAGE_TEXT[v]); }, 0, PICK });
    s_items.push_back({ TAB_GAME, "When you switch away", "What the game does while you are in another window.", LIVE, AWAY_COUNT,
        [](int) { return g_settings.when_away; },
        [](int, int v) { g_settings.when_away = v; settings_set_str("WhenAway", settings_away_name(v)); extras_apply_away(); },
        [](int, int v) { return String(settings_away_name(v)); }, 0, CHOICE, nullptr,
        [](int v) -> const char * {
            static const char *const T[] = { "Goes on as if you were there.", "Goes on without a sound.",
                "Silent, with the pause menu up. A cutscene plays to its end first." };
            return T[v];
        } });
    s_items.push_back({ TAB_GAME, "Language", "The language of the game's text. Auto follows Windows.", RESTART, LANGUAGE_COUNT,
        [](int) { return g_settings.language; },
        [](int, int v) { g_settings.language = v; settings_set_str("Language", settings_language_name(v)); },
        [](int, int v) { return String(settings_language_name(v)); }, 0, CHOICE });
    flag(TAB_GAME, "Skip logo movies", "Goes straight to the title screen when the game starts.", RESTART,
         [](int) { return g_settings.skip_intros; }, [](int, int v) { save_flag(&g_settings.skip_intros, "SkipIntros", v); });
    s_items.push_back({ TAB_GAME, "Console region",
        "PAL switches languages the way a European Xbox does. Both run at 60 Hz.", RESTART, 2,
        [](int) { return g_settings.pal; },
        [](int, int v) { g_settings.pal = v; settings_set_str("Console", v ? "PAL" : "US"); },
        [](int, int v) { return String(v ? "PAL" : "US"); }, 0, CHOICE });
    flag(TAB_GAME, "Write log file", "Writes spyro.log beside the game, for bug reports. Costs a little speed.", RESTART,
         [](int) { return g_settings.log; }, [](int, int v) { save_flag(&g_settings.log, "Log", v); });

    s_items.push_back({ TAB_GAME, "Add PS2 voices and text",
        "Copies the French, Spanish, German, Italian and Dutch cutscene voices, and more finished translations, from your own European PS2 disc or an .iso of it. Needs about 700 MB. The game closes while it copies, then starts again.",
        LIVE, 0, nullptr, [](int, int) { ask_open(THEN_DUBS); }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_GAME, "Reinstall game files",
        "Copies the game's files again from your own Xbox disc, folder or disc image. Use it if something is missing or damaged. Your saves and settings are kept. The game closes while it copies, then starts again.",
        LIVE, 0, nullptr, [](int, int) { ask_open(THEN_FILES); }, nullptr, 0, ACTION });

    flag(TAB_CONTROLS, "Invert camera up and down",
         "Turns around what up and down on the right stick do to the camera, but not the mouse.", LIVE,
         [](int) { return g_settings.invert_camera_y; },
         [](int, int v) { save_flag(&g_settings.invert_camera_y, "InvertCameraY", v); invert_mouse(); });
    of_save();
    flag(TAB_CONTROLS, "Invert camera left and right",
         "Turns around what left and right on the right stick and the mouse do to the camera. The same as Camera Left/Right in the game's own "
         "options.", LIVE,
         [](int) { return save_camera_x_inverted(); },
         [](int, int v) { save_camera_x_invert(v); });
    of_save();
    flag(TAB_CONTROLS, "Keyboard and mouse",
         "Plays as player 1 with the keyboard and mouse. While this is on the game holds the mouse; F9 lets it go.", LIVE,
         [](int) { return g_settings.keyboard_mouse; },
         [](int, int v) { save_flag(&g_settings.keyboard_mouse, "KeyboardMouse", v); mkb_set_enabled(v); });
    s_items.push_back({ TAB_CONTROLS, "Mouse camera speed", "How far the camera turns for the same movement of the mouse.",
        LIVE, 50, [](int) { return (int)(s_speed * 10.0 + 0.5) - 1; },
        [](int, int v) {
            char t[16];
            s_speed = (v + 1) / 10.0;
            snprintf(t, sizeof t, "%.1f", s_speed);
            settings_set_mkb("sens", t);
            mkb_set_option("sens", t);
        },
        [](int, int v) { return CreateString("%.1f", (v + 1) / 10.0); }, 0, SLIDER });
    of_save();
    flag(TAB_CONTROLS, "Invert mouse camera", "Swaps up and down for the mouse.", LIVE,
         [](int) { return s_invert; },
         [](int, int v) {
             s_invert = v;
             settings_set_mkb("invert_y", v ? "1" : "0");
             invert_mouse();
         });
    of_save();

    flag(TAB_CONTROLS, "Controller light bar",
         "A PlayStation controller's light shows the breath Spyro is using, and blinks red when he is nearly out of health.", LIVE,
         [](int) { return g_settings.light_bar; },
         [](int, int v) { save_flag(&g_settings.light_bar, "LightBar", v); });
    s_items.push_back({ TAB_CONTROLS, "Open key bindings file",
        "Opens mkb.ini, where every key and mouse button can be changed. Save the file, then restart the game to use the new keys.",
        LIVE, 0, nullptr, [](int, int) { setup_open_keys(); }, nullptr, 0, ACTION });

    for (int pass = 0; pass < 2; pass++)            /* the Edge's extra buttons first */
        for (int b = 0; b < s_nbuttons; b++) {
            const String label = button_label(sony_button_name(b));
            if ((label.compare(0, 5, "Edge:") == 0) == (pass == 0))
                s_items.push_back({ TAB_BUTTONS, label,
                    strcmp(sony_button_name(b), "PS") ? "What this button does while you play. In menus every button does what it always did."
                        : "What this button does while you play. Set to Nothing, it asks whether to save and quit.",
                    LIVE, NJOBS, button_get, button_set, button_value, b, PICK });
        }
    s_items.push_back({ TAB_BUTTONS, "Reset all buttons", "Puts every button back to the port's own layout.", LIVE, 0,
        nullptr, buttons_reset, nullptr, 0, ACTION });

    s_items.push_back({ TAB_DEV, "Level", "The level that Go to level takes you to.",
        LIVE, dev_level_count(), [](int) { return s_dev_level; },
        [](int, int v) {
            s_dev_level = v;
            s_dev_section = 0;
            for (Item &it : s_items)
                if (it.tab == TAB_DEV && it.label == "Section")
                    it.count = dev_section_count(v);
        },
        [](int, int v) { return String(dev_level_name(v)); }, 0, PICK });
    s_items.push_back({ TAB_DEV, "Section", "How far into the level: each is a place the game itself can start from. The later ones may start past a fight or a door that you would have come through.",
        LIVE, dev_section_count(0), [](int) { return s_dev_section; }, [](int, int v) { s_dev_section = v; },
        [](int, int v) { return CreateString("%d", v + 1); }, 0, PICK });
    s_items.push_back({ TAB_DEV, "Go to level", "Starts the level above, with the moves you would have by then. Your save is safe: nothing is saved while you are there. Go back to my game returns you to it.",
        LIVE, 0, nullptr, [](int, int) { dev_ask(DEV_GO, s_dev_level, s_dev_section + 1); s_close = true; }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_DEV, "Go back to my game", "Leaves a level you went to from here, for the last place your own game saved.",
        LIVE, 0, nullptr, [](int, int) { dev_ask(DEV_BACK, 0, 0); }, nullptr, 0, ACTION });
    auto cheat = [](const char *label, const char *help, int which) {
        s_items.push_back({ TAB_DEV, label, help, LIVE, 2, [](int i) { return g_dev_on[i]; }, [](int i, int v) { g_dev_on[i] = v; }, on_off, which, PICK });
    };
    cheat("God mode", "Nothing hurts Spyro. A fall still takes him back to the last checkpoint. Off again when the game closes.", DEV_GOD);
    cheat("Endless magic", "Breath attacks cost nothing. Off again when the game closes.", DEV_MAGIC);
    cheat("Endless fury", "The fury meter stays full. Off again when the game closes.", DEV_FURY);
    s_items.push_back({ TAB_DEV, "Game speed", "How fast time goes by in the game. Music and voices keep their own speed, so cutscenes come apart.",
        LIVE, NSPEEDS, [](int) {
            for (int i = 0; i < NSPEEDS; i++)
                if (SPEEDS[i] == g_dev_speed)
                    return i;
            return 0;
        }, [](int, int v) { g_dev_speed = SPEEDS[v]; },
        [](int, int v) { return CreateString("%.0f%%", SPEEDS[v] * 100); }, 0, PICK });
    s_items.push_back({ TAB_DEV, "Fill health, magic and fury", "", LIVE, 0, nullptr, [](int, int) { dev_ask(DEV_REFILL, 0, 0); }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_DEV, "Unlock every move", "Every move, breath and fury, for all four elements. In your own game this is saved with the rest at the next autosave, and can't be taken back.",
        LIVE, 0, nullptr, [](int, int) { dev_ask(DEV_UNLOCK, 0, 0); }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_DEV, "Set checkpoint here", "Dying brings Spyro back to where he stands now, until he touches another checkpoint.",
        LIVE, 0, nullptr, [](int, int) { dev_ask(DEV_HERE, 0, 0); }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_DEV, "Return to checkpoint", "Takes Spyro back to the last checkpoint. Handy when he is stuck.",
        LIVE, 0, nullptr, [](int, int) { dev_ask(DEV_RESPAWN, 0, 0); s_close = true; }, nullptr, 0, ACTION });

    s_items.push_back({ TAB_QUIT, "Save now",
        "Saves what the game's own autosave does: health, gems, upgrades and story progress. Loading it starts you at the last place the game autosaved, not where you are standing.", LIVE, 0,
        nullptr, [](int, int) { save_now(); }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_QUIT, "Open saves folder",
        "Opens the folder your saves are in, so you can copy them somewhere safe.",
        LIVE, 0, nullptr, [](int, int) { setup_open_saves(); }, nullptr, 0, ACTION });
    s_nbackups = backup_list(s_backups);
    if (s_nbackups) {
        s_items.push_back({ TAB_QUIT, "Backup", "The game copies your saves each time it starts, if they have changed, and keeps the last ten copies.",
            LIVE, s_nbackups, [](int) { return s_backup; }, [](int, int v) { s_backup = v; }, backup_text, 0, PICK });
        s_items.push_back({ TAB_QUIT, "Restore this backup",
            "Starts the game again with all your saves as they were at the time above. The saves you have now are backed up first.",
            LIVE, 0, nullptr, [](int, int) { ask_open(THEN_RESTORE); }, nullptr, 0, ACTION });
    }
    s_items.push_back({ TAB_QUIT, "Restart game",
        "Saves first when it can, then starts the game again. Use it after changing a setting that needs a restart.",
        LIVE, 0, nullptr, [](int, int) { ask_open(THEN_RESTART); }, nullptr, 0, ACTION });
    s_items.push_back({ TAB_QUIT, "Quit game", "Saves first when it can, then closes the game. You are asked before it does.", LIVE, 0,
        nullptr, [](int, int) { ask_open(THEN_QUIT); }, nullptr, 0, ACTION });
}

/* Differs from what the running game was started with. */
bool changed(const Item &it)
{
    SpyroSettings now = g_settings;
    int a, b;
    if (it.when == LIVE)
        return false;
    a = it.get(it.arg);
    g_settings = s_start;
    b = it.get(it.arg);
    g_settings = now;
    return a != b;
}

/* ---- RmlUi ------------------------------------------------------------- */
struct Log : Rml::SystemInterface {
    bool LogMessage(Rml::Log::Type type, const String &message) override
    {
        if (type <= Rml::Log::LT_WARNING)
            fprintf(stderr, "[menu] %s\n", message.c_str());
        return true;
    }
};

Log s_log;
RenderInterface_DX11 *s_render;
Rml::Context *s_context;
Rml::ElementDocument *s_doc, *s_ask_doc, *s_hud_doc, *s_note_doc, *s_skip_doc, *s_pause_doc;
int s_state;                        /* 0 not started, 1 up, -1 failed */
bool s_open, s_rebuild, s_refresh;
int s_tab, s_sel[TAB_COUNT];
Rml::Vector<int> s_rows;            /* the items of the open tab */
int s_pad;                          /* 0 none, 1 XInput, 2 Sony */
DWORD s_held;
int s_ps = -1;                      /* the PS button's number */
bool s_moving;                      /* the pointer itself is moving, not the rows under it */

/* The open dropdown: where its cursor is, or -1 with none open. */
int s_drop = -1;
bool s_drop_built;

/* "Paused", over a cutscene. Set by the game's thread. */
volatile LONG s_paused;
DWORD s_paused_at;
volatile bool s_pause_held;         /* the press that paused isn't over yet */

/* The quit prompt. */
enum { ASK_NONE, ASK_QUIT, ASK_SAVING, ASK_FAILED, ASK_LEAVING };
int s_ask, s_ask_sel;               /* sel: 0 quit, 1 cancel */
int s_ask_then;                     /* THEN_* */
int s_ask_save;                     /* SAVE_READY and so on, as the prompt says */
bool s_ask_refresh;

/* "Save now": what came of it. */
enum { NOW_NONE, NOW_SAVING, NOW_SAVED, NOW_FAILED, NOW_NO_SLOT, NOW_NOT_PLAYING };
int s_now;

Rml::Span<const Rml::byte> resource(const char *name)
{
    HRSRC r = FindResourceA(nullptr, name, MAKEINTRESOURCEA(10));       /* RT_RCDATA */
    HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr;
    return { g ? (const Rml::byte *)LockResource(g) : nullptr, r ? SizeofResource(nullptr, r) : 0 };
}

const Item &current()
{
    return s_items[s_rows[s_sel[s_tab]]];
}

void change(int d)
{
    const Item &it = current();
    if (it.count > 1) {
        int v = it.get(it.arg);
        v = it.kind == SLIDER ? Rml::Math::Clamp(v + d, 0, it.count - 1)
          : v < 0 ? (d > 0 ? 0 : it.count - 1) : (v + d + it.count) % it.count;
        it.set(it.arg, v);
    }
    s_refresh = true;
}

void close_drop()
{
    s_drop = -1;
    s_refresh = true;
}

/* What Cross, Enter or a click does on the selected row. */
void press()
{
    const Item &it = current();
    if (it.kind == ACTION)
        it.set(it.arg, 0);
    else if (it.kind != SLIDER) {
        s_drop = Rml::Math::Max(it.get(it.arg), 0);
        s_drop_built = false;
    }
    s_refresh = true;
}

void choose(int v)
{
    current().set(current().arg, v);
    close_drop();
}

void select_row(int row)
{
    int n = (int)s_rows.size();
    s_sel[s_tab] = (row % n + n) % n;
    s_now = s_now == NOW_SAVING ? s_now : NOW_NONE;
    s_refresh = true;
}

/* The buttons belong to a save: there are none to set before one is loaded. */
bool tab_shown(int tab) { return tab != TAB_BUTTONS || save_settings_ready(); }

void select_tab(int tab)
{
    s_drop = -1;
    s_now = s_now == NOW_SAVING ? s_now : NOW_NONE;
    tab = (tab % TAB_COUNT + TAB_COUNT) % TAB_COUNT;
    if (!tab_shown(tab))            /* on past it, the way it was coming from */
        tab += tab == s_tab + 1 ? 1 : -1;
    s_tab = tab;
    s_rebuild = true;
}

/* ---- saving and quitting ----------------------------------------------- */
void input()
{
    xbox_InputOverlay(s_open || s_ask || s_paused);
}

void save_now()
{
    const int can = game_save_ready();
    if (s_now == NOW_SAVING)
        return;
    s_now = can == SAVE_READY ? NOW_SAVING : can == SAVE_NO_SLOT ? NOW_NO_SLOT : NOW_NOT_PLAYING;
    if (s_now == NOW_SAVING)
        game_save_start();
}

/* Closes the game, and starts it again when that was the idea. */
void leave()
{
    static const char *const ARGS[] = { "", "", "/setup-files", "/setup-dubs", "/restore " };
    if (s_ask_then != THEN_QUIT)
        setup_restart_after((String(ARGS[s_ask_then]) + (s_ask_then == THEN_RESTORE ? s_backups[s_backup] : "")).c_str());
    gpu_quit();
}

void ask_open(int then)
{
    if (s_state < 0 || s_ask)
        return;
    s_ask = ASK_QUIT;
    s_ask_then = then;
    s_ask_sel = 1;
    s_ask_save = game_save_ready();
    s_ask_refresh = true;
    s_drop = -1;
    input();
}

void ask_close()
{
    if (s_ask != ASK_QUIT && s_ask != ASK_FAILED)
        return;
    s_ask = ASK_NONE;
    input();
}

void ask_quit()
{
    if (s_ask == ASK_QUIT && game_save_ready() == SAVE_READY) {
        s_now = NOW_NONE;
        s_ask = ASK_SAVING;
        game_save_start();
    } else {
        s_ask = ASK_LEAVING;
        leave();
    }
    s_ask_refresh = true;
}

/* Once a frame: the game is saving on its own thread, behind the menu. */
void follow_save()
{
    if (s_ask == ASK_QUIT && s_ask_save != game_save_ready()) {
        s_ask_save = game_save_ready();
        s_ask_refresh = true;
    }
    if (s_ask != ASK_SAVING && s_now != NOW_SAVING)
        return;
    const int r = game_save_poll();
    if (r == SAVE_BUSY)
        return;
    if (s_ask == ASK_SAVING) {
        s_ask = r == SAVE_DONE ? ASK_LEAVING : ASK_FAILED;
        s_ask_sel = 1;
        s_ask_refresh = true;
        if (r == SAVE_DONE)
            leave();
    } else {
        s_now = r == SAVE_DONE ? NOW_SAVED : NOW_FAILED;
        s_refresh = true;
    }
}

/* Clicks and the pointer: found by the attributes the rows are written with. */
struct Click : Rml::EventListener {
    void ProcessEvent(Rml::Event &ev) override
    {
        int step = 0;
        for (Rml::Element *e = ev.GetTargetElement(); e; e = e->GetParentNode()) {
            step = e->GetAttribute<int>("step", step);
            if (e->HasAttribute("ask")) {
                if (e->GetAttribute<int>("ask", 1))
                    ask_close();
                else
                    ask_quit();
                return;
            }
            if (e->HasAttribute("choice")) {
                choose(e->GetAttribute<int>("choice", 0));
                return;
            }
            if (e->GetId() == "drop")
                return;
            if (s_drop >= 0)
                continue;                   /* a click beside it only closes it */
            if (e->HasAttribute("tab")) {
                select_tab(e->GetAttribute<int>("tab", 0));
                return;
            }
            if (e->HasAttribute("row")) {
                select_row(e->GetAttribute<int>("row", 0));
                if (step)
                    change(step);
                else
                    press();
                return;
            }
        }
        if (s_drop >= 0)
            close_drop();
    }
} s_click;

struct Hover : Rml::EventListener {
    void ProcessEvent(Rml::Event &ev) override
    {
        if (!s_moving)
            return;
        for (Rml::Element *e = ev.GetTargetElement(); e; e = e->GetParentNode()) {
            if (e->HasAttribute("ask")) {
                s_ask_sel = e->GetAttribute<int>("ask", 1);
                s_ask_refresh = true;
                return;
            }
            if (e->HasAttribute("choice")) {
                s_drop = e->GetAttribute<int>("choice", 0);
                s_refresh = true;
                return;
            }
            if (s_drop < 0 && e->HasAttribute("row")) {
                const int row = e->GetAttribute<int>("row", 0);
                if (row != s_sel[s_tab])
                    select_row(row);
                return;
            }
        }
    }
} s_hover;

/* ---- the performance overlay ------------------------------------------- */
/* How long a frame should take. */
float frame_goal()
{
    const double rate = gpu_frame_rate();
    return (float)(1000.0 / (rate > 0 ? rate : 60.0));
}

/* The graph's height in milliseconds: two frames' worth, or four once a tenth of
 * them wouldn't fit. */
float graph_top(const float *ms, int n)
{
    const float goal = frame_goal();
    int slow = 0;
    for (int i = 0; i < n; i++)
        slow += ms[i] > goal * 1.9f;
    return slow * 10 > n ? goal * 4 : goal * 2;
}

struct Graph : Rml::Element {
    explicit Graph(const String &tag) : Rml::Element(tag) {}
    void OnRender() override
    {
        float ms[PERF_HISTORY];
        const int n = perf_history(ms, PERF_HISTORY);
        const float top = graph_top(ms, n), goal = frame_goal();
        const Rml::Vector2f size = GetBox().GetSize(Rml::BoxArea::Content);
        const float w = size.x / PERF_HISTORY;
        Rml::Mesh mesh;
        for (int i = 0; i < n; i++) {
            const float h = size.y * Rml::Math::Min(ms[i] / top, 1.0f);
            const Rml::ColourbPremultiplied c = ms[i] < goal * 1.15f ? Rml::ColourbPremultiplied(125, 214, 165, 255)
                                              : ms[i] < goal * 2.1f  ? Rml::ColourbPremultiplied(255, 200, 87, 255)
                                                                        : Rml::ColourbPremultiplied(255, 107, 107, 255);
            Rml::MeshUtilities::GenerateQuad(mesh, { size.x - (n - i) * w, size.y - h }, { w, h }, c);
        }
        Rml::MeshUtilities::GenerateQuad(mesh, { 0, size.y * (1.0f - goal / top) },
                                         { size.x, Rml::Math::Max(1.0f, size.y / 70.0f) }, Rml::ColourbPremultiplied(120, 120, 120, 120));
        if (Rml::RenderManager *rm = GetRenderManager())
            rm->MakeGeometry(std::move(mesh)).Render(GetAbsoluteOffset(Rml::BoxArea::Content));
    }
};
Rml::ElementInstancerGeneric<Graph> s_graph;

String line(const char *name, const String &value)
{
    return String("<line><k>") + name + "</k><v>" + value + "</v></line>";
}

String or_dash(const char *format, float v)
{
    return v < 0 ? String("-") : CreateString(format, v);
}

/* ---- a few words over the game ------------------------------------------- */
const char *volatile s_note;
volatile LONG s_note_new;
DWORD s_note_at;
const DWORD NOTE_MS = 2600, NOTE_FADE_MS = 500;

/* Whether one is up. */
bool note()
{
    if (InterlockedExchange(&s_note_new, 0))
        s_note_at = (GetTickCount() - 1) | 1;       /* never 0, and never ahead of the clock */
    const DWORD t = GetTickCount() - s_note_at;
    if (s_note_at && t >= NOTE_MS)
        s_note_at = 0;
    if (!s_note_at || !s_note_doc)
        return s_note_at != 0;
    Rml::Element *e = s_note_doc->GetElementById("note");
    static const char *shown;
    if (shown != s_note)
        e->SetInnerRML(shown = s_note);
    const DWORD left = NOTE_MS - t, in = Rml::Math::Min(t, left);
    e->SetProperty("opacity", CreateString("%.2f", in < NOTE_FADE_MS ? (float)in / NOTE_FADE_MS : 1.0f));
    return true;
}

/* ---- holding a button to skip ------------------------------------------- */
volatile float s_skip_part;         /* how much of the time has passed; from the game's thread */
volatile bool s_skip_over;
volatile LONG s_skip_at;            /* when it was last told, or 0 */
float s_skip_shown;                 /* the ring, which runs back when let go */
const float SKIP_FADE = 0.25f, SKIP_LINGER = 1.6f;

/* The button, with a ring around it that fills as it is held. */
struct Hold : Rml::Element {
    explicit Hold(const String &tag) : Rml::Element(tag) {}

    /* Part of a ring, clockwise from the top, its edges faded over a pixel. */
    static void ring(Rml::Mesh &mesh, Rml::Vector2f mid, float in, float out, float part, float opacity, const float (&rgba)[4])
    {
        const int steps = 96, n = (int)ceilf(steps * part);
        const float r[4] = { Rml::Math::Max(in - 0.5f, 0.0f), in + 0.5f, out - 0.5f, out + 0.5f };
        const int base = (int)mesh.vertices.size();
        for (int i = 0; i <= n; i++) {
            const float a = 6.2831853f * Rml::Math::Min((float)i / steps, part);
            for (int k = 0; k < 4; k++) {
                const float v = (k == 1 || k == 2 || (k == 0 && in <= 0)) ? rgba[3] * opacity : 0;
                Rml::Vertex p;
                p.position = { mid.x + sinf(a) * r[k], mid.y - cosf(a) * r[k] };
                p.colour = Rml::ColourbPremultiplied((Rml::byte)(rgba[0] * v), (Rml::byte)(rgba[1] * v),
                                                     (Rml::byte)(rgba[2] * v), (Rml::byte)(255 * v));
                p.tex_coord = { 0, 0 };
                mesh.vertices.push_back(p);
            }
        }
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 3; k++) {
                const int a = base + i * 4 + k;
                for (int v : { a, a + 1, a + 4, a + 1, a + 5, a + 4 })
                    mesh.indices.push_back(v);
            }
    }

    void OnRender() override
    {
        /* Kept to the end: the program leaves without taking the menu down. */
        static Rml::CallbackTexture *glyph = new Rml::CallbackTexture;
        static int size, style;
        static long layout;
        static bool sheet;
        static const float DISC[4] = { 10, 6, 20, 0.72f }, TRACK[4] = { 255, 255, 255, 0.22f }, FILL[4] = { 255, 200, 87, 1 };
        Rml::RenderManager *rm = GetRenderManager();
        const Rml::Vector2f at = GetAbsoluteOffset(Rml::BoxArea::Content), box = GetBox().GetSize(Rml::BoxArea::Content);
        const Rml::Vector2f mid = box * 0.5f;
        const float r = box.x / 2, opacity = GetComputedValues().opacity();
        const int want = (int)(box.x * 0.62f + 0.5f);
        if (!rm || want < 1)
            return;
        Rml::Mesh mesh;
        ring(mesh, mid, 0, r, 1, opacity, DISC);
        ring(mesh, mid, r * 0.80f, r * 0.94f, 1, opacity, TRACK);
        if (s_skip_shown > 0)
            ring(mesh, mid, r * 0.80f, r * 0.94f, s_skip_shown, opacity, FILL);
        rm->MakeGeometry(std::move(mesh)).Render(at);

        if (!*glyph || want != size || style != prompts_showing() || layout != prompts_remapped() || sheet != (gpu_buttons_sheet() != nullptr)) {
            size = want;
            style = prompts_showing();
            layout = prompts_remapped();
            sheet = gpu_buttons_sheet() != nullptr;
            *glyph = rm->MakeCallbackTexture([](const Rml::CallbackTextureInterface &t) {
                uint32_t *px = prompts_skip_glyph(gpu_buttons_sheet(), size);
                if (!px)
                    return false;
                for (int i = 0; i < size * size; i++) {     /* BGRA to premultiplied RGBA */
                    const uint32_t p = px[i], a = p >> 24;
                    px[i] = a << 24 | (p & 255) * a / 255 << 16 | (p >> 8 & 255) * a / 255 << 8 | (p >> 16 & 255) * a / 255;
                }
                const bool ok = t.GenerateTexture({ (const Rml::byte *)px, (size_t)size * size * 4 }, { size, size });
                free(px);
                return ok;
            });
        }
        Rml::Mesh quad;
        const Rml::byte o = (Rml::byte)(255 * opacity);
        Rml::MeshUtilities::GenerateQuad(quad, { 0, 0 }, { (float)size, (float)size }, Rml::ColourbPremultiplied(o, o, o, o), { 0, 0 }, { 1, 1 });
        rm->MakeGeometry(std::move(quad)).Render((at + mid - Rml::Vector2f(size * 0.5f, size * 0.5f)).Round(), *glyph);
    }
};
Rml::ElementInstancerGeneric<Hold> s_hold;

/* Whether "Skip" is up: from the first press until a moment after the last. */
bool skipping()
{
    static LARGE_INTEGER was;
    static float quiet = 100, opacity;
    static LONG seen;
    static DWORD fresh;
    LARGE_INTEGER now, f;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    const float dt = was.QuadPart ? Rml::Math::Min((float)(now.QuadPart - was.QuadPart) / f.QuadPart, 0.25f) : 0;
    was = now;
    if (seen != s_skip_at) {
        seen = s_skip_at;
        fresh = GetTickCount();
        quiet = s_skip_over ? 100.0f : 0.0f;
    }
    const bool held = seen && !s_skip_over && GetTickCount() - fresh < 120;
    if (held)
        s_skip_shown = Rml::Math::Min(Rml::Math::Max(s_skip_shown + dt * 0.3333f, (float)s_skip_part), 1.0f);
    else {
        quiet += dt;
        if (!s_skip_over)               /* it stays full while it fades */
            s_skip_shown = Rml::Math::Max(s_skip_shown - dt * 4, 0.0f);
    }
    if (held && s_skip_shown > s_skip_part + 0.05f)
        s_skip_shown = s_skip_part;     /* pressed again before it had run back */
    opacity = Rml::Math::Clamp(opacity + (quiet < SKIP_LINGER ? dt : -dt) / SKIP_FADE, 0.0f, 1.0f);
    if (opacity <= 0) {
        s_skip_shown = 0;
        return false;
    }
    if (s_skip_doc)
        s_skip_doc->GetElementById("skip")->SetProperty("opacity", CreateString("%.3f", opacity));
    return true;
}

/* The numbers four times a second, so that they can be read; the graph draws
 * itself every frame. */
void hud()
{
    static DWORD last;
    static int level = -1, corner = -1;
    const DWORD now = GetTickCount();
    PerfStats p;
    String t;

    if (level == g_settings.overlay && corner == g_settings.overlay_corner && now - last < 250)
        return;
    Rml::Element *box = s_hud_doc->GetElementById("hud");
    if (level != g_settings.overlay || corner != g_settings.overlay_corner) {
        level = g_settings.overlay;
        corner = g_settings.overlay_corner;
        box->SetClassNames(CreateString("%s %s %s", corner & 1 ? "right" : "left", corner & 2 ? "bottom" : "top",
                                        level >= OVERLAY_GRAPH ? "wide" : level >= OVERLAY_FRAME_TIMES ? "times" : ""));
        s_hud_doc->GetElementById("plot")->SetClass("off", level < OVERLAY_GRAPH);
    }
    last = now;
    perf_read(&p);

    t = CreateString("<fps class=\"%s\">%.0f</fps><unit>fps</unit>", p.fps >= 57 ? "good" : p.fps >= 38 ? "fair" : "poor", p.fps);
    if (level >= OVERLAY_FRAME_TIMES)
        t += CreateString("<ms>%.1f ms</ms>", p.mean.total);
    s_hud_doc->GetElementById("rate")->SetInnerRML(t);

    t = "";
    if (level >= OVERLAY_FRAME_TIMES)
        t += line("Slowest 1%", CreateString("%.0f fps", p.low_fps)) + line("Worst frame", CreateString("%.1f ms", p.worst_ms));
    s_hud_doc->GetElementById("times")->SetInnerRML(t);

    if (level >= OVERLAY_GRAPH) {
        float ms[PERF_HISTORY];
        const int n = perf_history(ms, PERF_HISTORY);
        s_hud_doc->GetElementById("scale")->SetInnerRML(CreateString("%.0f ms", graph_top(ms, n)));
    }

    t = "";
    if (level >= OVERLAY_BREAKDOWN)
        t += "<sub>Each frame</sub>" + line("Game", CreateString("%.1f ms", p.mean.game))
           + line("Drawing", CreateString("%.1f ms", p.mean.draw)) + line("Display", CreateString("%.1f ms", p.mean.present))
           + line("Spare", CreateString("%.1f ms", p.mean.idle)) + line("Graphics card", or_dash("%.1f ms", p.mean.gpu));
    if (level >= OVERLAY_FULL) {
        GpuInfo g;
        gpu_info(&g);
        t += line("Draws", CreateString("%u", p.mean.draws)) + line("Triangles", CreateString("%u", p.mean.tris))
           + line("Textures sent", CreateString("%u, %.1f MB/s", p.mean.uploads, p.upload_mb_s))
           + line("New shaders, 10 s", CreateString("%u", p.mean.shaders))
           + "<sub>Picture</sub>" + line("Drawn at", CreateString("%d × %d", g.draw_w, g.draw_h))
           + line("Shown at", CreateString("%d × %d", g.out_w, g.out_h))
           + line("Mode", String(settings_display_name(g_settings.display_mode)) + (g_settings.vsync ? String(", VSync ") + settings_vsync_name(g_settings.vsync) : String()))
           + "<sub>Computer</sub>" + line("Processor", or_dash("%.0f%%", p.cpu_pct) + ", game " + or_dash("%.0f%%", p.cpu_game_pct))
           + line("Memory", CreateString("%.1f of %.0f GB, game %.1f", p.ram_used_mb / 1024, p.ram_total_mb / 1024, p.ram_game_mb / 1024))
           + "<sub>" + Rml::StringUtilities::EncodeRml(g.name) + "</sub>"
           + line("Load", or_dash("%.0f%%", p.gpu_pct))
           + line("Game's memory", g.vram_mb < 0 ? String("-") : CreateString("%.1f of %.1f GB", g.vram_mb / 1024, g.vram_budget_mb / 1024))
           + line("Clock", or_dash("%.0f MHz", p.gpu_clock_mhz))
           + line("Heat and power", or_dash("%.0f °C", p.gpu_temp_c) + ", " + or_dash("%.0f W", p.gpu_power_w));
    }
    s_hud_doc->GetElementById("more")->SetInnerRML(t);
}

void start(ID3D11Device *dev, int width, int height)
{
    s_state = -1;
    s_render = new RenderInterface_DX11(dev);
    s_render->SetViewport(width, height);
    Rml::SetSystemInterface(&s_log);
    Rml::SetRenderInterface(s_render);
    if (!Rml::Initialise())
        return;
    const struct { const char *name, *family; Rml::Style::FontWeight weight; } FONTS[] = {
        { "UI_FONT", "Alegreya Sans", Rml::Style::FontWeight::Normal },
        { "UI_FONT_BOLD", "Alegreya Sans", Rml::Style::FontWeight::Bold },
        { "UI_FONT_HEAD", "Cinzel", Rml::Style::FontWeight::Normal },
    };
    for (const auto &f : FONTS)
        if (!Rml::LoadFontFace(resource(f.name), f.family, Rml::Style::FontStyle::Normal, f.weight))
            return;
    s_context = Rml::CreateContext("menu", { width, height });
    if (!s_context)
        return;
    auto css = resource("UI_STYLE");
    String tabs;
    for (int i = 0; i < TAB_COUNT; i++)
        tabs += CreateString("<tab tab=\"%d\" id=\"t%d\">%s</tab>", i, i, TABS[i]);
    const String head = "<rml><head><style>" + String((const char *)css.data(), css.size()) + "</style></head>";
    Rml::Factory::RegisterElementInstancer("graph", &s_graph);
    Rml::Factory::RegisterElementInstancer("hold", &s_hold);
    s_hud_doc = s_context->LoadDocumentFromMemory(head + "<body class=\"clear\"><div id=\"hud\"><div id=\"rate\"></div>"
        "<div id=\"times\"></div><div id=\"plot\"><graph></graph><div id=\"scale\"></div></div><div id=\"more\"></div></div></body></rml>");
    s_doc = s_context->LoadDocumentFromMemory(head + "<body><div id=\"panel\">"
        "<div id=\"tabs\">" + tabs + "</div>"
        "<div id=\"body\"><div id=\"list\"></div><div id=\"side\"></div></div>"
        "<div id=\"foot\"></div><div id=\"drop\"></div></div></body></rml>");
    s_ask_doc = s_context->LoadDocumentFromMemory(head + "<body><div id=\"ask\"></div></body></rml>");
    s_note_doc = s_context->LoadDocumentFromMemory(head + "<body class=\"clear\"><div id=\"note\"></div></body></rml>");
    s_skip_doc = s_context->LoadDocumentFromMemory(head + "<body class=\"clear\"><div id=\"skip\"><span>Skip</span><hold></hold></div></body></rml>");
    s_pause_doc = s_context->LoadDocumentFromMemory(head + "<body><div id=\"paused\"><h1>Paused</h1><p id=\"go\"></p></div></body></rml>");
    if (!s_doc || !s_ask_doc || !s_hud_doc || !s_note_doc || !s_skip_doc || !s_pause_doc)
        return;
    for (Rml::ElementDocument *d : { s_doc, s_ask_doc }) {
        d->AddEventListener("click", &s_click);
        d->AddEventListener("mouseover", &s_hover);
    }
    s_state = 1;
}

/* The rows of a tab, once per visit; refresh() fills in what changes. */
void rebuild()
{
    Rml::Element *list = s_doc->GetElementById("list");
    String t;
    s_drop = -1;
    s_rows.clear();
    for (int i = 0; i < (int)s_items.size(); i++) {
        const Item &it = s_items[i];
        if (it.tab != s_tab || (it.shown && !it.shown()))
            continue;
        t += CreateString("<row row=\"%d\" id=\"r%d\"><name>", (int)s_rows.size(), (int)s_rows.size()) + it.label + "</name><note>"
           + WHEN[it.when] + "</note><div class=\"gap\"></div>";
        t += it.count > 1 ? "<arrow step=\"-1\">‹</arrow><value></value><arrow step=\"1\">›</arrow></row>" : "<value></value></row>";
        s_rows.push_back(i);
    }
    if (s_sel[s_tab] >= (int)s_rows.size())
        s_sel[s_tab] = (int)s_rows.size() - 1;
    list->SetInnerRML(t);
    list->SetClass("tight", s_tab == TAB_BUTTONS);
    list->SetScrollTop(0);
    for (int i = 0; i < TAB_COUNT; i++) {
        Rml::Element *e = s_doc->GetElementById(CreateString("t%d", i));
        e->SetClass("on", i == s_tab);
        e->SetProperty("display", tab_shown(i) ? "block" : "none");
    }
}

/* The open dropdown, hung from its row where there is room for it. */
void refresh_drop()
{
    const Item &it = current();
    Rml::Element *drop = s_doc->GetElementById("drop");

    drop->SetClass("open", s_drop >= 0);
    if (s_drop < 0)
        return;
    if (!s_drop_built) {
        const int v = it.get(it.arg);
        const float k = s_context->GetDensityIndependentPixelRatio();
        const float LINE = 36, TOP = 70, BOTTOM = 586;      /* menu.rcss: a choice, and the panel's inside */
        Rml::Element *row = s_doc->GetElementById(CreateString("r%d", s_sel[s_tab]));
        const float y = (row->GetAbsoluteOffset(Rml::BoxArea::Border).y
                         - s_doc->GetElementById("panel")->GetAbsoluteOffset(Rml::BoxArea::Border).y) / k;
        const float tall = row->GetBox().GetSize(Rml::BoxArea::Border).y / k;
        const float h = Rml::Math::Min(it.count, 9) * LINE + 14;
        float at = y + tall + 2;
        String t;
        if (at + h > BOTTOM)
            at = y - h - 2;
        if (at < TOP)
            at = Rml::Math::Max(TOP, BOTTOM - h);
        for (int i = 0; i < it.count; i++)
            t += CreateString("<option choice=\"%d\" id=\"d%d\"%s>", i, i, i == v ? " class=\"now\"" : "") + it.text(it.arg, i) + "</option>";
        drop->SetInnerRML(t);
        drop->SetProperty("top", CreateString("%.1fdp", at));
        drop->SetProperty("height", CreateString("%.1fdp", h));
        s_drop_built = true;
        s_context->Update();
    }
    for (int i = 0; i < it.count; i++)
        s_doc->GetElementById(CreateString("d%d", i))->SetClass("sel", i == s_drop);
    s_doc->GetElementById(CreateString("d%d", s_drop))->ScrollIntoView(
        Rml::ScrollIntoViewOptions{ Rml::ScrollAlignment::Nearest });
}

void refresh_ask()
{
    static const char *const SAVES[] = {
        "Your progress is saved first. Loading it starts you at the last place the game autosaved.",
        "You haven't picked a save slot this time, so <b>nothing will be saved</b>.",
        "You aren't in a level, so there is nothing to save.",
    };
    static const char *const HEAD[] = { "Quit game?", "Restart game?", "Close the game to copy files?", "Close the game to copy files?", "Go back to these saves?" };
    static const char *const YES[] = { "Quit game", "Restart", "Continue", "Continue", "Restore" };
    String t = String("<h1>") + HEAD[s_ask_then] + "</h1><p>";
    if (s_ask == ASK_SAVING)
        t = "<h1>Saving</h1><p>The game closes as soon as it is done.</p>";
    else if (s_ask == ASK_LEAVING)
        t = "<h1>Closing</h1><p>" + String(s_ask_then == THEN_QUIT ? "See you next time." : "Back in a moment.") + "</p>";
    else {
        if (s_ask == ASK_FAILED)
            t = "<h1>The game couldn't save</h1><p>Quit anyway? Anything since your last save would be lost.";
        else
            t += SAVES[s_ask_save];
        t += CreateString("</p><div id=\"answers\"><answer ask=\"0\"%s>%s</answer><answer ask=\"1\"%s>Cancel</answer></div>",
                          s_ask_sel ? "" : " class=\"sel\"", s_ask == ASK_FAILED ? "Quit without saving" : YES[s_ask_then],
                          s_ask_sel ? " class=\"sel\"" : "");
    }
    s_ask_doc->GetElementById("ask")->SetInnerRML(t);
}

void refresh()
{
    const Item &it = current();
    String t;

    for (int i = 0; i < (int)s_rows.size(); i++) {
        const Item &r = s_items[s_rows[i]];
        Rml::Element *e = s_doc->GetElementById(CreateString("r%d", i));
        e->SetClass("sel", i == s_sel[s_tab]);
        e->SetClass("changed", changed(r));
        if (r.count)
            e->QuerySelector("value")->SetInnerRML(r.text(r.arg, r.get(r.arg)));
        if (i == s_sel[s_tab])
            e->ScrollIntoView(Rml::ScrollIntoViewOptions{ Rml::ScrollAlignment::Nearest });
    }

    t = "<h1>" + it.label + "</h1><p>" + it.help + "</p>";
    if (s_tab == TAB_CONTROLS && !save_settings_ready())
        t += "<p class=\"quiet\">The camera's settings and the buttons belong to each save. They are here once you load or start a game.</p>";
    if (s_tab == TAB_BUTTONS)
        t += s_pad == 2 ? ""
                        : "<p>For a DualSense, DualSense Edge or DualShock 4. None is connected right now.</p>";
    if (it.get && it.get(it.arg) == DISPLAY_EXCLUSIVE && it.label == "Display mode" && gpu_exclusive_refused())
        t += "<p class=\"restart\">Windows wouldn't give the game this monitor to itself, so it is running borderless.</p>";
    if (it.when != LIVE)
        t += String("<p class=\"restart\">")
           + (changed(it) ? "Saved. It takes effect the next time you start the game."
                          : it.when == MAYBE ? "Changes are saved, but may only take effect after a restart."
                                             : "Changes are saved, and take effect after a restart.") + "</p>";
    if (it.kind == SLIDER)
        t += "<p class=\"quiet\">From " + it.text(it.arg, 0) + " to " + it.text(it.arg, it.count - 1) + ".</p>";
    if (it.kind == CHOICE) {
        t += "<choices>";
        for (int i = 0; i < it.count; i++) {
            const char *about = it.about ? it.about(i) : "";
            t += "<one><b>" + it.text(it.arg, i) + "</b>" + (*about ? String("<about>") + about + "</about>" : String()) + "</one>";
        }
        t += "</choices>";
    }
    if (it.tab == TAB_QUIT && s_now != NOW_NONE && it.label == "Save now") {
        static const char *const T[] = { "", "Saving…", "Saved.", "The game couldn't save.",
            "You haven't picked a save slot this time, so the game has nowhere to save to.",
            "You aren't in a level, so there is nothing to save." };
        t += String("<p class=\"restart\">") + T[s_now] + "</p>";
    }
    if (it.tab == TAB_DEV && it.kind == ACTION && *dev_said())
        t += String("<p class=\"restart\">") + dev_said() + "</p>";
    s_doc->GetElementById("side")->SetInnerRML(t);
    refresh_drop();

    const bool sony = s_pad == 2;
    auto key = [&](const char *keys, const char *pad, const char *what) {
        t += String("<span><b>") + (s_pad ? pad : keys) + "</b> " + what + "</span>";
    };
    t = "";
    if (s_drop >= 0) {
        key("Up / Down", "Up / Down", "choose");
        key("Enter", sony ? "Cross" : "A", "pick it");
        key("Esc", sony ? "Circle" : "B", "back");
    } else {
        key("Up / Down", "Up / Down", "move");
        if (it.kind != ACTION)
            key("Left / Right", "Left / Right", "change");
        if (it.kind != SLIDER)
            key("Enter", sony ? "Cross" : "A", it.kind == ACTION ? "do it" : "open list");
        key("Q / E", sony ? "L1 / R1" : "LB / RB", "tabs");
        key("F1", sony ? "Circle" : "B", "close");
    }
    s_doc->GetElementById("foot")->SetInnerRML(t);
}

/* ---- input ------------------------------------------------------------- */
enum { DO_NONE, DO_UP, DO_DOWN, DO_LEFT, DO_RIGHT, DO_OK, DO_PREV, DO_NEXT, DO_CLOSE };

void open_menu(bool open)
{
    if (s_state < 0)
        open = false;
    s_open = open;
    s_rebuild = open;
    if (!tab_shown(s_tab))
        s_tab = TAB_CONTROLS;
    s_drop = -1;
    s_now = s_now == NOW_SAVING ? s_now : NOW_NONE;
    input();
}

void act(int what)
{
    if (s_ask) {
        if (s_ask != ASK_QUIT && s_ask != ASK_FAILED)
            return;                             /* on its way out */
        if (what == DO_LEFT || what == DO_RIGHT)
            s_ask_sel = what == DO_RIGHT ? 1 : 0;
        else if (what == DO_CLOSE || (what == DO_OK && s_ask_sel))
            ask_close();
        else if (what == DO_OK)
            ask_quit();
        s_ask_refresh = true;
        return;
    }
    if (!s_open)
        return;
    if (s_rows.empty() && what != DO_CLOSE)      /* not drawn yet */
        return;
    if (s_drop >= 0) {
        const int n = current().count;
        if (what == DO_UP || what == DO_DOWN)
            s_drop = (s_drop + (what == DO_DOWN ? 1 : n - 1)) % n;
        else if (what == DO_OK)
            choose(s_drop);
        else if (what == DO_CLOSE)
            s_drop = -1;
        s_refresh = true;
        return;
    }
    switch (what) {
    case DO_UP:    select_row(s_sel[s_tab] - 1); break;
    case DO_DOWN:  select_row(s_sel[s_tab] + 1); break;
    case DO_LEFT:  change(-1); break;
    case DO_RIGHT: change(1); break;
    case DO_OK:    press(); break;
    case DO_PREV:  select_tab(s_tab - 1); break;
    case DO_NEXT:  select_tab(s_tab + 1); break;
    case DO_CLOSE: open_menu(false); break;
    }
}

void pause_end()
{
    InterlockedExchange(&s_paused, 0);
    input();
}

/* Whether one of the buttons held has this one's job (controller.ini). */
bool sony_does(DWORD held, const char *job)
{
    DWORD bit = 0;
    for (int i = 0; i < s_nbuttons; i++)
        if (!strcmp(sony_button_name(i), job))
            bit = 1u << i;
    for (int i = 0; i < s_nbuttons; i++)
        if ((held >> i & 1) && (sony_map_get(i) & bit))
            return true;
    return false;
}

/* The pad: directions repeat while held, everything else acts once. */
void poll_pad()
{
    static WORD last;
    static DWORD next;
    static int held_dir;
    static bool had_start;
    const WORD chord = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    WORD b, down;
    SHORT lx, ly;
    DWORD sony, now = GetTickCount();
    int kind = xbox_InputOverlayPad(&b, &lx, &ly, &sony), dir;

    /* The PS button, unless controller.ini gives it something to do in the game. */
    if (s_ps >= 0 && (sony & ~s_held & (1u << s_ps)) && !sony_map_get(s_ps)) {
        if (s_ask)
            ask_close();
        else
            ask_open(THEN_QUIT);
    }
    s_held = sony;
    if (kind != s_pad) {
        s_pad = kind;
        s_refresh = true;
    }
    down = b & (WORD)~last;
    if ((b & chord) == chord && (last & chord) != chord && !s_ask)
        open_menu(!s_open);
    last = b;
    if (!s_open && !s_ask) {
        held_dir = DO_NONE;
        if (s_paused) {
            const bool start = (b & XINPUT_GAMEPAD_START) || (kind == 2 && sony_does(sony, "Options"));
            if (s_pause_held)
                s_pause_held = start;
            else if ((start && !had_start) || (down & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B)))
                pause_end();
            had_start = start;
        }
        return;
    }
    dir = (b & XINPUT_GAMEPAD_DPAD_UP) || ly > 18000 ? DO_UP
        : (b & XINPUT_GAMEPAD_DPAD_DOWN) || ly < -18000 ? DO_DOWN
        : (b & XINPUT_GAMEPAD_DPAD_LEFT) || lx < -18000 ? DO_LEFT
        : (b & XINPUT_GAMEPAD_DPAD_RIGHT) || lx > 18000 ? DO_RIGHT : DO_NONE;
    if (dir != held_dir) {
        held_dir = dir;
        next = now + 380;
        act(dir);
    } else if (dir && (LONG)(now - next) >= 0) {
        next = now + 110;
        act(dir);
    }
    if (down & XINPUT_GAMEPAD_LEFT_SHOULDER)
        act(DO_PREV);
    else if (down & XINPUT_GAMEPAD_RIGHT_SHOULDER)
        act(DO_NEXT);
    else if (down & XINPUT_GAMEPAD_A)
        act(DO_OK);
    else if (down & XINPUT_GAMEPAD_B)
        act(DO_CLOSE);
}

} /* namespace */

int menu_up(void)
{
    return s_open || s_ask || s_paused;
}

void menu_pause(void)
{
    if (s_state < 0 || s_paused)
        return;
    s_pause_held = true;
    s_paused_at = GetTickCount();
    InterlockedExchange(&s_paused, 1);
    input();
}

void menu_skip(float part)
{
    s_skip_part = part < 0 ? 0 : part;
    s_skip_over = part < 0;
    InterlockedExchange(&s_skip_at, (LONG)((GetTickCount() - 1) | 1));
}

int menu_message(HWND h, UINT m, WPARAM w, LPARAM l)
{
    const bool repeat = (l & (1 << 30)) != 0;
    (void)h;

    if (m == WM_KEYDOWN && w == VK_F1) {
        if (!repeat && s_ask)
            ask_close();
        else if (!repeat)
            open_menu(!s_open);
        return 1;
    }
    if (s_paused && !s_open && !s_ask) {
        const char *key = mkb_binding_label(MKB_START);
        const bool on = w == VK_ESCAPE || w == VK_RETURN || w == VK_SPACE || (key && !key[1] && (WPARAM)key[0] == w);
        if (m == WM_KEYDOWN && on && !repeat && GetTickCount() - s_paused_at > 150)
            pause_end();
        return m == WM_KEYDOWN && w != VK_F11 && w != VK_F12;
    }
    if ((!s_open && !s_ask) || (m == WM_KEYDOWN && (w == VK_F11 || w == VK_F12)))
        return 0;
    switch (m) {
    case WM_KEYDOWN:
        switch (w) {
        case VK_UP:     act(DO_UP); break;
        case VK_DOWN:   act(DO_DOWN); break;
        case VK_LEFT:   act(DO_LEFT); break;
        case VK_RIGHT:  act(DO_RIGHT); break;
        case VK_RETURN: case VK_SPACE:  if (!repeat) act(DO_OK); break;
        case VK_ESCAPE: case VK_BACK:   if (!repeat) act(DO_CLOSE); break;
        case 'Q': case VK_PRIOR:        act(DO_PREV); break;
        case 'E': case VK_NEXT: case VK_TAB: act(DO_NEXT); break;
        }
        return 1;
    case WM_KEYUP:
    case WM_CHAR:
        return 1;
    }
    if (!s_context)
        return 0;
    switch (m) {
    case WM_MOUSEMOVE:
        s_moving = true;
        s_context->ProcessMouseMove((short)LOWORD(l), (short)HIWORD(l), 0);
        s_moving = false;
        return 1;
    case WM_LBUTTONDOWN:
        s_context->ProcessMouseButtonDown(0, 0);
        return 1;
    case WM_LBUTTONUP:
        s_context->ProcessMouseButtonUp(0, 0);
        return 1;
    case WM_MOUSEWHEEL:
        s_context->ProcessMouseWheel(Rml::Vector2f(0, -(float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA), 0);
        return 1;
    case WM_MOUSELEAVE:
        s_context->ProcessMouseLeave();
        return 1;
    }
    return 0;
}

void menu_note(const char *text)
{
    s_note = text;
    InterlockedExchange(&s_note_new, 1);
}

static void show(Rml::ElementDocument *d, bool on)
{
    if (d->IsVisible() == on)
        return;
    if (on) {
        d->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        d->PullToFront();
    } else
        d->Hide();
}

void menu_frame(ID3D11Device *dev, ID3D11RenderTargetView *back, int width, int height)
{
    static SpyroSettings seen;
    static int cw, ch;
    static int refused;
    static const char *said;

    if (s_items.empty()) {
        s_start = seen = g_settings;
        s_speed = settings_get_mkb("sens", 1.0);
        s_invert = settings_get_mkb("invert_y", 0.0) != 0.0;
        invert_mouse();
        for (; sony_button_name(s_nbuttons); s_nbuttons++)
            if (!strcmp(sony_button_name(s_nbuttons), "PS"))
                s_ps = s_nbuttons;
        add_items();
    }
    poll_pad();
    follow_save();
    const bool noted = note(), skip = skipping(), paused = s_paused && !s_open && !s_ask;
    if ((!s_open && !s_ask && !g_settings.overlay && !noted && !skip && !paused) || s_state < 0 || width < 1 || height < 1)
        return;
    if (!s_state) {
        start(dev, width, height);
        if (s_state < 0) {
            fprintf(stderr, "[menu] could not start\n");
            s_ask = ASK_NONE;
            s_paused = 0;
            open_menu(false);
            return;
        }
    }
    if (width != cw || height != ch) {
        float k = Rml::Math::Min((float)width / 1280.0f, (float)height / 720.0f);
        cw = width;
        ch = height;
        s_render->SetViewport(width, height);
        s_context->SetDimensions({ width, height });
        s_context->SetDensityIndependentPixelRatio(k);
        s_drop_built = false;
        s_refresh = true;
    }
    if (memcmp(&seen, &g_settings, sizeof seen)) {      /* a choice here, Alt+Enter, a dragged window */
        if (seen.display_mode != g_settings.display_mode)
            s_rebuild = true;                           /* the window's rows come or go */
        seen = g_settings;
        s_refresh = true;
    }
    if (said != dev_said()) {
        said = dev_said();
        s_refresh = true;
    }
    if (s_close && !dev_busy()) {
        s_close = false;
        if (s_open && !*dev_said())
            open_menu(false);
    }
    if (refused != gpu_exclusive_refused()) {
        refused = gpu_exclusive_refused();
        s_refresh = true;
    }
    if (g_settings.overlay)
        hud();
    if (s_open && s_rebuild) {
        rebuild();
        s_refresh = true;
        s_rebuild = false;
    }
    show(s_hud_doc, g_settings.overlay != OVERLAY_OFF);
    show(s_note_doc, noted);
    show(s_skip_doc, skip && !s_paused);
    if (paused) {
        char button[64];
        static String told;
        const String t = prompts_pause_button(button, sizeof button) ? String("<b>") + button + "</b> to continue" : String("Press a button to continue");
        if (t != told)
            s_pause_doc->GetElementById("go")->SetInnerRML(told = t);
    }
    show(s_pause_doc, paused);
    show(s_doc, s_open);
    show(s_ask_doc, s_ask != ASK_NONE);
    if (s_open && s_refresh) {
        s_context->Update();            /* laid out, so that scrolling to a row works */
        refresh();
        s_refresh = false;
    }
    if (s_ask && s_ask_refresh) {
        refresh_ask();
        s_ask_refresh = false;
    }
    s_context->Update();
    s_render->BeginFrame();
    s_context->Render();
    s_render->EndFrame(back);
}
