/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
typedef struct { uint64_t at; uint32_t ms, pic; uint64_t when; int said; } tick_t;
typedef struct {
  int state, nseg, seg, tries, n, npair, near, looks;
  uint64_t base, pos, next, done;
  vma_t *v;
  tick_t c[4];
} clock_st;
void clock_reset(clock_st *c);
/* Looks for the clock of a game and says in the log how fast it goes, compared
 * with real time. Only reads. */
void clock_step(clock_st *c, int pid, const char *tid, uint64_t base, uint64_t now);
