/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* A save at the start and at the end of every fight. A save of the game's only
 * knows the section to start from, so the spot, and what has happened in the
 * level since it was loaded, go in a file of the port's beside the saves. */
#ifndef SPYRO_FIGHT_SAVES_H
#define SPYRO_FIGHT_SAVES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A spawner has been loaded or set up. */
void fight_spawner(uint32_t spawner);

/* A line of script tells objects something: what lasts is remembered. */
void fight_send(uint32_t argc, uint32_t argv);

/* CmdEnable, which is also CmdDisable; only ever called through a pointer. */
#define GAME_ENABLE     0x0021D5B0u
void game_enable(void);

/* A save is about to be copied into the game, from this slot (0 to 2). */
void fight_loading(uint32_t save, int slot);

/* Before each update of a level, and after Spyro's. On the game's thread. */
void fight_level_update(void);
void fight_spyro_update(uint32_t spyro);

#ifdef __cplusplus
}
#endif

#endif
