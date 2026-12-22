/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Saves a picture as "screenshots\Spyro <date> <time>.png" beside the game, on
 * a thread of its own, and says so on screen. Takes over pixels, a malloc'd
 * width * height of 0xXXRRGGBB. */
#ifndef SPYRO_SHOT_H
#define SPYRO_SHOT_H

#include <stdint.h>

void shot_save(uint32_t *pixels, uint32_t width, uint32_t height);

#endif
