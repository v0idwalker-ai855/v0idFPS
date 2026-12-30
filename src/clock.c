/* SPDX-License-Identifier: GPL-3.0-or-later
 * The clock of games of an engine of their own, found by its looks. It is only
 * read here; watch.c acts on what is found. More pictures a second make some games run too fast: their step
 * has a smallest size, and time in the game overtakes the time outside. A count
 * of pictures cannot tell; this can.
 *
 * What is looked for are seven numbers in a row in the game's own data:
 *   ms now, number of the picture, ms before, step in s, step in ms, 1 / step,
 *   rest of a ms
 * and two steps of 1/30 s side by side, which may be the smallest size. Just two:
 * a longer row is a table of something else. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "clock.h"
#define PART (256 * 1024)
#define PASS (4 * 1024 * 1024)              /* read in one go, so that the game does not notice */
#define MOST (640ull << 20)
#define MAX_SEG 256
enum { CL_WAIT, CL_FIND, CL_WATCH, CL_END };

static vma_t segs[MAX_SEG], all[4096];

void clock_reset(clock_st *c) { memset(c, 0, sizeof(*c)); }

static int looks_like(const uint8_t *b) {
  uint32_t u[3]; float f[4];
  memcpy(f, b + 12, 16);
  if(!(f[0] > .003f && f[0] < .21f) || !(fabsf(f[1] - f[0] * 1000) < .02f) || !(fabsf(f[2] * f[0] - 1) < .002f) || !(f[3] >= -1 && f[3] <= 1.001f)) return 0;
  memcpy(u, b, 12);
  uint32_t d = u[0] - u[2];
  return u[0] > 1000 && u[1] > 10 && d < 250 && fabsf((float)d - f[1]) <= 1.6f;
}

/* Only the step, said in three ways: a clock laid out differently. */
static int near_one(const uint8_t *b) {
  float f[3]; memcpy(f, b, 12);
  return f[0] > .003f && f[0] < .21f && fabsf(f[1] - f[0] * 1000) < .05f && fabsf(f[2] * f[0] - 1) < .01f;
}

static void begin(clock_st *c, int pid, uint64_t base) {
  int n = plat_vmas(pid, all, 4096);
  uint64_t end = base;
  c->base = base; c->nseg = c->seg = c->n = c->npair = c->near = 0; c->done = 0; c->v = segs;
  for(int i = 0; i < n && c->nseg < MAX_SEG; i++) {
    if(all[i].end <= base) continue;
    if(all[i].start > end + 0x1000000 || all[i].start >= base + (1ull << 30)) break;
    end = all[i].end;
    if((all[i].prot & P_R) && !(all[i].prot & P_X)) segs[c->nseg++] = all[i];
  }
  c->pos = c->nseg ? segs[0].start : 0; c->state = CL_FIND;
}

static void find(clock_st *c, int pid, const char *tid) {
  static uint8_t b[PART + 32];
  static const uint8_t pair[] = {0x89, 0x88, 0x08, 0x3d, 0x89, 0x88, 0x08, 0x3d};
  for(size_t read = 0; read < PASS && c->seg < c->nseg && c->done < MOST; ) {
    const vma_t *v = &segs[c->seg];
    if(c->pos >= v->end) { if(++c->seg < c->nseg) c->pos = segs[c->seg].start; continue; }
    size_t len = v->end - c->pos > PART ? PART : (size_t)(v->end - c->pos), with = v->end - c->pos - len >= 32 ? len + 32 : len;
    if(!plat_read(pid, c->pos, b, with)) for(size_t k = 0; k + 28 <= with && k < len; k += 4) {
      if(!memcmp(b + k, pair, 8) && (k < 4 || memcmp(b + k - 4, pair, 4)) && (k + 12 > with || memcmp(b + k + 8, pair, 4)) && c->npair < 4 && (c->pair[c->npair++] = c->pos + k)) plat_log("%s: two steps of 1/30 s at base+0x%llx", tid, (unsigned long long)(c->pos + k - c->base));
      if((v->prot & P_W) && c->n < 4 && looks_like(b + k)) { memset(&c->c[c->n], 0, sizeof(c->c[0])); c->c[c->n++].at = c->pos + k; }
      else if((v->prot & P_W) && c->near < 4 && k >= 16 && k + 28 <= with && near_one(b + k)) {
        char m[100]; for(int q = 0; q < 11; q++) { uint32_t x; memcpy(&x, b + k - 16 + 4 * q, 4); snprintf(m + 9 * q, sizeof(m) - 9 * (size_t)q, "%08x ", x); }
        c->step[c->near++] = c->pos + k; plat_log("%s: a step in three ways at base+0x%llx: %s", tid, (unsigned long long)(c->pos + k - c->base), m);
      }
    }
    c->pos += len; read += len; c->done += len;
  }
}

static void watch(clock_st *c, int pid, const char *tid, uint64_t now, int fps) {
  int left = 0, top = 0, steps = 0;
  for(int i = 0; i < c->n; i++) {
    tick_t *k = &c->c[i]; uint8_t b[28]; uint32_t u[3]; float step;
    if(!k->at) continue;
    if(plat_read(pid, k->at, b, sizeof(b))) { k->at = 0; continue; }
    memcpy(u, b, 12); memcpy(&step, b + 12, 4);
    if(k->when) {
      uint32_t ms = u[0] - k->ms, pics = u[1] - k->pic; uint64_t real = now - k->when;
      if(ms > 60000 || pics > 10000) { k->at = 0; continue; }          /* not a clock */
      if(ms && pics && real) {
        int speed = (int)((double)ms * 100 / (double)real + .5);
        if(speed > top) top = speed;
        if(!k->said || speed > k->said + 7 || speed < k->said - 7) {
          k->said = speed ? speed : 1;
          plat_log("%s: clock at base+0x%llx goes at %d%% of real time, %d steps a second of %.1f ms%s", tid, (unsigned long long)(k->at - c->base), speed,
            (int)((double)pics * 1000 / (double)real + .5), (double)step * 1000, speed > 115 ? ": TOO FAST" : "");
        }
      }
    }
    k->ms = u[0]; k->pic = u[1]; k->when = now; left++;
  }
  /* a clock laid out in a way nobody knows: its step times the pictures a second */
  if(!top) for(int i = 0; i < c->near; i++) {
    uint8_t b[12]; float step;
    if(!c->step[i] || plat_read(pid, c->step[i], b, 12) || !near_one(b)) continue;
    steps++; memcpy(&step, b, 4);
    int speed = fps >= 38 ? (int)(step * (float)fps * 100 + .5f) : 0;
    if(speed > top && speed < 400) { top = speed; if(speed > 115 && c->speed <= 115) plat_log("%s: its step is %.1f ms at %d pictures a second, %d%% of real time: TOO FAST", tid, (double)step * 1000, fps, speed); }
  }
  c->speed = top; c->round++;
  if(!left && steps) { c->next = now + 3000; return; }
  /* those that never moved, in a menu or for good: look again some other time */
  int moved = 0; for(int i = 0; i < c->n; i++) moved |= c->c[i].at && c->c[i].said;
  if(!left || (!moved && ++c->looks >= 10)) { c->looks = 0; c->state = ++c->tries < 5 ? CL_WAIT : CL_END; c->next = now + 60000ull * (uint64_t)c->tries; return; }
  c->next = now + 3000;
}

void clock_step(clock_st *c, int pid, const char *tid, uint64_t base, uint64_t now, int fps) {
  if(c->state == CL_END || !base || now < c->next) return;
  if(c->state == CL_WAIT) { if(!c->next) { c->next = now + 5000; return; } begin(c, pid, base); return; }
  if(c->state == CL_WATCH) { watch(c, pid, tid, now, fps); return; }
  find(c, pid, tid); c->next = now + 100;
  if(c->seg < c->nseg && c->done < MOST) return;
  plat_log("%s: looked for its clock in %llu MB, %d like one", tid, (unsigned long long)(c->done >> 20), c->n);
  c->state = CL_WATCH; c->next = now;
}
