/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* See backup.h. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backup.h"
#include "setup.h"

#define TITLE L"UDATA\\5655004a"            /* this game's saves; the folder is shared with other ports */
#define PATTERN L"####-##-##_##.##.##"

static int is_name(const wchar_t *s)
{
    const wchar_t *p = PATTERN;
    for (; *p; p++, s++)
        if (*p == L'#' ? !(*s >= L'0' && *s <= L'9') : *s != *p)
            return 0;
    return !*s;
}

static int join(wchar_t *out, const wchar_t *dir, const wchar_t *name)
{
    return swprintf(out, MAX_PATH, L"%ls\\%ls", dir, name) > 0;
}

/* Does something with every entry of a folder; stops at the first 0. */
typedef int (*Visit)(const wchar_t *path, const WIN32_FIND_DATAW *f, void *arg);

static int each(const wchar_t *dir, Visit visit, void *arg)
{
    wchar_t path[MAX_PATH];
    WIN32_FIND_DATAW f;
    HANDLE h;
    int ok = 1;

    if (!join(path, dir, L"*"))
        return 0;
    h = FindFirstFileW(path, &f);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do
        if (wcscmp(f.cFileName, L".") && wcscmp(f.cFileName, L".."))
            ok = join(path, dir, f.cFileName) && visit(path, &f, arg);
    while (ok && FindNextFileW(h, &f));
    FindClose(h);
    return ok;
}

static int is_dir(const WIN32_FIND_DATAW *f)
{
    return (f->dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
}

static int copy_dir(const wchar_t *from, const wchar_t *to);

static int copy_one(const wchar_t *path, const WIN32_FIND_DATAW *f, void *arg)
{
    wchar_t to[MAX_PATH];
    if (!join(to, (const wchar_t *)arg, f->cFileName))
        return 0;
    return is_dir(f) ? copy_dir(path, to) : CopyFileW(path, to, TRUE) != 0;
}

static int copy_dir(const wchar_t *from, const wchar_t *to)
{
    return CreateDirectoryW(to, NULL) && each(from, copy_one, (void *)to);
}

static int delete_dir(const wchar_t *dir);

static int delete_one(const wchar_t *path, const WIN32_FIND_DATAW *f, void *arg)
{
    (void)arg;
    if (f->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        return is_dir(f) ? delete_dir(path) : RemoveDirectoryW(path) != 0;
    return DeleteFileW(path) != 0;
}

static int delete_dir(const wchar_t *dir)
{
    return each(dir, delete_one, NULL) && RemoveDirectoryW(dir);
}

static int same_file(const wchar_t *a, const wchar_t *b)
{
    FILE *f = _wfopen(a, L"rb"), *g = _wfopen(b, L"rb");
    char x[4096], y[4096];
    size_t n = 0, m = 0;
    int same = f && g;

    while (same && (n = fread(x, 1, sizeof x, f)) + (m = fread(y, 1, sizeof y, g)) != 0)
        same = n == m && !memcmp(x, y, n);
    if (f) fclose(f);
    if (g) fclose(g);
    return same;
}

static int has_one(const wchar_t *path, const WIN32_FIND_DATAW *f, void *arg)
{
    wchar_t other[MAX_PATH];
    if (!join(other, (const wchar_t *)arg, f->cFileName))
        return 0;
    return is_dir(f) ? each(path, has_one, other) : same_file(path, other);
}

static int same_dir(const wchar_t *a, const wchar_t *b)
{
    return each(a, has_one, (void *)b) && each(b, has_one, (void *)a);
}

/* A saved game, somewhere in there: the title's own files come first. */
static int no_save(const wchar_t *path, const WIN32_FIND_DATAW *f, void *arg)
{
    return is_dir(f) ? each(path, no_save, arg) : _wcsicmp(f->cFileName, L"Save.dat") != 0;
}

static int by_name(const void *a, const void *b)
{
    return -wcscmp((const wchar_t *)a, (const wchar_t *)b);
}

typedef struct { wchar_t (*names)[BACKUP_NAME]; int n, room; } List;

static int list_one(const wchar_t *path, const WIN32_FIND_DATAW *f, void *arg)
{
    List *l = (List *)arg;
    (void)path;
    if (is_dir(f) && is_name(f->cFileName) && l->n < l->room)
        wcscpy(l->names[l->n++], f->cFileName);
    return 1;
}

static int list(const wchar_t *dir, wchar_t (*names)[BACKUP_NAME], int room)
{
    List l = { names, 0, room };
    each(dir, list_one, &l);
    qsort(names, l.n, sizeof *names, by_name);
    return l.n;
}

static int folders(wchar_t *saves, wchar_t *backups)
{
    wchar_t dir[MAX_PATH];
    return setup_saves_dir(dir) && join(saves, dir, TITLE) && join(backups, dir, L"Backups");
}

void backup_make(void)
{
    wchar_t saves[MAX_PATH], dir[MAX_PATH], path[MAX_PATH], half[MAX_PATH], names[64][BACKUP_NAME], name[BACKUP_NAME];
    SYSTEMTIME t;
    int n, i;

    if (!folders(saves, dir) || GetFileAttributesW(saves) == INVALID_FILE_ATTRIBUTES || each(saves, no_save, NULL))
        return;
    CreateDirectoryW(dir, NULL);
    n = list(dir, names, 64);
    for (i = 0; i < n; i++)
        if (join(path, dir, names[i]) && same_dir(saves, path))
            return;
    for (i = 0; ; i++) {
        GetLocalTime(&t);
        swprintf(name, BACKUP_NAME, L"%04d-%02d-%02d_%02d.%02d.%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        if (!join(path, dir, name) || !join(half, dir, L"unfinished") || i > 20)
            return;
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
            break;
        Sleep(100);                     /* the one made before a restore is of this very second */
    }
    if (GetFileAttributesW(half) != INVALID_FILE_ATTRIBUTES)
        delete_dir(half);
    if (!copy_dir(saves, half) || !MoveFileW(half, path)) {     /* a name only once it is all there */
        fprintf(stderr, "[backup] failed, error %lu\n", GetLastError());
        return;
    }
    fprintf(stderr, "[backup] %ls\n", name);
    for (; n >= BACKUPS; n--)
        if (join(path, dir, names[n - 1]))
            delete_dir(path);
}

int backup_restore(const wchar_t *name)
{
    wchar_t saves[MAX_PATH], dir[MAX_PATH], from[MAX_PATH], fresh[MAX_PATH], old[MAX_PATH];

    if (!is_name(name) || !folders(saves, dir) || !join(from, dir, name)
        || swprintf(fresh, MAX_PATH, L"%ls.new", saves) < 0 || swprintf(old, MAX_PATH, L"%ls.old", saves) < 0)
        return 0;
    if (GetFileAttributesW(fresh) != INVALID_FILE_ATTRIBUTES)
        delete_dir(fresh);
    if (!copy_dir(from, fresh))         /* before the backup below, which may let the oldest one go */
        return 0;
    backup_make();
    if (GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES)
        delete_dir(old);
    if (GetFileAttributesW(saves) != INVALID_FILE_ATTRIBUTES && !MoveFileW(saves, old))
        return 0;
    if (!MoveFileW(fresh, saves)) {
        MoveFileW(old, saves);
        return 0;
    }
    delete_dir(old);
    return 1;
}

int backup_list(char names[BACKUPS][BACKUP_NAME])
{
    wchar_t saves[MAX_PATH], dir[MAX_PATH], wide[64][BACKUP_NAME];
    int i, n = folders(saves, dir) ? list(dir, wide, 64) : 0;

    if (n > BACKUPS)
        n = BACKUPS;
    for (i = 0; i < n; i++)
        snprintf(names[i], BACKUP_NAME, "%ls", wide[i]);
    return n;
}
