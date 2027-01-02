/* SPDX-License-Identifier: GPL-3.0-or-later
 * The limit that games of the Frostbite engine have in their own settings. See frostbite.c. */
#pragma once
#include <stdint.h>
/* Which variable of the game points to its settings, and what is where in them. Counted from where the game is loaded, so it holds for every start */
#define SLOTS 4
typedef struct { uint64_t slot[SLOTS], vt, maker; int n, max, force, whole, var, tick; } frost_t;
extern uint64_t frost_hint[2];              /* where its clocks were the last time: looked at first. 0 = not known */
int frost_is(int pid, uint64_t base, const char *tid);
int frost_find(int pid, uint64_t base, const char *tid, frost_t *h);
int frost_early(int pid, uint64_t base, const frost_t *h);
int frost_scan(int pid, const char *tid, int first);
uint32_t frost_count(int pid);
int frost_hold(int pid, const char *tid, int hz, int all);         /* hz: 30, 60 or 120 */
int frost_figures(int pid, uint64_t base, const char *tid, int hz);          /* looked for and held; 0 = not there, or not yet */
int frost_ticks(int pid, uint64_t base, const char *tid);          /* the same for how long a step of its animations may be */
void frost_tell(int pid, uint64_t base, const char *tid);
