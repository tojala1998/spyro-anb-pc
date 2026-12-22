/* See game_link.h. */
#include <windows.h>
#include <stdio.h>

#include "recomp/gen/recomp_types.h"
#include "game_link.h"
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

/* ---- skipping cutscenes ------------------------------------------------- */
#define PLAYER_INPUT    0x003B376Cu     /* the player's pad: its number, then two "ignore it" bytes */
#define PADS            0x003CBC68u     /* 0x78 each: this frame's buttons, and at +0x12 the last frame's */
#define PAD_START       0x10
#define SKIP_ANALOG     6               /* the button the game skips with, among the analog ones */

/* The game's own rule: not in the first three seconds, while the scene may
 * still be loading. A press before then counts once they are up. */
#define SKIP_FROM       3.0f

typedef struct { int asked; float last; } Skip;

static int start_pressed(uint32_t pad)
{
    pad = PADS + pad * 0x78;
    return (MEM16(pad) & PAD_START) && !(MEM16(pad + 0x12) & PAD_START);
}

/* Once per frame of a scene t seconds in; 1 when it is to be skipped now. */
static int skip_now(Skip *s, float t, int pressed)
{
    if (t < s->last)
        s->asked = 0;                   /* another one */
    s->last = t;
    if (pressed)
        s->asked = 1;
    if (!s->asked || !g_settings.skip_cutscenes || t < SKIP_FROM)
        return 0;
    s->asked = 0;
    return 1;
}

void sub_000D27F0(void);
void sub_00268C40(void);
void sub_00266970(void);                /* UIEvent::Send */

/* In a level the game lets a button end a cutscene, running every event the
 * rest of it would have, but only where the scene allows it. This makes Start
 * that button for all of them. */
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

    if (!skip_now(&skip, t, in && !MEM8(in + 4) && !MEM8(in + 5) && start_pressed(pad)) || kind == 1) {
        sub_000D27F0();
        return;
    }
    fprintf(stderr, "[game] cutscene skipped at %.1f s (kind %u, the game %s it)\n", t, kind,
            MEM8(self + 0x88) ? "allows" : "does not offer");
    pad = PADS + pad * 0x78;
    now = MEM8(pad + 2 + SKIP_ANALOG);
    before = MEM8(pad + 0x14 + SKIP_ANALOG);
    allowed = MEM8(self + 0x88);
    MEM8(pad + 2 + SKIP_ANALOG) = 255;  /* pressed, for this one call */
    MEM8(pad + 0x14 + SKIP_ANALOG) = 0;
    MEM8(self + 0x88) = 1;
    sub_000D27F0();
    MEM8(pad + 2 + SKIP_ANALOG) = now;
    MEM8(pad + 0x14 + SKIP_ANALOG) = before;
    MEM8(self + 0x88) = allowed;
}

/* A movie screen has an event for any button and one for the end of the movie.
 * Where nothing listens to the first, Start sends the second. */
void game_movie_update(void)
{
    static Skip skip;
    const uint32_t self = g_ecx, movie = word(self + 0xE0);
    const float t = word(movie) ? MEMF(movie + 8) : 0;
    int pressed = 0;
    uint32_t i;

    for (i = 0; i < 4; i++)
        pressed |= start_pressed(i);
    sub_00268C40();
    if (skip_now(&skip, t, pressed) && word(self + 0xE0) == movie && !MEM32(self + 0xD0) && MEM32(self + 0xC4)) {
        fprintf(stderr, "[game] movie skipped at %.1f s\n", t);
        g_ecx = self + 0xC4;
        PUSH32(g_esp, 0x00268FFFu);     /* the return address the game's own call leaves */
        sub_00266970();
    }
}
