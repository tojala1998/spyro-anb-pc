/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Choices the original never had: a wider view, no HUD, how much hits hurt,
 * the controller's light bar, and what happens while the player is in another
 * window. See extras.c. */
#ifndef SPYRO_EXTRAS_H
#define SPYRO_EXTRAS_H

#ifdef __cplusplus
extern "C" {
#endif

/* In place of the game's own (redirect.h). */
void set_perspective(void);             /* the angle the world is seen at */
/* As last set: the angle from top to bottom, in radians, and the nearest and
 * farthest that is drawn. For the render thread. */
extern volatile float g_view_angle, g_view_near, g_view_far;
/* The shape (width by height) the picture has in the window, from the render
 * thread; 0 in the game's 4:3 mode, which stays as it is. */
extern volatile float g_picture_shape;
void take_damage(void);                 /* Spyro is hit */

/* Before each of the game's updates, on its thread. */
void extras_update(void);
/* Whether the game stands still behind the menu. Stops the sound with it. */
enum { HOLD_NONE, HOLD_ALL, HOLD_SAVING };     /* the last: all but a save */
int extras_hold(void);
/* The game's window was left or come back to. From any thread. */
void extras_away(int away);
/* After the settings changed: what applies to a game nobody is looking at. */
void extras_apply_away(void);

/* A few words on the screen for a few seconds (menu.cpp). From any thread;
 * the text has to stay where it is. */
void menu_note(const char *text);
/* Stops the game with "Paused" over it, until the player goes on. */
void menu_pause(void);
/* Once a frame while the button that skips a cutscene is held: how much of the
 * time has passed, 0 to 1; -1 when it is skipped. */
void menu_skip(float part);
/* Whether the game is to pause because its window was left, once. */
int extras_pause_due(void);

#ifdef __cplusplus
}
#endif

#endif
