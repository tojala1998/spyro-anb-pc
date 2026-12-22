/* What the port asks of the running game: saving, and skipping cutscenes.
 * The addresses are the US Xbox version's; the names in the comments are the
 * ones the GameCube decompilation (OpenTLoS/ANB) gives the same code. */
#ifndef SPYRO_GAME_LINK_H
#define SPYRO_GAME_LINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Whether the game could save now. */
enum { SAVE_READY, SAVE_NO_SLOT, SAVE_NOT_PLAYING };
int game_save_ready(void);

/* The game's own autosave, as its checkpoints start it: it writes the player's
 * progress and the name of the last level section that autosaved. Start it, then poll until it is not BUSY. */
enum { SAVE_BUSY, SAVE_DONE, SAVE_FAILED };
void game_save_start(void);
int  game_save_poll(void);

/* Stand-ins for two of the game's functions, which it only calls through
 * pointers (recomp_manual.c): the update of a cutscene inside a level, and of a
 * movie the menus play, as the opening is. */
#define GAME_CUTSCENE_UPDATE 0x000D27F0u    /* CutsceneSystem::PlayCutsceneUpdate */
#define GAME_MOVIE_UPDATE    0x00268C40u    /* UIVideoScreen::Update */
void game_cutscene_update(void);
void game_movie_update(void);

#ifdef __cplusplus
}
#endif

#endif
