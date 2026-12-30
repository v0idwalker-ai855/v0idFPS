/* SPDX-License-Identifier: GPL-3.0-or-later
 * Room in a game's memory for pictures in between. See room.c. */
#pragma once
#include <stdint.h>
#define ROOM_AT 16
#define ROOM_STUB 64
enum { ROOM_NONE, ROOM_TRY, ROOM_WORKS, ROOM_NEVER, ROOM_OPEN };         /* at its next start; it did what it should; it closed early or it did not help; runs with it now for the first time, not known yet how that ends */
enum { ROOM_FIXED = 1, ROOM_ASKS };                            /* its size stands in its code; it asks how much there is */
typedef struct { int st, kind, n; uint32_t at[ROOM_AT]; uint64_t size, cut; char ver[24]; } room_t;      /* at: from the base; the number itself, or places in the import table */
int room_learn(int pid, uint64_t base, const char *tid, uint64_t fn_size, uint64_t two, uint64_t one, room_t *r);        /* 1 = there is a way. Only reads */
int room_smaller(int pid, uint64_t base, const char *tid, const room_t *r);              /* the game must stand still */
int room_tell(int pid, uint64_t base, const char *tid, const room_t *r, uint64_t fn_size, uint64_t stub);
