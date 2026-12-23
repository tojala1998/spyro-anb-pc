/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Reduced enemies: the long fights end sooner.
 *
 * The game builds a fight from spawners, each with a number of enemies to let
 * out in all and a number at a time, and lets the next one out as one falls.
 * Lowering the first number leaves a wave as big as it was, with fewer behind
 * it. What a fight opens at its end waits for a count of the dead, so those
 * counts come down with the enemies. The enemies that are left drop the upgrade
 * gems of those that are not.
 *
 * Weaker enemies: the tough kinds have less health and armour, the toughest the
 * least. Soldiers, the small creatures and the bosses keep theirs. */
#ifndef SPYRO_FIGHTS_H
#define SPYRO_FIGHTS_H

/* The game's own functions that these stand in for (recomp_manual.c). */
#define GAME_SPAWNER_LOAD    0x0023B010u
#define GAME_COUNTER_LOAD    0x0018F110u
#define GAME_DROPBOX_LOAD    0x001A3530u
#define GAME_GENERATOR_LOAD  0x00238ED0u    /* a siege tower or a gate */

void game_spawner_load(void);
void game_counter_load(void);
void game_dropbox_load(void);
void game_generator_load(void);

/* Whether a reduced fight does without what this message starts. */
int fights_skip(const char *message, int id);

#endif
