/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Fight length: fewer enemies in the big fights of a level.
 *
 * The game builds a fight from spawners, each with a number of enemies to let
 * out in all and a number at a time. Lowering the first ends the fight sooner
 * without making any moment of it emptier. What a fight opens at its end waits
 * for a count of the dead, so those counts come down with the enemies. The
 * enemies that are left drop the upgrade gems of those that are not. */
#ifndef SPYRO_FIGHTS_H
#define SPYRO_FIGHTS_H

/* The game's own functions that these stand in for (recomp_manual.c). */
#define GAME_SPAWNER_LOAD    0x0023B010u
#define GAME_COUNTER_LOAD    0x0018F110u
#define GAME_DROPBOX_LOAD    0x001A3530u

void game_spawner_load(void);
void game_counter_load(void);
void game_dropbox_load(void);

/* Whether a script's message is one a shorter fight does without. */
int fights_skip(const char *message, int id);

#endif
