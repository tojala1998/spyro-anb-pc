/* SPDX-License-Identifier: MIT -- Copyright (c) 2026 tojala1998. See LICENSE-MIT. */
/* Copies of the saves, taken as the game starts whenever there is none like them
 * yet: Backups\<date>_<time> in the saves folder, the ten newest. */
#ifndef SPYRO_BACKUP_H
#define SPYRO_BACKUP_H

#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BACKUPS 10
#define BACKUP_NAME 20                      /* "2026-12-22_14.05.09" */

/* Both before the game itself has started. */
void backup_make(void);
/* Puts one back. The saves it replaces are backed up first. */
int backup_restore(const wchar_t *name);

/* Those there are, newest first. */
int backup_list(char names[BACKUPS][BACKUP_NAME]);

#ifdef __cplusplus
}
#endif

#endif
