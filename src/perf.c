/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/*
 * What the FPS counter shows. Frames come from the render thread as they are
 * presented; the PC's own numbers are read twice a second on a thread that only
 * runs while they are on screen. The graphics card's load, temperature, power
 * and clock come from NVIDIA's library when the driver has installed it.
 */
#include <windows.h>
#include <psapi.h>
#include <stdlib.h>
#include <string.h>

#include "perf.h"

#define RING 4096

static struct { double at; PerfFrame f; } s_ring[RING];
static unsigned s_count;
static int s_level;

static double seconds(void)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER t;
    if (!freq.QuadPart)
        QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)freq.QuadPart;
}

/* ---- the PC ------------------------------------------------------------- */
static SRWLOCK s_lock = SRWLOCK_INIT;
static PerfStats s_pc;
static HANDLE s_wake;
static volatile LONG s_sampling;

typedef struct { unsigned gpu, memory; } NvUse;
static struct {
    int tried;
    void *dev;
    int (__cdecl *use)(void *, NvUse *);
    int (__cdecl *temp)(void *, int, unsigned *);
    int (__cdecl *power)(void *, unsigned *);
    int (__cdecl *clock)(void *, int, unsigned *);
} nv;

static void nv_open(void)
{
    HMODULE m = LoadLibraryExW(L"nvml.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    int (__cdecl *init)(void);
    int (__cdecl *get)(unsigned, void **);

    nv.tried = 1;
    if (!m)
        return;
    init = (int (__cdecl *)(void))GetProcAddress(m, "nvmlInit_v2");
    get = (int (__cdecl *)(unsigned, void **))GetProcAddress(m, "nvmlDeviceGetHandleByIndex_v2");
    nv.use = (int (__cdecl *)(void *, NvUse *))GetProcAddress(m, "nvmlDeviceGetUtilizationRates");
    nv.temp = (int (__cdecl *)(void *, int, unsigned *))GetProcAddress(m, "nvmlDeviceGetTemperature");
    nv.power = (int (__cdecl *)(void *, unsigned *))GetProcAddress(m, "nvmlDeviceGetPowerUsage");
    nv.clock = (int (__cdecl *)(void *, int, unsigned *))GetProcAddress(m, "nvmlDeviceGetClockInfo");
    if (!init || !get || init() || get(0, &nv.dev))
        nv.dev = NULL;
}

static uint64_t ticks(FILETIME t)
{
    return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime;
}

static DWORD WINAPI sampler(LPVOID arg)
{
    uint64_t idle0 = 0, all0 = 0, own0 = 0;
    (void)arg;
    for (;;) {
        PerfStats s;
        FILETIME i, k, u, c, e;
        MEMORYSTATUSEX mem = { sizeof mem };
        PROCESS_MEMORY_COUNTERS_EX own;
        NvUse use;
        unsigned v;

        if (!s_sampling) {
            idle0 = all0 = own0 = 0;
            WaitForSingleObject(s_wake, INFINITE);
            continue;
        }
        memset(&s, 0, sizeof s);
        s.cpu_pct = s.cpu_game_pct = s.gpu_pct = s.gpu_temp_c = s.gpu_power_w = s.gpu_clock_mhz = -1;
        if (GetSystemTimes(&i, &k, &u)) {
            uint64_t idle = ticks(i), all = ticks(k) + ticks(u), mine = own0;
            if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u))
                mine = ticks(k) + ticks(u);
            if (all0 && all > all0) {
                s.cpu_pct = 100.0f * (1.0f - (float)(idle - idle0) / (float)(all - all0));
                s.cpu_game_pct = 100.0f * (float)(mine - own0) / (float)(all - all0);
            }
            idle0 = idle;
            all0 = all;
            own0 = mine;
        }
        if (GlobalMemoryStatusEx(&mem)) {
            s.ram_total_mb = (float)(mem.ullTotalPhys >> 20);
            s.ram_used_mb = (float)((mem.ullTotalPhys - mem.ullAvailPhys) >> 20);
        }
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&own, sizeof own))
            s.ram_game_mb = (float)(own.WorkingSetSize >> 20);
        if (!nv.tried)
            nv_open();
        if (nv.dev) {
            if (nv.use && !nv.use(nv.dev, &use))
                s.gpu_pct = (float)use.gpu;
            if (nv.temp && !nv.temp(nv.dev, 0, &v))
                s.gpu_temp_c = (float)v;
            if (nv.power && !nv.power(nv.dev, &v))
                s.gpu_power_w = (float)v / 1000.0f;
            if (nv.clock && !nv.clock(nv.dev, 0, &v))
                s.gpu_clock_mhz = (float)v;
        }
        AcquireSRWLockExclusive(&s_lock);
        s_pc = s;
        ReleaseSRWLockExclusive(&s_lock);
        WaitForSingleObject(s_wake, 500);
    }
}

void perf_level(int level)
{
    if (level == s_level)
        return;
    if (!s_level)
        s_count = 0;                    /* the old frames are from before a gap */
    s_level = level;
    InterlockedExchange(&s_sampling, level >= 2);
    if (level >= 2 && !s_wake) {
        s_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
        s_pc.cpu_pct = s_pc.cpu_game_pct = s_pc.gpu_pct = s_pc.gpu_temp_c = -1;
        s_pc.gpu_power_w = s_pc.gpu_clock_mhz = -1;
        CloseHandle(CreateThread(NULL, 0, sampler, NULL, 0, NULL));
    }
    if (s_wake)
        SetEvent(s_wake);
}

/* ---- frames ------------------------------------------------------------- */
void perf_frame(const PerfFrame *f)
{
    if (!s_level)
        return;
    s_ring[s_count % RING].at = seconds();
    s_ring[s_count % RING].f = *f;
    s_count++;
}

static int slower(const void *a, const void *b)
{
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? 1 : x > y ? -1 : 0;
}

void perf_read(PerfStats *out)
{
    static float ms[RING];
    const double now = seconds();
    unsigned n = s_count < RING ? s_count : RING, i, k, recent = 0, gpu = 0, shaders = 0, ten = 0;
    double sum[6] = { 0 }, bytes = 0, uploads = 0, draws = 0, tris = 0;

    AcquireSRWLockShared(&s_lock);
    *out = s_pc;
    ReleaseSRWLockShared(&s_lock);
    for (i = 0; i < n; i++) {
        const PerfFrame *f = &s_ring[(s_count - 1 - i) % RING].f;
        const double age = now - s_ring[(s_count - 1 - i) % RING].at;
        if (age > 10.0)
            break;
        ms[ten++] = f->total;
        shaders += f->shaders;
        if (age > 0.5)
            continue;
        recent++;
        sum[0] += f->total;
        sum[1] += f->draw;
        sum[2] += f->game;
        sum[3] += f->present;
        sum[4] += f->idle;
        if (f->gpu >= 0) {
            sum[5] += f->gpu;
            gpu++;
        }
        draws += f->draws;
        tris += f->tris;
        uploads += f->uploads;
        bytes += f->upload_bytes;
    }
    out->mean.gpu = gpu ? (float)(sum[5] / gpu) : -1.0f;
    out->mean.shaders = shaders;
    if (recent && sum[0] > 0) {
        out->fps = 1000.0 * recent / sum[0];
        out->mean.total = (float)(sum[0] / recent);
        out->mean.draw = (float)(sum[1] / recent);
        out->mean.game = (float)(sum[2] / recent);
        out->mean.present = (float)(sum[3] / recent);
        out->mean.idle = (float)(sum[4] / recent);
        out->mean.draws = (uint32_t)(draws / recent + 0.5);
        out->mean.tris = (uint32_t)(tris / recent + 0.5);
        out->mean.uploads = (uint32_t)(uploads / recent + 0.5);
        out->upload_mb_s = bytes / 1048576.0 / (sum[0] / 1000.0);
    }
    if (ten) {
        double slow = 0;
        qsort(ms, ten, sizeof *ms, slower);
        out->worst_ms = ms[0];
        k = ten / 100 ? ten / 100 : 1;
        for (i = 0; i < k; i++)
            slow += ms[i];
        out->low_fps = slow > 0 ? 1000.0 * k / slow : 0;
    }
}

int perf_history(float *ms, int n)
{
    int have = s_count < (unsigned)n ? (int)s_count : n, i;
    for (i = 0; i < have; i++)
        ms[i] = s_ring[(s_count - (unsigned)have + (unsigned)i) % RING].f.total;
    return have;
}
