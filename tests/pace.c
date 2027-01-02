/* SPDX-License-Identifier: GPL-3.0-or-later
 * src/hz.c on its own: hours of play in no time. */
#include <stdio.h>
#include "../src/hz.h"
static int bad; static uint64_t now = 1000;
static void check(const char *what, int ok) { bad += !ok; printf("%s %s\n", ok ? "ok   " : "FAIL ", what); }
/* a count every two seconds. can: what the game would draw at every refresh. How often the pace changed */
static int play(pace_t *p, int seconds, int can, int hold) {
  int was = p->level, n = 0;
  for(int i = 0; i < seconds; i++, now += 1000) {
    int top = p->level == PACE_HALF ? 60 : 120, l = pace_step(p, 1, hold, i & 1 ? (can < top ? can : top) : 0, now);
    n += l != was; was = l;
  }
  return n;
}
int main(void) {
  pace_t p = {0};
  check("60 Hz: nothing to do", pace_step(&p, 0, 0, 60, now) == PACE_60);
  play(&p, 3600, 118, 0); check("118: every refresh, for an hour", p.level == PACE_FULL && !p.falls);
  pace_t q = {0}; int n = play(&q, 7200, 66, 0); check("66: tried three times in two hours, then a steady 60", q.level == PACE_HALF && n == 6 && q.end);
  pace_t v = {0}; play(&v, 20, 95, 0); check("95: a steady 60 as well, within seconds", v.level == PACE_HALF);
  pace_t r = {0}; play(&r, 40, 12, 0); check("a loading screen says nothing", r.level == PACE_FULL); play(&r, 30, 65, 0); play(&r, 3600, 117, 0); check("a slow beginning, then fast: the second try holds", r.level == PACE_FULL && r.falls == 1);
  play(&r, 200, 65, 0); n = play(&r, 7200, 117, 0); check("slow again and again: 60 for good", r.level == PACE_HALF && !n);
  pace_t s = {0}; play(&s, 60, 118, 1); check("held at 60, whatever it can", s.level == PACE_HALF); play(&s, 5, 118, 0); check("... and let go", s.level == PACE_FULL); play(&s, 5, 118, 1); check("... at once at 60 again", s.level == PACE_HALF);
  check("back at 60 Hz: all forgotten", pace_step(&s, 0, 0, 60, now) == PACE_60 && !s.falls && !s.level);
  return bad != 0;
}
