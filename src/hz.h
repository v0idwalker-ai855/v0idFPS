/* SPDX-License-Identifier: GPL-3.0-or-later
 * How many pictures a second a game gets while the output runs at 120 Hz. */
#pragma once
#include <stdint.h>
enum { PACE_60, PACE_HALF, PACE_FULL };     /* the output is at 60, or nobody knows; at 120 and the game at a steady 60; at 120 and as many as it can */
/* why there are no 120 pictures a second, or not yet. The numbers are part of /api/state */
enum { HZ_FINE, HZ_WAITS, HZ_NO_MODE, HZ_REFUSED, HZ_ERROR, HZ_NOT_GIVEN, HZ_NO_ROOM, HZ_LEFT_OUT, HZ_TOO_SLOW, HZ_UNKNOWN, HZ_TOO_FAST, HZ_TOO_HOT, HZ_ENGINE, HZ_LIMIT, HZ_LATE };
typedef struct { int level, n, sum, falls, end; uint64_t since; } pace_t;     /* all 0 for a new game */
/* on: the output runs at 120. hold: it must not go beyond 60, whatever it can. fps: pictures counted since the last call, 0 = none new */
int pace_step(pace_t *p, int on, int hold, int fps, uint64_t now);
const char *hz_error(uint32_t r);           /* the system's answer in words */
