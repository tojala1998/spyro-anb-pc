/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* What the port asks of the running game: saving, skipping cutscenes, and more
 * places to save at and to come back to.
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

/* And for three more: a line of a level's script telling objects to do
 * something, which is how the port learns that a fight is won or a puzzle
 * solved, Spyro's update, and his return to a checkpoint after dying. */
#define GAME_SEND            0x0021D380u    /* CmdSend */
#define GAME_SPYRO_UPDATE    0x0014DBE0u    /* Spyro::Update */
#define GAME_RESPAWN         0x00163720u    /* SpyroDeathState::SpawnUpdate */
void game_send(void);
void game_spyro_update(void);
void game_respawn(void);

/* A frame of the game in a level: Start pauses there, in a scene too. */
#define GAME_LEVEL_UPDATE    0x00029490u
void game_level_update(void);

/* Two effects that count frames (framerate.c). */
#define GAME_SPIN_UPDATE     0x001A11C0u
#define GAME_GROW_UPDATE     0x00135690u
void game_spin_update(void);
void game_grow_update(void);

/* A scene has the camera. On the game's thread only. */
int game_in_scene(void);
/* The player is playing: in a level, with no menu of the game's and no scene. On
 * the game's thread only. */
int game_in_play(void);
/* Spyro has his feet on the ground. */
int game_standing(uint32_t spyro);
/* Any cutscene is on, a movie too, whoever has the camera. */
int game_scene_on(void);

/* Health and magic being drawn (extras.c), and Spyro's update there. */
#define GAME_HUD_DRAW        0x0022D810u
void game_hud_draw(void);
void extras_spyro_update(void);

/* The pause menu coming up (dev.c). */
#define GAME_PAUSE_SHOWN     0x00232F60u
void game_pause_shown(void);

/* Runs a line of the game's own script, of up to 63 characters. */
void game_script(const char *line);
/* Makes where Spyro stands the place to come back to after dying, and takes
 * him back to that place. 0 when it can't be done now. */
int game_checkpoint_here(void);
int game_go_to_checkpoint(void);
/* The same once he stands still for a moment, with the few words or without. */
void game_checkpoint_soon(int quiet);
/* Has the checkpoint bring Spyro out there, facing the way of the three axes. */
void game_start_from(const float *pos, const float *axes);

/* The camera following the right stick. */
#define GAME_CAMERA_ADJUST   0x00036A60u    /* GameCamera2::PlayerAdjustUpdate */
void game_camera_adjust(void);

#ifdef __cplusplus
}
#endif

#endif
