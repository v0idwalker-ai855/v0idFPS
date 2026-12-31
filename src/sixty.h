/* SPDX-License-Identifier: GPL-3.0-or-later
 * The 60 FPS mode that an engine has of its own and that its game does not use. See sixty.c. */
#pragma once
#include <stdint.h>
typedef struct { uint64_t slot, vt, at[5]; } sixty_t;      /* where it is, counted from where the game is loaded */
void sixty_keep(sixty_t *h);
int sixty_early(int pid, uint64_t base, const char *tid, const sixty_t *h);
int sixty_look(int pid, uint64_t base, const char *tid, int step);      /* again with what it returned until that is 2 (nothing to be done) or 3 (found) */
void sixty_pace(int pid, const char *tid, float fps);                   /* at 120 Hz: its step as long as its pictures take. 0 = a fixed 1/60 again */
int sixty_set(int pid, const char *tid, int on);                        /* 1 = it is as wanted, 0 = not possible */
