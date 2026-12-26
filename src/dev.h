/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* The Developer tab's side of the game: going to any level, cheats and the
 * speed of time. See dev.c. */
#ifndef SPYRO_DEV_H
#define SPYRO_DEV_H

#ifdef __cplusplus
extern "C" {
#endif

/* The levels, in the order they are played, and the sections on offer in each. */
int dev_level_count(void);
const char *dev_level_name(int level);
int dev_section_count(int level);

/* Asks for something, from any thread. The game does it before its next frame. */
enum { DEV_GO, DEV_BACK, DEV_REFILL, DEV_UNLOCK, DEV_HERE, DEV_RESPAWN };
void dev_ask(int what, int level, int section);
/* What became of the last one, in words; "" when there is nothing to say. */
const char *dev_said(void);
int dev_busy(void);

/* On until switched off, or until the game closes. */
enum { DEV_GOD, DEV_MAGIC, DEV_FURY, DEV_SWITCHES };
extern int g_dev_on[DEV_SWITCHES];
extern float g_dev_speed;               /* of time: 1 is the game's own */

/* A level was chosen here: the game keeps from saving until it is over. */
int dev_session(void);
/* Playing a level gone to from there, not left for the main menu since. */
int dev_jumped(void);
/* Before each of the game's updates, on its thread. */
void dev_update(void);

#ifdef __cplusplus
}
#endif

#endif
