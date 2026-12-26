/* Keyboard and mouse button prompts: see prompts.c. */
#ifndef SPYRO_PROMPTS_H
#define SPYRO_PROMPTS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The decoded pixel hash of the game's controller glyph sheet
 * (font_buttons0.tex, 256x128). */
#define PROMPTS_SHEET_HASH 0x1A6DF870BDE5674Eull

/* The keyboard sheet, (256 * scale) x (128 * scale) BGRA, built from the
 * decoded controller sheet `orig`. The caller frees it. */
uint32_t *prompts_build(const uint32_t *orig, uint32_t scale);

/* The sheet with another controller's buttons (PROMPTS_PLAYSTATION or
 * PROMPTS_SWITCH): face buttons, shoulders, triggers, Back and Start. With
 * `remapped`, each place shows the button that does its job now, for PROMPTS_XBOX
 * too. The caller frees it. */
uint32_t *prompts_build_style(const uint32_t *orig, uint32_t scale, int style, int remapped);

/* The controller whose buttons the prompts show (PROMPTS_XBOX,
 * PROMPTS_PLAYSTATION or PROMPTS_SWITCH), for a ButtonPrompts setting. */
int prompts_style(int setting);

/* What the prompts show at the moment: PROMPTS_KEYBOARD, or one of the above. */
#define PROMPTS_KEYBOARD (-1)
int prompts_showing(void);

/* 0 while the controller's buttons do what they always did, as they do in menus,
 * else a number that is another one after each change to them. */
long prompts_remapped(void);

/* The button that pauses, in words: "Options", "Esc". 0 when nothing is set to it. */
int prompts_pause_button(char *text, size_t size);

/* The button that skips a cutscene (A, or Cross), as the prompts show it: a
 * square of BGRA for the caller to free. `orig` is the game's own sheet, or NULL
 * while it hasn't been seen. */
uint32_t *prompts_skip_glyph(const uint32_t *orig, int size);

#ifdef __cplusplus
}
#endif

#endif
