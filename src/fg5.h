/* SPDX-License-Identifier: GPL-3.0-or-later
 * Pictures in between for games made for the PS5, experimental. See fg5.c. */
#pragma once
#include <stdint.h>
#include "../gpu/blob5.h"
enum { FG5_OFF, FG5_SOON, FG5_ON, FG5_NO, FG5_LATE };        /* what fg5_step says: preparing, works, not possible, at the next start */
#define FG5_SLOT 4
enum { I5_REG, I5_FLIP, I5_STATUS, I5_KEEP, I5_EVENT = I5_KEEP, I5_SAFE, I5_NUM };       /* functions a game imports; the first three are replaced */
typedef struct {
  int pid, old; const char *tid;           /* old: the game was there before this program */
  uint64_t base, born;
  uint64_t code, note;                     /* CODE5 bytes nobody uses at the end of its code; end of 384 bytes nobody uses in its data; 0 = not known yet, or none */
  uint64_t near;                           /* somewhere in its import table, 0 = not known */
  int known;                               /* they worked in it before: then there is less to wait for */
  int limit;                               /* it goes too fast without its limit: off only while there are ours, by blob5.c */
  int fast;                                /* the TV runs at 120 Hz: ours go between 60 of its own, and only if it holds them */
} fg5_game_t;
typedef struct {
  int fine, backs, stay; uint64_t back_at; int step, go, ready, few, fps, made, before, still, idle, low, strikes, rushes, n[I5_NUM], put[I5_NUM];
  uint64_t next, since, when, at[I5_NUM][FG5_SLOT], fn[I5_NUM], rec, block, shot, total, is[I5_NUM]; int other; uint32_t flips, sum, named;
  int level, drop, calm; uint64_t ticks[2];     /* how light ours are made (LEVELS5), lighter while the game is slower than it was, and back once it has been fine for a while, unless that made it slower again; seconds in a row in which it was slower than it should be, seconds in which that is not asked; the chip's clock and ours a second ago */
  int refused, known, fast, one, limit, small, probe, main, wide; uint64_t spare, had, all, two, single;     /* two, single: what it takes for two pictures and what has to be left, and for one; set when it was the memory */     /* room for one picture of ours only; small: it was the memory, smaller pictures might do */
} fg5_t;                                   /* all 0 for a new game. fps: pictures of the game itself a second; made: ours */
int  fg5_step(fg5_t *f, const fg5_game_t *g, int want, int may, uint64_t now);       /* want: switched on; may: it can go on now, the console is not hot */
#define FG5_END 12
const char *fg5_waits(const fg5_t *f);     /* what is still missing although it is wanted; NULL = nothing that has to do with how the game shows its pictures */
static inline int fg5_busy(const fg5_t *f) { return f->step > 0 && f->step < FG5_END; }      /* it counts the pictures now, and has the end of the game's data */
int  fg5_listens(const fg5_t *f);          /* its pictures are listened to from now on */
void fg5_out(fg5_t *f, int pid);           /* the game as it was */
