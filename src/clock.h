/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
typedef struct { uint64_t at; uint32_t ms, pic; uint64_t when; int said; } tick_t;
typedef struct {
  int state, nseg, seg, tries, n, npair, near, looks;
  uint64_t base, pos, next, done;
  vma_t *v;
  tick_t c[4];
  uint64_t pair[4], step[4];             /* two steps of 1/30 s side by side; a step said in three ways */
  int speed, round;                      /* % of real time at the last look, 0 = not known; looks so far */
} clock_st;
void clock_reset(clock_st *c);
/* Looks for the clock of a game and says how fast it goes, compared with real
 * time. Only reads. fps: pictures a second just now, 0 = not known. */
void clock_step(clock_st *c, int pid, const char *tid, uint64_t base, uint64_t now, int fps);
