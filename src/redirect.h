/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Put before a few generated files (CMakeLists.txt), so that their calls of the
 * functions below go to framerate.c and extras.c. For functions that are called
 * from their own file, where renaming them doesn't help, or that only some of
 * their callers should lose. */
#ifndef SPYRO_REDIRECT_H
#define SPYRO_REDIRECT_H

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"
#include "extras.h"

void kick_off(void);
void block_on_time(void);
void enemy_avoid(void);
#undef RECOMP_ABI_CALL
#define RECOMP_ABI_CALL(va, fn) \
    ((va) == 0x002FE4E0u ? kick_off() : (va) == 0x002FE6C0u ? block_on_time() : (va) == 0x0007B400u ? enemy_avoid() \
     : (va) == 0x00280D00u ? set_perspective() : (va) == 0x001504F0u ? take_damage() \
     : (fn)())

#endif
