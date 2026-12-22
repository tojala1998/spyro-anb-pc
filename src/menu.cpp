/*
 * The settings menu over the game: F1, or L3 and R3 together.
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
 * starts the first time the menu is opened.
 */
#include <windows.h>

#include <xinput.h>
#include <stdio.h>
#include <string.h>

#include <RmlUi/Core.h>
#include "RmlUi_Renderer_DX11.h"

#include "menu.h"
extern "C" {
#include "hid_sony.h"
#include "mkb_input.h"
#include "settings.h"
}

using Rml::String;
using Rml::CreateString;

namespace {

/* ---- the settings ------------------------------------------------------ */
enum { TAB_DISPLAY, TAB_GAME, TAB_CONTROLS, TAB_BUTTONS, TAB_COUNT };
const char *const TABS[TAB_COUNT] = { "Display", "Game", "Controls", "Buttons" };

/* LIVE applies as it is changed. RESTART does not until the next start.
 * MAYBE is for one nobody has been able to check. */
enum When { LIVE, RESTART, MAYBE };
const char *const WHEN[] = { "", "(require restart)", "(may require restart)" };

struct Item {
    int tab;
    String label, help;
    When when;
    int count;                      /* choices; 0 for a row that only acts */
    int (*get)(int arg);            /* the current choice */
    void (*set)(int arg, int v);
    String (*text)(int arg, int v); /* a choice in words */
    int arg;
    bool bar;                       /* a slider rather than a list */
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

const int SIZES[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };
const int NSIZES = (int)(sizeof SIZES / sizeof *SIZES);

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
    return CreateString("Monitor %d (%d × %d)", v, w, h);
}

String scale_text(int, int v)
{
    int s = gpu_scale_for(v);
    return CreateString(v ? "%dx (%d × %d)" : "Auto: %dx (%d × %d)", s, 640 * s, 480 * s);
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

/* "Cross", "Cross, L1" or "None", as controller.ini spells it. */
String targets_text(DWORD map)
{
    String t;
    for (int i = 0; i < sony_target_count(); i++)
        if (map & (1u << i))
            t += (t.empty() ? "" : ", ") + String(sony_button_name(i));
    return t.empty() ? "None" : t;
}

int button_get(int b)
{
    DWORD map = sony_map_get(b);
    if (!map)
        return 0;
    for (int i = 0; i < sony_target_count(); i++)
        if (map == 1u << i)
            return i + 1;
    return -1;                      /* several at once, from controller.ini */
}

void button_set(int b, int v)
{
    sony_map_set(b, v ? 1u << (v - 1) : 0);
    settings_set_pad(sony_button_name(b), targets_text(sony_map_get(b)).c_str());
}

String button_value(int b, int v)
{
    return v < 0 ? targets_text(sony_map_get(b)) : v ? String(sony_button_name(v - 1)) : String("None");
}

void buttons_reset(int, int)
{
    for (int b = 0; b < s_nbuttons; b++) {
        char to[32];
        int v = 0;
        if (!settings_default_pad(sony_button_name(b), to, sizeof to))
            continue;
        for (int i = 0; i < sony_target_count(); i++)
            if (!strcmp(to, sony_button_name(i)))
                v = i + 1;
        button_set(b, v);
    }
}

Rml::Vector<Item> s_items;

void add_items()
{
    auto flag = [](int tab, const char *label, const char *help, When when, int (*get)(int), void (*set)(int, int)) {
        s_items.push_back({ tab, label, help, when, 2, get, set, on_off, 0, false });
    };

    flag(TAB_DISPLAY, "Fullscreen", "Fills the whole monitor. Alt+Enter does the same.", LIVE,
         [](int) { return g_settings.fullscreen; },
         [](int, int v) { save_flag(&g_settings.fullscreen, "Fullscreen", v); gpu_apply_fullscreen(); });
    s_items.push_back({ TAB_DISPLAY, "Monitor",
        "The screen the game is on. It opens again on the one you closed it on, so this is only a quick way to switch.",
        LIVE, gpu_monitor_count(), [](int) { return g_settings.monitor; },
        [](int, int v) { save_flag(&g_settings.monitor, "Monitor", v); gpu_apply_window(); }, monitor_text, 0, false });
    s_items.push_back({ TAB_DISPLAY, "Window size", "The size when fullscreen is off. You can also drag the window's edges.",
        LIVE, NSIZES, size_get, size_set, size_text, 0, false });
    s_items.push_back({ TAB_DISPLAY, "Render scale",
        "How sharp the 3D picture is. The game was made for 640 × 480, and this draws it at that many times the size. "
        "Auto covers your monitor. Higher needs a faster graphics card.",
        LIVE, SETTINGS_MAX_SCALE + 1, [](int) { return g_settings.render_scale; },
        [](int, int v) { save_flag(&g_settings.render_scale, "RenderScale", v); gpu_apply_scale(); }, scale_text, 0, false });
    flag(TAB_DISPLAY, "VSync", "Waits for the monitor, so the picture never tears. Can add a little input lag.", LIVE,
         [](int) { return g_settings.vsync; }, [](int, int v) { save_flag(&g_settings.vsync, "VSync", v); });
    s_items.push_back({ TAB_DISPLAY, "Widescreen", "The game's own 16:9 mode, or the original 4:3 picture.", RESTART, 2,
        [](int) { return g_settings.widescreen; }, [](int, int v) { save_flag(&g_settings.widescreen, "Widescreen", v); },
        [](int, int v) { return String(v ? "16:9" : "4:3"); }, 0, false });

    s_items.push_back({ TAB_GAME, "Button prompts",
        "Whose buttons the game shows. Auto goes by the controller you have connected.", LIVE, PROMPTS_COUNT,
        [](int) { return g_settings.button_prompts; },
        [](int, int v) { g_settings.button_prompts = v; settings_set_str("ButtonPrompts", settings_prompts_name(v)); },
        [](int, int v) { return String(settings_prompts_name(v)); }, 0, false });
    s_items.push_back({ TAB_GAME, "Language", "The language of the game's text. Auto follows Windows.", RESTART, LANGUAGE_COUNT,
        [](int) { return g_settings.language; },
        [](int, int v) { g_settings.language = v; settings_set_str("Language", settings_language_name(v)); },
        [](int, int v) { return String(settings_language_name(v)); }, 0, false });
    flag(TAB_GAME, "Skip logo movies", "Goes straight to the title screen when the game starts.", RESTART,
         [](int) { return g_settings.skip_intros; }, [](int, int v) { save_flag(&g_settings.skip_intros, "SkipIntros", v); });
    s_items.push_back({ TAB_GAME, "Console region",
        "PAL switches languages the way a European Xbox does. Both run at 60 Hz.", RESTART, 2,
        [](int) { return g_settings.pal; },
        [](int, int v) { g_settings.pal = v; settings_set_str("Console", v ? "PAL" : "US"); },
        [](int, int v) { return String(v ? "PAL" : "US"); }, 0, false });
    flag(TAB_GAME, "Write log file", "Writes spyro.log beside the game, for bug reports. Costs a little speed.", RESTART,
         [](int) { return g_settings.log; }, [](int, int v) { save_flag(&g_settings.log, "Log", v); });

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
        [](int, int v) { return CreateString("%.1f", (v + 1) / 10.0); }, 0, true });
    flag(TAB_CONTROLS, "Invert mouse camera", "Swaps up and down for the mouse.", LIVE,
         [](int) { return s_invert; },
         [](int, int v) {
             s_invert = v;
             settings_set_mkb("invert_y", v ? "1" : "0");
             mkb_set_option("invert_y", v ? "1" : "0");
         });

    for (int pass = 0; pass < 2; pass++)            /* the Edge's extra buttons first */
        for (int b = 0; b < s_nbuttons; b++) {
            const String label = button_label(sony_button_name(b));
            if ((label.compare(0, 5, "Edge:") == 0) == (pass == 0))
                s_items.push_back({ TAB_BUTTONS, label, "What this button does in the game.", LIVE,
                    sony_target_count() + 1, button_get, button_set, button_value, b, false });
        }
    s_items.push_back({ TAB_BUTTONS, "Reset all buttons", "Puts every button back to the port's own layout.", LIVE, 0,
        nullptr, buttons_reset, nullptr, 0, false });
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
Rml::ElementDocument *s_doc;
int s_state;                        /* 0 not started, 1 up, -1 failed */
bool s_open, s_rebuild, s_refresh;
int s_tab, s_sel[TAB_COUNT];
Rml::Vector<int> s_rows;            /* the items of the open tab */
int s_pad;                          /* 0 none, 1 XInput, 2 Sony */
DWORD s_held;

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
        v = it.bar ? Rml::Math::Clamp(v + d, 0, it.count - 1)
          : v < 0 ? (d > 0 ? 0 : it.count - 1) : (v + d + it.count) % it.count;
        it.set(it.arg, v);
    }
    s_refresh = true;
}

void select_row(int row)
{
    int n = (int)s_rows.size();
    s_sel[s_tab] = (row % n + n) % n;
    s_refresh = true;
}

void select_tab(int tab)
{
    s_tab = (tab % TAB_COUNT + TAB_COUNT) % TAB_COUNT;
    s_rebuild = true;
}

/* Clicks: found by the attributes the rows are written with. */
struct Click : Rml::EventListener {
    void ProcessEvent(Rml::Event &ev) override
    {
        int step = 0;
        for (Rml::Element *e = ev.GetTargetElement(); e; e = e->GetParentNode()) {
            step = e->GetAttribute<int>("step", step);
            if (e->HasAttribute("tab")) {
                select_tab(e->GetAttribute<int>("tab", 0));
                return;
            }
            if (e->HasAttribute("choice")) {
                current().set(current().arg, e->GetAttribute<int>("choice", 0));
                s_refresh = true;
                return;
            }
            if (e->HasAttribute("row")) {
                select_row(e->GetAttribute<int>("row", 0));
                if (step)
                    change(step);
                else if (!current().count)
                    current().set(0, 0);
                return;
            }
        }
    }
} s_click;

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
    s_doc = s_context->LoadDocumentFromMemory(
        "<rml><head><style>" + String((const char *)css.data(), css.size()) + "</style></head><body><div id=\"panel\">"
        "<div id=\"tabs\">" + tabs + "</div>"
        "<div id=\"body\"><div id=\"list\"></div><div id=\"side\"></div></div>"
        "<div id=\"foot\"></div></div></body></rml>");
    if (!s_doc)
        return;
    s_doc->AddEventListener("click", &s_click);
    s_state = 1;
}

/* The rows of a tab, once per visit; refresh() fills in what changes. */
void rebuild()
{
    Rml::Element *list = s_doc->GetElementById("list");
    String t;
    s_rows.clear();
    for (int i = 0; i < (int)s_items.size(); i++) {
        const Item &it = s_items[i];
        if (it.tab != s_tab)
            continue;
        t += CreateString("<row row=\"%d\" id=\"r%d\"><name>", (int)s_rows.size(), (int)s_rows.size()) + it.label + "</name><note>"
           + WHEN[it.when] + "</note><div class=\"gap\"></div>";
        t += it.count > 1 ? "<arrow step=\"-1\">‹</arrow><value></value><arrow step=\"1\">›</arrow></row>" : "<value></value></row>";
        s_rows.push_back(i);
    }
    list->SetInnerRML(t);
    list->SetClass("tight", s_tab == TAB_BUTTONS);
    list->SetScrollTop(0);
    for (int i = 0; i < TAB_COUNT; i++)
        s_doc->GetElementById(CreateString("t%d", i))->SetClass("on", i == s_tab);
}

void refresh()
{
    const Item &it = current();
    int v = it.count ? it.get(it.arg) : 0;
    String t;

    for (int i = 0; i < (int)s_rows.size(); i++) {
        const Item &r = s_items[s_rows[i]];
        Rml::Element *e = s_doc->GetElementById(CreateString("r%d", i));
        e->SetClass("sel", i == s_sel[s_tab]);
        e->SetClass("changed", changed(r));
        e->SetClass("held", s_tab == TAB_BUTTONS && r.count && ((s_held >> r.arg) & 1));
        if (r.count)
            e->QuerySelector("value")->SetInnerRML(r.text(r.arg, r.get(r.arg)));
        if (i == s_sel[s_tab])
            e->ScrollIntoView(Rml::ScrollIntoViewOptions{ Rml::ScrollAlignment::Nearest });
    }

    t = "<h1>" + it.label + "</h1><p>" + it.help + "</p>";
    if (s_tab == TAB_BUTTONS)
        t += s_pad == 2 ? "<p>Press a button on the controller and its row lights up.</p>"
                        : "<p>For a DualSense, DualSense Edge or DualShock 4. None is connected right now.</p>";
    if (it.when != LIVE)
        t += String("<p class=\"restart\">")
           + (changed(it) ? "Saved. It takes effect the next time you start the game."
                          : it.when == MAYBE ? "Changes are saved, but may only take effect after a restart."
                                             : "Changes are saved, and take effect after a restart.") + "</p>";
    if (it.bar)
        t += CreateString("<bar><fill style=\"width: %d%%\"></fill></bar>", (v + 1) * 100 / it.count);
    else if (it.count) {
        t += it.count > 8 ? "<options class=\"many\">" : "<options>";
        for (int i = 0; i < it.count; i++)
            t += CreateString("<option choice=\"%d\"%s>", i, i == v ? " class=\"on\"" : "") + it.text(it.arg, i) + "</option>";
        t += "</options>";
    }
    s_doc->GetElementById("side")->SetInnerRML(t);

    const bool act = !it.count;
    if (s_pad)
        t = String("<span><b>D-pad</b> choose and change</span><span><b>") + (s_pad == 2 ? "Cross" : "A") + "</b> "
          + (act ? "do it" : "next") + "</span><span><b>" + (s_pad == 2 ? "L1 / R1" : "LB / RB") + "</b> tabs</span><span><b>"
          + (s_pad == 2 ? "Circle" : "B") + "</b> close</span>";
    else
        t = String("<span><b>Arrow keys</b> choose and change</span><span><b>Enter</b> ") + (act ? "do it" : "next")
          + "</span><span><b>Q / E</b> tabs</span><span><b>F1</b> close</span>";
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
    xbox_InputOverlay(open);
}

void act(int what)
{
    if (!s_open)
        return;
    if (s_rows.empty() && what != DO_CLOSE)      /* not drawn yet */
        return;
    switch (what) {
    case DO_UP:    select_row(s_sel[s_tab] - 1); break;
    case DO_DOWN:  select_row(s_sel[s_tab] + 1); break;
    case DO_LEFT:  change(-1); break;
    case DO_RIGHT: change(1); break;
    case DO_OK:
        if (current().count)
            change(1);
        else {
            current().set(0, 0);
            s_refresh = true;
        }
        break;
    case DO_PREV:  select_tab(s_tab - 1); break;
    case DO_NEXT:  select_tab(s_tab + 1); break;
    case DO_CLOSE: open_menu(false); break;
    }
}

/* The pad: directions repeat while held, everything else acts once. */
void poll_pad()
{
    static WORD last;
    static DWORD next;
    static int held_dir;
    const WORD chord = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    WORD b, down;
    SHORT lx, ly;
    DWORD sony, now = GetTickCount();
    int kind = xbox_InputOverlayPad(&b, &lx, &ly, &sony), dir;

    if (sony != s_held || kind != s_pad) {
        s_held = sony;
        s_pad = kind;
        s_refresh = true;
    }
    down = b & (WORD)~last;
    if ((b & chord) == chord && (last & chord) != chord)
        open_menu(!s_open);
    last = b;
    if (!s_open) {
        held_dir = DO_NONE;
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

int menu_message(HWND h, UINT m, WPARAM w, LPARAM l)
{
    const bool repeat = (l & (1 << 30)) != 0;
    (void)h;

    if (m == WM_KEYDOWN && w == VK_F1) {
        if (!repeat)
            open_menu(!s_open);
        return 1;
    }
    if (!s_open)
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
        s_context->ProcessMouseMove((short)LOWORD(l), (short)HIWORD(l), 0);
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

void menu_frame(ID3D11Device *dev, ID3D11RenderTargetView *back, int width, int height)
{
    static SpyroSettings seen;
    static int cw, ch;

    if (s_items.empty()) {
        s_start = seen = g_settings;
        s_speed = settings_get_mkb("sens", 1.0);
        s_invert = settings_get_mkb("invert_y", 0.0) != 0.0;
        while (sony_button_name(s_nbuttons))
            s_nbuttons++;
        add_items();
    }
    poll_pad();
    if (!s_open || width < 1 || height < 1)
        return;
    if (!s_state) {
        start(dev, width, height);
        if (s_state < 0) {
            fprintf(stderr, "[menu] could not start\n");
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
    }
    if (memcmp(&seen, &g_settings, sizeof seen)) {      /* Alt+Enter, a dragged window */
        seen = g_settings;
        s_refresh = true;
    }
    if (s_rebuild) {
        rebuild();
        s_doc->Show();
        s_refresh = true;
        s_rebuild = false;
    }
    if (s_refresh) {
        s_context->Update();            /* laid out, so that scrolling to a row works */
        refresh();
        s_refresh = false;
    }
    s_context->Update();
    s_render->BeginFrame();
    s_context->Render();
    s_render->EndFrame(back);
}
