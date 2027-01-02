/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
/* What matters of the last games, in a few lines, for the end of the log: many send a picture of a part of it only. */
void   sum_see(const game_t *g, int other, int lifted, int counts);      /* while it runs, now and then. other: a program of somebody else is in its way; lifted, counts: its limit is off, its pictures are counted */
size_t sum_text(char *to, size_t max);
