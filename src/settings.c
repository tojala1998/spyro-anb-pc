/*
 * spyro.ini: see settings.h.
 *
 * The format is the plain key = value most PC games use, with ; comments and
 * [section] headers that are there for the reader only: keys are unique, so
 * a key moved to another section still works. Unknown keys are left alone,
 * and a value out of range falls back to its default.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "settings.h"

SpyroSettings g_settings = {
    .display_mode   = DISPLAY_BORDERLESS,
    .last_full      = DISPLAY_BORDERLESS,
    .monitor        = 0,
    .window_width   = 1280,
    .window_height  = 720,
    .render_height  = 0,
    .frame_rate     = FRAME_RATE_MONITOR,
    .vsync          = VSYNC_ON,
    .texture_filter = 16,
    .sound_volume   = -1,
    .music_volume   = -1,
    .subtitles      = -1,
    .antialiasing   = 1,
    .sharp_scaling  = 1,
    .glow           = 0,
    .widescreen     = 1,
    .checkpoint_notes = 1,
    .light_bar      = 1,
    .keyboard_mouse = 1,
    .overlay_corner = CORNER_TOP_LEFT,
    .skip_cutscenes = 1,
    .extra_checkpoints = 1,
    .skip_intros    = 1,
    .language       = LANGUAGE_AUTO,
};

static const char *const AWAY_NAMES[AWAY_COUNT] = { "Play", "Mute", "Pause" };
static const char *const OCCLUSION_NAMES[OCCLUSION_COUNT] = { "Off", "Medium", "High" };
static const char *const DAMAGE_NAMES[DAMAGE_COUNT] = { "Normal", "Quarter", "Half", "More", "Double" };

const char *settings_away_name(int what)
{
    return AWAY_NAMES[what >= 0 && what < AWAY_COUNT ? what : AWAY_PLAY];
}

const char *settings_occlusion_name(int level)
{
    return OCCLUSION_NAMES[level >= 0 && level < OCCLUSION_COUNT ? level : OCCLUSION_OFF];
}

const char *settings_damage_name(int damage)
{
    return DAMAGE_NAMES[damage >= 0 && damage < DAMAGE_COUNT ? damage : DAMAGE_NORMAL];
}

static const char *const VSYNC_NAMES[VSYNC_COUNT] = { "Off", "On", "VRR", "Even" };

const char *settings_vsync_name(int mode)
{
    return VSYNC_NAMES[mode >= 0 && mode < VSYNC_COUNT ? mode : VSYNC_OFF];
}

void settings_set_frame_rate(int rate)
{
    char t[16];
    snprintf(t, sizeof t, "%d", rate);
    g_settings.frame_rate = rate;
    settings_set_str("FrameRate", !rate ? "Original" : rate == FRAME_RATE_MONITOR ? "Monitor" : rate < 0 ? "Unlimited" : t);
}

int settings_frame_rate_unlocked(void)
{
    return g_settings.frame_rate != 0 || g_settings.vsync == VSYNC_EVEN;
}

static const char *const DISPLAY_NAMES[DISPLAY_COUNT] = { "Windowed", "Borderless", "Exclusive" };

const char *settings_display_name(int mode)
{
    return mode >= 0 && mode < DISPLAY_COUNT ? DISPLAY_NAMES[mode] : DISPLAY_NAMES[DISPLAY_BORDERLESS];
}

const int g_render_heights[SETTINGS_RESOLUTIONS] = { 0, 480, 720, 1080, 1440, 2160, 2880 };

void settings_render_size(int height, float shape, int area_w, int area_h, int *w, int *h)
{
    const int original = height == 480;     /* the console's own 640x480, which it stretches */

    if (height <= 0) {
        height = (int)((float)area_w / shape + 0.5f);
        if (height > area_h)
            height = area_h;
        if (height < 480)
            height = 480;
        if (height > 2880)
            height = 2880;
    }
    *h = height;
    *w = original ? 640 : (int)((float)height * shape + 0.5f);
}

static const char *const OVERLAY_NAMES[OVERLAY_COUNT] = { "Off", "FPS", "FrameTimes", "Graph", "Breakdown", "Full" };

const char *settings_overlay_name(int level)
{
    return level >= 0 && level < OVERLAY_COUNT ? OVERLAY_NAMES[level] : OVERLAY_NAMES[0];
}

static const char *const CORNER_NAMES[CORNER_COUNT] = { "TopLeft", "TopRight", "BottomLeft", "BottomRight" };

const char *settings_corner_name(int corner)
{
    return corner >= 0 && corner < CORNER_COUNT ? CORNER_NAMES[corner] : CORNER_NAMES[0];
}

static const char *const PROMPTS_NAMES[PROMPTS_COUNT] = { "Auto", "Xbox", "PlayStation", "Switch" };

const char *settings_prompts_name(int prompts)
{
    return prompts >= 0 && prompts < PROMPTS_COUNT ? PROMPTS_NAMES[prompts] : PROMPTS_NAMES[0];
}

static const char *const LANGUAGE_NAMES[LANGUAGE_COUNT] = {
    "Auto", "English", "French", "Spanish", "German", "Italian", "Dutch",
};

const char *settings_language_name(int language)
{
    return language >= 0 && language < LANGUAGE_COUNT ? LANGUAGE_NAMES[language] : LANGUAGE_NAMES[0];
}

int settings_language_resolve(int language)
{
    if (language > LANGUAGE_AUTO && language < LANGUAGE_COUNT)
        return language;
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_FRENCH:  return LANGUAGE_FRENCH;
    case LANG_SPANISH: return LANGUAGE_SPANISH;
    case LANG_GERMAN:  return LANGUAGE_GERMAN;
    case LANG_ITALIAN: return LANGUAGE_ITALIAN;
    case LANG_DUTCH:   return LANGUAGE_DUTCH;
    default:           return LANGUAGE_ENGLISH;
    }
}

static const char DEFAULT_FILE[] =
    "; The Legend of Spyro: A New Beginning -- settings\r\n"
    "; Delete this file to get the defaults back.\r\n"
    "\r\n"
    "[Display]\r\n"
    "; Windowed, Borderless (fullscreen, and quick to switch away from) or Exclusive\r\n"
    "; (fullscreen, and the game has the monitor to itself). F11 or Alt+Enter\r\n"
    "; switches between a window and the fullscreen mode you used last.\r\n"
    "DisplayMode = Borderless\r\n"
    "LastFullscreen = Borderless\r\n"
    "; The monitor to open on: 0 is your main one, 1 and up the others. The game\r\n"
    "; writes the one it was on when you closed it.\r\n"
    "Monitor = 0\r\n"
    "; Window size in windowed mode. Remembered when you resize the window.\r\n"
    "WindowWidth = 1280\r\n"
    "WindowHeight = 720\r\n"
    "; 1 = the game's own widescreen mode. 0 = the original 4:3.\r\n"
    "Widescreen = 1\r\n"
    "; In widescreen: Auto fills any screen or window (16:10, 21:9, 32:9 and so on),\r\n"
    "; 16:9 keeps the Xbox's shape, with black bars where it doesn't fit.\r\n"
    "AspectRatio = Auto\r\n"
    "; How many lines the game is drawn with: Auto (your screen's or window's), 480\r\n"
    "; (the original), 720, 1080, 1440, 2160 (4K) or 2880. Above your monitor's own\r\n"
    "; resolution the picture is scaled down, which smooths jagged edges.\r\n"
    "RenderResolution = Auto\r\n"
    "; How many frames per second: Monitor (its refresh rate), Original (59.94, the\r\n"
    "; Xbox's), Unlimited or a number from 30 to 500.\r\n"
    "FrameRate = Monitor\r\n"
    "; Off, On (no tearing, can add a little input lag), VRR (for a G-Sync or FreeSync\r\n"
    "; monitor) or Even (every frame stays on the monitor for equally long).\r\n"
    "VSync = On\r\n"
    "; Degrees added to the camera's angle, 0 to 40. Scenes keep their own.\r\n"
    "FieldOfView = 0\r\n"
    "; Sharper ground and walls at a slant: 2, 4, 8 or 16, or 0 for the original's.\r\n"
    "TextureFiltering = 16\r\n"
    "; Smooths jagged edges: Off or SMAA.\r\n"
    "AntiAliasing = SMAA\r\n"
    "; How the picture is fitted to the window: Smooth (the original port's) or Sharp.\r\n"
    "Scaling = Sharp\r\n"
    "; Sharpens the picture, 0 to 100.\r\n"
    "Sharpness = 0\r\n"
    "; Light spilling from bright things such as fire and crystals, in percent: 0 (off, as the original) to 100.\r\n"
    "Glow = 0\r\n"
    "; Soft shade in corners and creases: Off, Medium or High.\r\n"
    "AmbientOcclusion = Off\r\n"
    "\r\n"
    "[Interface]\r\n"
    "; Performance numbers over the game, each with what the one before it shows:\r\n"
    "; Off, FPS, FrameTimes, Graph, Breakdown or Full.\r\n"
    "PerformanceOverlay = Off\r\n"
    "; Where: TopLeft, TopRight, BottomLeft or BottomRight.\r\n"
    "OverlayPosition = TopLeft\r\n"
    "; 0 = no health and magic on the screen. F10 switches.\r\n"
    "HUD = 1\r\n"
    "; 1 = a few words when one of the extra checkpoints is reached.\r\n"
    "CheckpointNotes = 1\r\n"
    "\r\n"
    "[Controls]\r\n"
    "; 1 = keyboard and mouse play as player 1, alongside any controller.\r\n"
    "; Key bindings are in mkb.ini beside the game.\r\n"
    "KeyboardMouse = 1\r\n"
    "; Controller buttons in the game's prompts: Auto, Xbox, PlayStation or Switch.\r\n"
    "; Auto shows the buttons of a connected Sony or Nintendo controller, Xbox otherwise.\r\n"
    "; Choose PlayStation for a PS2 controller on an adapter, which can't be told apart.\r\n"
    "ButtonPrompts = Auto\r\n"
    "\r\n"
    "; 1 = the right stick's up and down move the camera the other way around. This,\r\n"
    "; mkb.ini's mouse settings and controller.ini belong to the save played last:\r\n"
    "; loading another one brings its own back.\r\n"
    "InvertCameraY = 0\r\n"
    "; 1 = the light bar of a PlayStation controller shows the breath in use, and\r\n"
    "; blinks red when Spyro is nearly out of health.\r\n"
    "LightBar = 1\r\n"
    "\r\n"
    "[Game]\r\n"
    "; The options of the game's own menu, for every save alike: 0 to 100, and 0 or 1.\r\n"
    "; Empty leaves them to the save until one is loaded.\r\n"
    "SoundVolume =\r\n"
    "MusicVolume =\r\n"
    "Subtitles =\r\n"
    "; 1 = holding Cross (A on an Xbox controller, Space on the keyboard) for a\r\n"
    "; second skips any cutscene. 0 = only the ones the game itself lets you skip, its own way.\r\n"
    "SkipCutscenes = 1\r\n"
    "; 1 = saves before and after a fight, and dying or loading comes back there; also more\r\n"
    "; places to save and come back to in the levels on foot. 0 = only the game's own.\r\n"
    "; Munitions Forge and the bosses have no saves around their fights.\r\n"
    "; A save that leaves you stuck starts its section over when it is loaded with 0.\r\n"
    "ExtraCheckpoints = 1\r\n"
    "; What hits take from Spyro: Normal, Quarter, Half, More (one and a half times)\r\n"
    "; or Double.\r\n"
    "Damage = Normal\r\n"
    "; 1 = the long fights end sooner: a wave is as big as ever, but fewer enemies\r\n"
    "; come after it. 0 = the game's own number.\r\n"
    "ReducedEnemies = 0\r\n"
    "; 1 = leaders, commanders, brutes and other tough enemies take fewer hits, which\r\n"
    "; makes the game easier. Soldiers and bosses stay as they are. 0 = the original.\r\n"
    "WeakerEnemies = 0\r\n"
    "; When you switch to another window: Play (the game goes on), Mute or Pause.\r\n"
    "WhenAway = Play\r\n"
    "; 1 = start at the title screen, without the company logo movies.\r\n"
    "SkipIntros = 1\r\n"
    "; Text language: Auto, English, French, Spanish, German, Italian or Dutch.\r\n"
    "; Auto follows the Windows display language, and English when the game lacks it.\r\n"
    "Language = Auto\r\n"
    "; The console the game thinks it runs on: US or PAL. On a European (PAL) Xbox\r\n"
    "; the game takes its language from the console and switches everything it has\r\n"
    "; for it; on a US one it only knows English and Language is applied by the port.\r\n"
    "; PAL still runs at 60 Hz (the console's PAL60 setting).\r\n"
    "Console = US\r\n"
    "\r\n"
    "[Troubleshooting]\r\n"
    "; 1 = write spyro.log beside the game, for bug reports. It costs a little speed.\r\n"
    "Log = 0\r\n";

/* The keyboard and mouse layout, read by the runtime's input layer
 * (mkb_input.c). Glyph names in the comments are the game's own prompts. */
static const char DEFAULT_MKB[] =
    "; The Legend of Spyro: A New Beginning -- keyboard and mouse\r\n"
    "; Delete this file to get the defaults back.\r\n"
    ";\r\n"
    "; Each line gives an Xbox controller input up to four keys or mouse\r\n"
    "; buttons, separated by commas. Leave the right side empty to unbind.\r\n"
    "; Names: A-Z, 0-9, F1-F12 (F1 and F9 to F12 are taken by the port), Space,\r\n"
    "; Enter, Esc, Tab, Backspace, CapsLock, Shift, LShift, RShift, Ctrl, LCtrl,\r\n"
    "; RCtrl, Alt, LAlt, RAlt, Up, Down, Left, Right, Insert, Delete, Home, End,\r\n"
    "; PageUp, PageDown, Num0-Num9, Mouse1 (left), Mouse2 (right), Mouse3\r\n"
    "; (middle), Mouse4, Mouse5, WheelUp, WheelDown.\r\n"
    "; The on-screen button prompts show the first key of each line.\r\n"
    "\r\n"
    "[Mouse]\r\n"
    "; The mouse turns the camera.\r\n"
    "sens = 1.0\r\n"
    "invert_y = 0\r\n"
    "\r\n"
    "[Movement]\r\n"
    "MoveForward = W\r\n"
    "MoveBack = S\r\n"
    "MoveLeft = A\r\n"
    "MoveRight = D\r\n"
    "; Camera from the keyboard, for playing without a mouse.\r\n"
    "CameraUp =\r\n"
    "CameraDown =\r\n"
    "CameraLeft =\r\n"
    "CameraRight =\r\n"
    "\r\n"
    "[Actions]\r\n"
    "; Jump, glide; confirm in menus.\r\n"
    "A = Space, Enter\r\n"
    "; Melee attack; back in menus.\r\n"
    "B = Mouse1, Backspace\r\n"
    "; Breath (hold).\r\n"
    "X = Mouse2\r\n"
    "; Ranged breath shot.\r\n"
    "Y = E, Mouse3\r\n"
    "; Charge, speed up.\r\n"
    "RightTrigger = Shift\r\n"
    "; Strafe, slow down.\r\n"
    "LeftTrigger = Ctrl\r\n"
    "; Fury.\r\n"
    "Black = F\r\n"
    "White = R\r\n"
    "LeftStickClick =\r\n"
    "RightStickClick = Mouse4\r\n"
    "\r\n"
    "[Menus and breaths]\r\n"
    "; Move in menus; select a breath element (1-4 work too).\r\n"
    "DpadUp = Up, 1\r\n"
    "DpadRight = Right, 2\r\n"
    "DpadDown = Down, 3\r\n"
    "DpadLeft = Left, 4\r\n"
    "Start = Esc\r\n"
    "Back = Tab\r\n";

/* The PlayStation controller layout, read by the runtime (hid_sony.c). */
static const char DEFAULT_PAD[] =
    "; The Legend of Spyro: A New Beginning -- PlayStation controller layout\r\n"
    "; For a DualSense, DualSense Edge or DualShock 4 over USB or Bluetooth.\r\n"
    "; Delete this file to get the defaults back. Changes apply about two seconds\r\n"
    "; after you save, even while the game is running.\r\n"
    "; This is the layout of the save played last: loading another brings its own.\r\n"
    ";\r\n"
    "; Each line is a button on the controller = the button whose job it does while\r\n"
    "; you play. Several, separated by commas, press together. None turns it off. In\r\n"
    "; menus and cutscenes every button stays itself. F1, Buttons sets these too.\r\n"
    "; The jobs: Cross jumps and glides, Circle attacks, Square breathes, Triangle is\r\n"
    "; the long-range breath, L1 Fury, R2 charges and speeds up, L2 strafes and slows\r\n"
    "; down, Up, Right, Down and Left choose fire, electricity, ice and earth, and\r\n"
    "; Options pauses. The game has no use for R1, L3, R3 and Create.\r\n"
    "\r\n"
    "[DualSense Edge]\r\n"
    "; The buttons on the back. As set, you can jump and attack without taking\r\n"
    "; your thumb off the camera stick.\r\n"
    "BackLeft = Cross\r\n"
    "BackRight = Circle\r\n"
    "; The Fn buttons under the sticks. The controller itself uses them for\r\n"
    "; switching profiles and volume.\r\n"
    "FnLeft = None\r\n"
    "FnRight = None\r\n"
    "\r\n"
    "[Buttons]\r\n"
    "; Jump, glide.\r\n"
    "Cross = Cross\r\n"
    "; Melee attack.\r\n"
    "Circle = Circle\r\n"
    "; Breath (hold).\r\n"
    "Square = Square\r\n"
    "; Ranged breath shot.\r\n"
    "Triangle = Triangle\r\n"
    "; Fury.\r\n"
    "L1 = L1\r\n"
    "; Nothing.\r\n"
    "R1 = R1\r\n"
    "; Strafe, slow down.\r\n"
    "L2 = L2\r\n"
    "; Charge, speed up.\r\n"
    "R2 = R2\r\n"
    "L3 = L3\r\n"
    "R3 = R3\r\n"
    "; Choose a breath: fire, electricity, ice, earth.\r\n"
    "Up = Up\r\n"
    "Right = Right\r\n"
    "Down = Down\r\n"
    "Left = Left\r\n"
    "; Pause.\r\n"
    "Options = Options\r\n"
    "Create = Create\r\n"
    "Touchpad = Create\r\n"
    "Mute = None\r\n"
    "; While this is None, the PS button asks whether to save and quit.\r\n"
    "PS = None\r\n";

static char s_path[MAX_PATH];
static char s_mkb_path[MAX_PATH];
static char s_pad_path[MAX_PATH];

static int beside_exe(char *out, size_t cap, const char *name)
{
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    char *slash;

    if (!n || n >= cap)
        return 0;
    slash = strrchr(out, '\\');
    if (!slash || (size_t)(slash + 1 - out) + strlen(name) + 1 > cap)
        return 0;
    strcpy(slash + 1, name);
    return 1;
}

static int ini_path(void)
{
    return s_path[0] || beside_exe(s_path, sizeof s_path, "spyro.ini");
}

static int mkb_path(void)
{
    return s_mkb_path[0] || beside_exe(s_mkb_path, sizeof s_mkb_path, "mkb.ini");
}

static int pad_path(void)
{
    return s_pad_path[0] || beside_exe(s_pad_path, sizeof s_pad_path, "controller.ini");
}

/* Writes a file's defaults unless it is already there. */
static void ensure_file(const char *path, const char *text, size_t n)
{
    FILE *f = fopen(path, "rb");
    if (!f && (f = fopen(path, "wb")) != NULL)
        fwrite(text, 1, n, f);
    if (f)
        fclose(f);
}

void settings_ensure_mkb(void)
{
    if (mkb_path())
        ensure_file(s_mkb_path, DEFAULT_MKB, sizeof DEFAULT_MKB - 1);
    if (pad_path())
        ensure_file(s_pad_path, DEFAULT_PAD, sizeof DEFAULT_PAD - 1);
}

static void trim(char **s)
{
    char *e;
    while (**s == ' ' || **s == '\t')
        (*s)++;
    e = *s + strlen(*s);
    while (e > *s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'))
        *--e = 0;
}

static int s_has_mode, s_has_resolution;

static void apply(const char *k, const char *v)
{
    int n = atoi(v);

    /* Fullscreen and RenderScale are what older files have. */
    if (!_stricmp(k, "DisplayMode")) {
        int i;
        for (i = 0; i < DISPLAY_COUNT; i++)
            if (!_stricmp(v, DISPLAY_NAMES[i])) {
                g_settings.display_mode = i;
                s_has_mode = 1;
            }
    }
    else if (!_stricmp(k, "LastFullscreen"))
        g_settings.last_full = !_stricmp(v, DISPLAY_NAMES[DISPLAY_EXCLUSIVE]) ? DISPLAY_EXCLUSIVE : DISPLAY_BORDERLESS;
    else if (!_stricmp(k, "Fullscreen")) {
        if (!s_has_mode)
            g_settings.display_mode = n ? DISPLAY_BORDERLESS : DISPLAY_WINDOWED;
    }
    else if (!_stricmp(k, "Monitor") && n >= 0 && n < 16)
        g_settings.monitor = n;
    else if (!_stricmp(k, "WindowWidth") && n >= 320 && n <= 16384)
        g_settings.window_width = n;
    else if (!_stricmp(k, "WindowHeight") && n >= 240 && n <= 16384)
        g_settings.window_height = n;
    else if (!_stricmp(k, "RenderResolution")) {
        if (!_stricmp(v, "Auto") || (n >= 480 && n <= 2880)) {
            g_settings.render_height = n;
            s_has_resolution = 1;
        }
    }
    else if (!_stricmp(k, "RenderScale")) {
        if (!s_has_resolution && n >= 0 && n <= 4)
            g_settings.render_height = g_render_heights[n];
    }
    else if (!_stricmp(k, "Widescreen"))
        g_settings.widescreen = n != 0;
    else if (!_stricmp(k, "AspectRatio"))
        g_settings.aspect = !_stricmp(v, "16:9") ? ASPECT_16_9 : ASPECT_FIT;
    else if (!_stricmp(k, "FrameRate")) {
        if (!_stricmp(v, "Original"))
            g_settings.frame_rate = 0;
        else if (!_stricmp(v, "Unlimited"))
            g_settings.frame_rate = -1;
        else if (!_stricmp(v, "Monitor"))
            g_settings.frame_rate = FRAME_RATE_MONITOR;
        else if (n >= FRAME_RATE_MIN && n <= FRAME_RATE_MAX)
            g_settings.frame_rate = n;
    }
    else if (!_stricmp(k, "VSync")) {
        int i;
        g_settings.vsync = n ? VSYNC_ON : VSYNC_OFF;    /* 0 and 1 are what older files have */
        for (i = 0; i < VSYNC_COUNT; i++)
            if (!_stricmp(v, VSYNC_NAMES[i]))
                g_settings.vsync = i;
    }
    else if (!_stricmp(k, "KeyboardMouse"))
        g_settings.keyboard_mouse = n != 0;
    else if (!_stricmp(k, "PerformanceOverlay")) {
        int i;
        for (i = 0; i < OVERLAY_COUNT; i++)
            if (!_stricmp(v, OVERLAY_NAMES[i]))
                g_settings.overlay = i;
    }
    else if (!_stricmp(k, "OverlayPosition")) {
        int i;
        for (i = 0; i < CORNER_COUNT; i++)
            if (!_stricmp(v, CORNER_NAMES[i]))
                g_settings.overlay_corner = i;
    }
    else if (!_stricmp(k, "SkipCutscenes"))
        g_settings.skip_cutscenes = n != 0;
    else if (!_stricmp(k, "FieldOfView"))
        g_settings.field_of_view = n >= 0 && n <= FIELD_OF_VIEW_MAX ? n : 0;
    else if (!_stricmp(k, "TextureFiltering"))
        g_settings.texture_filter = n == 0 || n == 2 || n == 4 || n == 8 || n == 16 ? n : 16;
    else if (!_stricmp(k, "AntiAliasing"))
        g_settings.antialiasing = _stricmp(v, "Off") != 0 && _stricmp(v, "0") != 0;
    else if (!_stricmp(k, "Scaling"))
        g_settings.sharp_scaling = _stricmp(v, "Smooth") != 0;
    else if (!_stricmp(k, "Sharpness"))
        g_settings.sharpness = n >= 0 && n <= 100 ? n : 0;
    else if (!_stricmp(k, "Glow"))
        g_settings.glow = n >= 0 && n <= GLOW_MAX ? n : 0;
    else if (!_stricmp(k, "AmbientOcclusion")) {
        int i;
        for (i = 0; i < OCCLUSION_COUNT; i++)
            if (!_stricmp(v, OCCLUSION_NAMES[i]))
                g_settings.occlusion = i;
    }
    else if (!_stricmp(k, "HUD"))
        g_settings.hide_hud = n == 0;
    else if (!_stricmp(k, "CheckpointNotes"))
        g_settings.checkpoint_notes = n != 0;
    else if (!_stricmp(k, "LightBar"))
        g_settings.light_bar = n != 0;
    else if (!_stricmp(k, "WhenAway")) {
        int i;
        for (i = 0; i < AWAY_COUNT; i++)
            if (!_stricmp(v, AWAY_NAMES[i]))
                g_settings.when_away = i;
    }
    else if (!_stricmp(k, "Damage")) {
        int i;
        for (i = 0; i < DAMAGE_COUNT; i++)
            if (!_stricmp(v, DAMAGE_NAMES[i]))
                g_settings.damage = i;
    }
    else if (!_stricmp(k, "ReducedEnemies"))
        g_settings.reduced_enemies = n != 0;
    else if (!_stricmp(k, "WeakerEnemies"))
        g_settings.weaker_enemies = n != 0;
    else if (!_stricmp(k, "InvertCameraY"))
        g_settings.invert_camera_y = n != 0;
    else if (!_stricmp(k, "SoundVolume"))
        g_settings.sound_volume = *v ? n : -1;
    else if (!_stricmp(k, "MusicVolume"))
        g_settings.music_volume = *v ? n : -1;
    else if (!_stricmp(k, "Subtitles"))
        g_settings.subtitles = *v ? n != 0 : -1;
    else if (!_stricmp(k, "ExtraCheckpoints"))
        g_settings.extra_checkpoints = n != 0;
    else if (!_stricmp(k, "SkipIntros"))
        g_settings.skip_intros = n != 0;
    else if (!_stricmp(k, "Console"))
        g_settings.pal = !_stricmp(v, "PAL");
    else if (!_stricmp(k, "Log"))
        g_settings.log = n != 0;
    else if (!_stricmp(k, "ButtonPrompts")) {
        int i;
        for (i = 0; i < PROMPTS_COUNT; i++)
            if (!_stricmp(v, PROMPTS_NAMES[i]))
                g_settings.button_prompts = i;
    }
    else if (!_stricmp(k, "Language")) {
        int i;
        for (i = 0; i < LANGUAGE_COUNT; i++)
            if (!_stricmp(v, LANGUAGE_NAMES[i]))
                g_settings.language = i;
    }
}

void settings_load(void)
{
    FILE *f;
    char line[256];

    if (!ini_path())
        return;
    f = fopen(s_path, "rb");
    if (!f) {
        f = fopen(s_path, "wb");
        if (f) {
            fwrite(DEFAULT_FILE, 1, sizeof DEFAULT_FILE - 1, f);
            fclose(f);
        }
        return;
    }
    while (fgets(line, sizeof line, f)) {
        char *k = line, *v, *eq;
        trim(&k);
        if (!*k || *k == ';' || *k == '#' || *k == '[')
            continue;
        eq = strchr(k, '=');
        if (!eq)
            continue;
        *eq = 0;
        v = eq + 1;
        trim(&k);
        trim(&v);
        apply(k, v);
    }
    fclose(f);
}

/* Line by line, replacing the value of the key's line and keeping the rest
 * (comments, other keys, the reader's own edits) as it was. */
static void set_line(const char *path, const char *dflt, const char *key, const char *value)
{
    FILE *f;
    char *buf = NULL, *out, *p;
    long size = 0;
    size_t klen = strlen(key), used = 0, cap;
    int found = 0;

    f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        fseek(f, 0, SEEK_SET);
        buf = (char *)malloc((size_t)size + 1);
        if (!buf) {
            fclose(f);
            return;
        }
        size = (long)fread(buf, 1, (size_t)size, f);
        buf[size] = 0;
        fclose(f);
    } else {
        buf = _strdup(dflt);
        if (!buf)
            return;
        size = (long)strlen(buf);
    }
    cap = (size_t)size + klen + strlen(value) + 32;
    out = (char *)malloc(cap);
    if (!out) {
        free(buf);
        return;
    }
    for (p = buf; *p; ) {
        char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) + 1 : strlen(p);
        char *k = p;
        while (k < p + len && (*k == ' ' || *k == '\t'))
            k++;
        if (!found && !_strnicmp(k, key, klen)) {
            char *q = k + klen;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q == '=') {
                used += (size_t)sprintf(out + used, "%s = %s\r\n", key, value);
                found = 1;
                p += len;
                continue;
            }
        }
        memcpy(out + used, p, len);
        used += len;
        p += len;
    }
    if (!found) {
        if (used && out[used - 1] != '\n')
            used += (size_t)sprintf(out + used, "\r\n");
        used += (size_t)sprintf(out + used, "%s = %s\r\n", key, value);
    }
    f = fopen(path, "wb");
    if (f) {
        fwrite(out, 1, used, f);
        fclose(f);
    }
    free(out);
    free(buf);
}

void settings_set_int(const char *key, int value)
{
    char v[16];
    if (!ini_path())
        return;
    snprintf(v, sizeof v, "%d", value);
    set_line(s_path, DEFAULT_FILE, key, v);
}

void settings_set_str(const char *key, const char *value)
{
    if (ini_path())
        set_line(s_path, DEFAULT_FILE, key, value);
}

void settings_set_mkb(const char *key, const char *value)
{
    if (mkb_path())
        set_line(s_mkb_path, DEFAULT_MKB, key, value);
}

void settings_set_pad(const char *button, const char *value)
{
    if (pad_path())
        set_line(s_pad_path, DEFAULT_PAD, button, value);
}

int settings_default_pad(const char *button, char *out, size_t cap)
{
    const char *p = DEFAULT_PAD;
    size_t n = strlen(button);

    while (p) {
        if (!strncmp(p, button, n) && !strncmp(p + n, " = ", 3)) {
            size_t len = strcspn(p + n + 3, "\r\n");
            if (len >= cap)
                return 0;
            memcpy(out, p + n + 3, len);
            out[len] = 0;
            return 1;
        }
        p = strchr(p, '\n');
        if (p)
            p++;
    }
    return 0;
}

double settings_get_mkb(const char *key, double dflt)
{
    FILE *f;
    char line[256];
    size_t klen = strlen(key);

    if (!mkb_path() || !(f = fopen(s_mkb_path, "rb")))
        return dflt;
    while (fgets(line, sizeof line, f)) {
        char *k = line;
        while (*k == ' ' || *k == '\t')
            k++;
        if (!_strnicmp(k, key, klen)) {
            char *q = k + klen;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q == '=') {
                dflt = atof(q + 1);
                break;
            }
        }
    }
    fclose(f);
    return dflt;
}
