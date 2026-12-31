/* SPDX-License-Identifier: GPL-3.0-or-later
 * For games of any engine: how fast does the game's own time go, and which numbers in
 * its data hold it at 30? Told by what the game does, never by its name. See tempo.c. */
#pragma once
#include <stdint.h>
#define TEMPO_NUM 6
/* What held a game at 30, counted from where it is loaded: slot = 0: in its own data at off; otherwise at off in what the variable at slot points to */
typedef struct { uint32_t slot, off; int kind; } pnum_t;
typedef struct { int n; pnum_t v[2 * TEMPO_NUM]; } keep_t;
/* game_t.tempo_st */
enum { PS_NONE, PS_LOOK, PS_TRY, PS_CLOSED, PS_NOTHING, PS_HELD };
typedef struct {
  int pid; const char *tid; uint64_t base, now;
  int fps, round;                /* pictures a second, and how often that was counted so far */
  int on, stuck, unreal, deep;   /* without its limit; shows a steady 30 all the same; which engine; what the game's data points to may be read as well */
  int wish, guard;               /* its owner wants the trials; its speed may be checked */
} tempo_in;
typedef struct {
  int pid, state, guard, looks, ab, done, fixing, fix_said, save;
  uint64_t next, since, gnext, gsince; int round0, set, big, nstep, left, good;
  int speed, round;              /* % of real time once it was seen to go too fast, and how often that was measured */
  keep_t held; int is_on, seen, bad;
} tempo_t;
/* keep, st: from the settings of this game; p->save is set when they changed */
void tempo_step(tempo_t *p, const tempo_in *in, keep_t *keep, int *st);
int tempo_busy(const tempo_t *p);                     /* it is trying: nobody else should change anything now */
int tempo_fix(tempo_t *p, const tempo_in *in, int st);  /* the game goes too fast: 1 = its step is being looked for, 0 = no */
void tempo_out(tempo_t *p);                           /* the end of this program: everything as it was */
int tempo_kind_ok(int kind);
