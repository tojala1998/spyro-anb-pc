/* Getting the game's files in place before it starts: see setup.c. */
#ifndef SPYRO_SETUP_H
#define SPYRO_SETUP_H

#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

/* First thing in the program, while the environment is still the one it was
 * started with. */
void setup_begin(void);

/* Handles the command line and missing files. `game` is the folder the game
 * was found in, or NULL. Returns 1 to go on and start the game, 0 to exit
 * with *code. */
int setup_run(const char *game, int *code);

/* Closing the game now starts it again, with these switches ("" for none). */
void setup_restart_after(const char *args);
/* Called on the way out: starts the new copy if one was asked for. */
void setup_relaunch(void);

/* For the settings menu. Each opens its window from a thread of its own. */
void setup_open_saves(void);
void setup_open_keys(void);
void setup_open_shots(void);
int setup_has_dubs(void);

/* Where the saves are, and where screenshots go: MAX_PATH characters. */
int setup_saves_dir(wchar_t *dir);
void setup_shots_dir(wchar_t *dir);

#ifdef __cplusplus
}
#endif

#endif
