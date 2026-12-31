/* SPDX-License-Identifier: GPL-3.0-or-later
 * How many pictures a second a game gets while the output runs at 120 Hz.
 * One that draws 70 there shows some for one refresh and some for two, and that
 * looks worse than a steady 60. So it may try, and if it does not stay well
 * above 60 it gets every second refresh, which is what it had before. It tries
 * once more after some minutes, the first time may have been a loading screen,
 * and that is all: it never goes back and forth. */
#include <string.h>
#include "hz.h"
#ifndef PACE_SETTLE
#define PACE_SETTLE 8000                     /* a change takes that long to show in the count */
#define PACE_AGAIN 180000
#endif
#define PACE_LOOKS 8                         /* counts of two seconds each */
#define PACE_LEAST 78                        /* on average, to be worth it */

int pace_step(pace_t *p, int on, int hold, int fps, uint64_t now) {
  if(!on) { memset(p, 0, sizeof(*p)); return PACE_60; }
  if(!p->level) { p->level = hold ? PACE_HALF : PACE_FULL; p->since = now; return p->level; }
  if(hold) { if(p->level != PACE_HALF) { p->level = PACE_HALF; p->n = p->sum = 0; } p->since = now; return p->level; }
  if(p->level == PACE_HALF) {
    if(!p->falls || (!p->end && now - p->since > PACE_AGAIN)) { p->level = PACE_FULL; p->since = now; p->n = p->sum = 0; p->end = p->falls > 0; }
    return p->level;
  }
  if(fps < 20 || now - p->since < PACE_SETTLE) return p->level;          /* loading, or behind the app */
  p->sum += fps; if(++p->n < PACE_LOOKS) return p->level;
  int mean = p->sum / p->n; p->n = p->sum = 0;
  if(mean < PACE_LEAST) { p->level = PACE_HALF; p->since = now; p->falls++; }
  return p->level;
}

/* As the headers of open source projects for the PS4 name them; that the PS5 means the same by them is taken for granted */
const char *hz_error(uint32_t r) {
  static const struct { uint32_t r; const char *what; } e[] = {{0x80290001, "invalid value"}, {0x80290002, "invalid address"}, {0x80290005, "invalid resolution"}, {0x80290009, "busy"}, {0x8029000b, "invalid handle"},
    {0x80290016, "unsupported output mode"}, {0x80290019, "output mode not available now"}, {0x8029001a, "invalid option"}};
  if((int32_t)r >= 0) return "yes";
  for(unsigned i = 0; i < sizeof(e) / sizeof(*e); i++) if(e[i].r == r) return e[i].what;
  return "no";
}
