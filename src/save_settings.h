/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* The settings that belong to a saved game: the camera and the controls. Each of
 * the three saves has its own, in SaveSettings.ini beside the saves, written as
 * soon as one changes. They can't be reached until a game is loaded or started.
 * The sound and the subtitles, which the game puts in the save too, are the same
 * for all of them, in spyro.ini with the rest. */
#ifndef SPYRO_SAVE_SETTINGS_H
#define SPYRO_SAVE_SETTINGS_H

#ifdef __cplusplus
extern "C" {
#endif

/* A game is loaded or started: its settings are in force, and can be changed. */
int save_settings_ready(void);
/* Keeps what has changed. Once a frame, on the game's thread. */
void save_settings_watch(void);

/* The game's own option that swaps left and right for the camera. */
int save_camera_x_inverted(void);
void save_camera_x_invert(int on);

/* The game's Options screen coming up. */
#define GAME_OPTIONS_SHOWN   0x002309A0u
void game_options_shown(void);

/* menu.cpp's: the mouse's camera speed, in tenths, and its up and down. */
void menu_mouse_get(int *speed, int *invert);
void menu_mouse_set(int speed, int invert);

#ifdef __cplusplus
}
#endif

#endif
