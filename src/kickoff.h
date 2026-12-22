/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Put before the two generated files that call Direct3D's KickOff and
 * BlockOnTime (CMakeLists.txt), so that the calls go to framerate.c. */
#ifndef SPYRO_KICKOFF_H
#define SPYRO_KICKOFF_H

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"

void kick_off(void);
void block_on_time(void);
#undef RECOMP_ABI_CALL
#define RECOMP_ABI_CALL(va, fn) ((va) == 0x002FE4E0u ? kick_off() : (va) == 0x002FE6C0u ? block_on_time() : (fn)())

#endif
