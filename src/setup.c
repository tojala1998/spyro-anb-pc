/*
 * What has to happen before the game can start: the player's own game files
 * installed, and, when asked for, the voices and text of the European PS2
 * disc. The game asks for its files itself when they are missing.
 *
 *   /setup               the repair window, also when nothing is wrong
 *   /setup-files         asks for the game's files, then starts the game
 *   /setup-dubs          the same for the PS2 disc
 *   /import <source>     for the installer: copies and exits with the IMPORT_ code
 *   /import-dubs <source>  the same with the DUBS_ code
 *   /restore <backup>    puts a backup of the saves back (backup.c), then starts the game
 *   /after <process id>  waits for that process to end first
 *
 * After any of these windows the game starts in a new process. The game needs
 * its memory at fixed addresses, and a file window loads other programs' parts
 * into the process that could be sitting there.
 */
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#include "backup.h"
#include "dubs.h"
#include "import.h"
#include "setup.h"

#define TITLE L"The Legend of Spyro: A New Beginning"

static wchar_t *s_env;              /* the environment before the game puts its settings there */
static char s_after[64];            /* the new copy's switches */
static int s_again;

static void beside_exe(wchar_t *out, const wchar_t *name)
{
    wchar_t *slash;
    GetModuleFileNameW(NULL, out, MAX_PATH);
    slash = wcsrchr(out, L'\\');
    if (slash)
        swprintf(slash + 1, MAX_PATH - (slash + 1 - out), L"%ls", name);
}

void setup_begin(void)
{
    s_env = GetEnvironmentStringsW();
}

/* ---- starting again ---------------------------------------------------- */

static int start_again(const wchar_t *args)
{
    wchar_t exe[MAX_PATH], line[MAX_PATH + 128];
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;

    GetModuleFileNameW(NULL, exe, MAX_PATH);
    swprintf(line, MAX_PATH + 128, L"\"%ls\" /after %lu %ls", exe, GetCurrentProcessId(), args);
    if (!CreateProcessW(exe, line, NULL, NULL, FALSE, CREATE_UNICODE_ENVIRONMENT, s_env, NULL, &si, &pi))
        return 0;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

void setup_restart_after(const char *args)
{
    snprintf(s_after, sizeof s_after, "%s", args);
    s_again = 1;
}

void setup_relaunch(void)
{
    wchar_t args[64];
    if (!s_again)
        return;
    MultiByteToWideChar(CP_ACP, 0, s_after, -1, args, 64);
    start_again(args);
}

/* ---- folders and files opened from the menu ---------------------------- */

static DWORD WINAPI open_thread(LPVOID arg)
{
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    ShellExecuteW(NULL, L"open", (wchar_t *)arg, NULL, NULL, SW_SHOWNORMAL);
    CoUninitialize();
    free(arg);
    return 0;
}

static void open_path(const wchar_t *path)
{
    wchar_t *copy = _wcsdup(path);
    HANDLE t = copy ? CreateThread(NULL, 0, open_thread, copy, 0, NULL) : NULL;
    if (t)
        CloseHandle(t);
}

int setup_saves_dir(wchar_t *dir)
{
    DWORD n = GetEnvironmentVariableW(L"RECOMP_SAVE_DIR", dir, MAX_PATH);

    if (!n || n >= MAX_PATH) {
        n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH);
        if (!n || n >= MAX_PATH - 16)
            return 0;
        wcscat(dir, L"\\xboxrecomp");
    }
    return 1;
}

void setup_shots_dir(wchar_t *dir)
{
    beside_exe(dir, L"screenshots");
}

void setup_open_shots(void)
{
    wchar_t dir[MAX_PATH];
    setup_shots_dir(dir);
    CreateDirectoryW(dir, NULL);
    open_path(dir);
}

void setup_open_saves(void)
{
    wchar_t dir[MAX_PATH], udata[MAX_PATH];

    if (!setup_saves_dir(dir))
        return;
    swprintf(udata, MAX_PATH, L"%ls\\UDATA", dir);
    if (GetFileAttributesW(udata) != INVALID_FILE_ATTRIBUTES)
        open_path(udata);
    else if (CreateDirectoryW(dir, NULL) || GetLastError() == ERROR_ALREADY_EXISTS)
        open_path(dir);
}

void setup_open_keys(void)
{
    wchar_t path[MAX_PATH];
    beside_exe(path, L"mkb.ini");
    open_path(path);
}

int setup_has_dubs(void)
{
    wchar_t dir[MAX_PATH];
    beside_exe(dir, L"lang");
    return dubs_installed(dir);
}

/* ---- the windows ------------------------------------------------------- */

static int ask(const wchar_t *heading, const wchar_t *text, const TASKDIALOG_BUTTON *buttons, int n,
               TASKDIALOG_COMMON_BUTTON_FLAGS last)
{
    TASKDIALOGCONFIG tc;
    int choice = 0;

    memset(&tc, 0, sizeof tc);
    tc.cbSize = sizeof tc;
    tc.hInstance = GetModuleHandleW(NULL);
    tc.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    tc.dwCommonButtons = last;
    tc.pszWindowTitle = TITLE;
    tc.pszMainIcon = MAKEINTRESOURCEW(1);
    tc.pszMainInstruction = heading;
    tc.pszContent = text;
    tc.pButtons = buttons;
    tc.cButtons = (UINT)n;
    if (FAILED(TaskDialogIndirect(&tc, &choice, NULL, NULL)))
        return 0;
    return choice >= 100 ? choice : 0;
}

/* A folder or drive (kind 1), a PS2 disc image (2) or an Xbox one (0). */
static int pick(int kind, wchar_t *out)
{
    static const COMDLG_FILTERSPEC XBOX[] = {
        { L"Xbox disc images (*.iso, *.xiso)", L"*.iso;*.xiso" }, { L"All files", L"*.*" },
    };
    static const COMDLG_FILTERSPEC PS2[] = {
        { L"PS2 disc images (*.iso)", L"*.iso" }, { L"All files", L"*.*" },
    };
    IFileOpenDialog *fd;
    IShellItem *item;
    PWSTR path = NULL;
    int ok = 0;

    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog,
                                (void **)&fd)))
        return 0;
    if (kind == 1) {
        IFileOpenDialog_SetOptions(fd, FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        IFileOpenDialog_SetTitle(fd, L"The folder or disc drive");
    } else {
        IFileOpenDialog_SetOptions(fd, FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
        IFileOpenDialog_SetFileTypes(fd, 2, kind == 2 ? PS2 : XBOX);
        IFileOpenDialog_SetTitle(fd, kind == 2 ? L"The European PS2 disc image" : L"The game's Xbox disc image");
    }
    if (SUCCEEDED(IFileOpenDialog_Show(fd, NULL)) && SUCCEEDED(IFileOpenDialog_GetResult(fd, &item))) {
        if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path))) {
            wcsncpy(out, path, MAX_PATH - 1);
            out[MAX_PATH - 1] = 0;
            CoTaskMemFree(path);
            ok = 1;
        }
        IShellItem_Release(item);
    }
    IFileOpenDialog_Release(fd);
    return ok;
}

static int install_files(void)
{
    static const TASKDIALOG_BUTTON B[] = {
        { 100, L"From a folder or disc\nThe game's files on your PC, or the disc in a drive that can read it." },
        { 101, L"From a disc image\nAn .iso of the Xbox disc (a full image or a trimmed xiso)." },
    };
    wchar_t src[MAX_PATH], dest[MAX_PATH];
    const int c = ask(L"Where is your copy of the game?",
                      L"The game's files are copied from your own copy of The Legend of Spyro: A New Beginning "
                      L"for the original Xbox (about 2 GB).", B, 2, TDCBF_CANCEL_BUTTON);
    if (!c || !pick(c == 100, src))
        return 0;
    beside_exe(dest, L"game_files");
    return import_game(NULL, src, dest, 1) == IMPORT_OK;
}

static int add_dubs(const wchar_t *game)
{
    static const TASKDIALOG_BUTTON B[] = {
        { 100, L"From the disc\nThe PS2 disc in a drive that can read it." },
        { 101, L"From a disc image\nAn .iso of the PS2 disc." },
    };
    wchar_t src[MAX_PATH], out[MAX_PATH];
    const int c = ask(L"Where is your European PS2 disc?",
                      L"The Xbox game's cutscenes have English voices only, and its translations leave some lines "
                      L"in English. The European (PAL) PS2 release has the cutscenes in French, Spanish, German, "
                      L"Italian and Dutch, and finishes more of the text. Both are copied from your disc (about "
                      L"700 MB) and follow the game's Language setting.", B, 2, TDCBF_CANCEL_BUTTON);
    if (!c || !pick(c == 100 ? 1 : 2, src))
        return 0;
    beside_exe(out, L"lang");
    return dubs_import(NULL, src, game, out, 0) == DUBS_OK;
}

/* "Repair": also the way out when a display setting left the game unusable. */
static int repair(const wchar_t *game)
{
    static const TASKDIALOG_BUTTON B[] = {
        { 100, L"Start the game" },
        { 101, L"Reinstall the game's files\nFrom your own Xbox disc, folder or disc image. Saves and settings stay." },
        { 102, L"Add PS2 voices and text\nFrom your own European PS2 disc." },
        { 103, L"Reset all settings\nSaves, key bindings and controller buttons stay." },
        { 104, L"Open the saves folder" },
    };
    for (;;) {
        wchar_t ini[MAX_PATH];
        switch (ask(L"Game files and repair", setup_has_dubs() ? L"PS2 voices and text: added"
                                                               : L"PS2 voices and text: not added", B, 5,
                    TDCBF_CLOSE_BUTTON)) {
        case 100: return 1;
        case 101: install_files(); break;
        case 102: add_dubs(game); break;
        case 103: beside_exe(ini, L"spyro.ini"); DeleteFileW(ini); break;
        case 104: setup_open_saves(); break;
        default:  return 0;
        }
    }
}

int setup_run(const char *found, int *code)
{
    static const TASKDIALOG_BUTTON MISSING[] = {
        { 100, L"Install them again\nFrom your own copy of the game. Saves and settings stay." },
        { 101, L"Start anyway\nThe game may stop when it needs one of them." },
    };
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_PROGRESS_CLASS };
    const wchar_t *import = NULL, *dubs = NULL;
    int argc = 0, i, window = 0, files = 0, voices = 0, absent = 0, go = 1;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc), game[MAX_PATH], names[512];

    *code = 0;
    for (i = 1; argv && i < argc; i++) {
        const int more = i + 1 < argc;
        if (!_wcsicmp(argv[i], L"/after") && more) {
            HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, wcstoul(argv[++i], NULL, 10));
            if (p) {
                WaitForSingleObject(p, 30000);
                CloseHandle(p);
            }
        } else if (!_wcsicmp(argv[i], L"/restore") && more)
            backup_restore(argv[++i]);
        else if (!_wcsicmp(argv[i], L"/import") && more)
            import = argv[++i];
        else if (!_wcsicmp(argv[i], L"/import-dubs") && more)
            dubs = argv[++i];
        else if (!_wcsicmp(argv[i], L"/setup"))
            window = 1;
        else if (!_wcsicmp(argv[i], L"/setup-files"))
            files = 1;
        else if (!_wcsicmp(argv[i], L"/setup-dubs"))
            voices = 1;
    }
    beside_exe(game, L"game_files");
    if (found)
        MultiByteToWideChar(CP_ACP, 0, found, -1, game, MAX_PATH);
    if (found && !getenv("RECOMP_GAME_DIR"))        /* a test run is told where, and knows what it is doing */
        absent = import_missing(game, names, 512);
    if (found && !absent && !import && !dubs && !window && !files && !voices)
        return 1;

    InitCommonControlsEx(&icc);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (import) {
        wchar_t dest[MAX_PATH];
        beside_exe(dest, L"game_files");
        *code = import_game(NULL, import, dest, 1);
        return 0;
    }
    if (dubs) {
        wchar_t out[MAX_PATH];
        beside_exe(out, L"lang");
        *code = dubs_import(NULL, dubs, game, out, 1);
        return 0;
    }
    if (!found) {
        go = install_files();
        if (go)
            ask(L"The game is ready", L"Press F1 in the game, or L3 and R3 together on a controller, for the settings.",
                NULL, 0, TDCBF_OK_BUTTON);
    } else if (files)
        install_files();
    else if (voices)
        add_dubs(game);
    else if (window)
        go = repair(game);
    else {
        wchar_t text[640];
        swprintf(text, 640, L"Not found:\n%ls", names);
        i = ask(L"Some of the game's files are missing", text, MISSING, 2, TDCBF_CLOSE_BUTTON);
        if (i == 101)
            return 1;
        go = i == 100 && install_files();
    }
    if (go)
        start_again(L"");
    return 0;
}
