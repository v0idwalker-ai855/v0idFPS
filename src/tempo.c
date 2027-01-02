/* SPDX-License-Identifier: GPL-3.0-or-later
 * Two things that need no knowledge of an engine.
 *
 * 1. Its speed. In the game's data there are numbers that grow like a clock: by 1 a
 * second, by 1000, by 1000000. With twice as many pictures those that are counted by
 * the picture grow twice as fast, and that is a game that goes too fast. When a game
 * is met at 60 already nothing can be said from one look, a number may well grow
 * by 2 a second. So the limit comes back for some seconds: what then grows by 1 is
 * counted by the picture, what still grows by 2 is not. This only reads.
 *
 * 2. What holds it at 30, when nothing of the system does. A time of 1/30 s and a
 * rate of 30, said in one of the usual ways, near each other. One such set at a time
 * is made 1/60 and 60 for some seconds and stays only if the game then shows about
 * 60 AND its time goes as before; otherwise it is put back. If it goes to 60 but too
 * fast, the numbers that may be its step are tried in the same way on top. Only data
 * is changed, never code. Only for games whose owner wants it.
 *
 * All of it in small pieces with pauses: a full look in one go made a running game
 * drop from 60 to 45. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"
#include "forms.h"
#include "tempo.h"
#define PIECE (1u << 20)
#define OVER 128
#define MOST (96ull << 20)
#define MAX_SEG 128
#define MAX_OBJ 2048
#define MAX_CNT 48
#define MAX_SET 48
#define TRIES 12                /* sets that may be what holds it, and those that may be its step */
#define TRY_STEP 8
#ifndef TEMPO_FROM
#define TEMPO_FROM 45000
#endif

/* --- the game's data, piece by piece: its own, then what its variables point to --- */
typedef struct { uint64_t at; uint32_t len, off, slot; } bit_t;
static vma_t all[4096], seg[MAX_SEG]; static int nall, nseg, sg, nobj, ob; static uint32_t osize; static uint64_t pos_, base_, end_, seen_; static int deep_;
static struct { uint64_t at; uint32_t slot; } obj[MAX_OBJ];
static bit_t bits[256]; static int nbits;
static uint8_t A[PIECE + OVER], B[PIECE + OVER];

static void walk(const tempo_in *in) {
  uint64_t end = in->base, top = plat_top(in->pid, in->base);
  nall = plat_vmas(in->pid, all, 4096); nseg = sg = nobj = ob = nbits = 0; pos_ = seen_ = 0; base_ = in->base; deep_ = in->deep; osize = in->unreal ? 0x1000 : 0x400;
  for(int i = 0; i < nall && nseg < MAX_SEG; i++) {
    vma_t v = all[i]; if(v.end <= base_) continue;
    if(v.start > end + 0x1000000 || v.start >= base_ + (1ull << 30) || (top > base_ && v.start >= top)) break;
    /* a PS5 game: its own module and nothing else, see kmods.c */
    if(!deep_ && v.start > base_ && !plat_in_module(in->pid, base_, v.start)) break;
    if(top > base_ && v.end > top) v.end = top;
    end = v.end; if((v.prot & (P_R | P_W | P_X)) == (P_R | P_W)) seg[nseg++] = v;
  }
  end_ = end;
}
static int data_of(uint64_t q, uint64_t *stop) {
  int a = 0, z = nall; while(a < z) { int m = (a + z) / 2; if(all[m].end <= q) a = m + 1; else z = m; }
  if(a >= nall || q < all[a].start || (all[a].prot & (P_R | P_W | P_X)) != (P_R | P_W)) return 0;
  *stop = all[a].end; return 1;
}
static int load(int pid, uint8_t *b) {
  int ok = 0; for(int i = 0; i < nbits; i++) if(bits[i].len) { if(plat_read(pid, bits[i].at, b + bits[i].off, bits[i].len)) bits[i].len = 0; else ok++; }
  return ok;
}
/* The next piece, in A. 0 = that was all. len goes a bit further than a piece, so that nothing is cut in two */
static int more(int pid) {
  nbits = 0;
  while(sg < nseg && seen_ < MOST) {
    const vma_t *v = &seg[sg]; if(pos_ < v->start) pos_ = v->start;
    if(pos_ >= v->end) { sg++; continue; }
    uint64_t left = v->end - pos_; uint32_t len = left > PIECE + OVER ? PIECE + OVER : (uint32_t)left; bits[0] = (bit_t){pos_, len, 0, 0}; nbits = 1;
    pos_ += left > PIECE ? PIECE : left; seen_ += len;
    if(load(pid, A) && deep_) for(uint32_t k = 0; k + 8 <= len && k < PIECE && nobj < MAX_OBJ; k += 8) {
      uint64_t q, stop; memcpy(&q, A + k, 8); if(q < 0x10000 || q >> 47 || q & 7 || (q >= base_ && q < end_) || !data_of(q, &stop) || stop - q < 64) continue;
      int i = nobj > 64 ? nobj - 64 : 0; while(i < nobj && obj[i].at != q) i++;
      if(i == nobj) { obj[nobj].at = q; obj[nobj++].slot = (uint32_t)(bits[0].at + k - base_); }
    }
    return 1;
  }
  uint32_t off = 0;
  for(; ob < nobj && nbits < 256 && off + osize <= PIECE; ob++) {
    uint64_t stop; if(!data_of(obj[ob].at, &stop)) continue;
    uint32_t len = stop - obj[ob].at > osize ? osize : (uint32_t)(stop - obj[ob].at); bits[nbits++] = (bit_t){obj[ob].at, len, off, obj[ob].slot}; off += osize; seen_ += len;
  }
  if(!nbits) return 0;
  load(pid, A); return 1;
}

/* --- numbers that grow like a clock ----------------------------------------- */
enum { U_F, U_D, U_FMS, U_DMS, U_MS, U_US, UNITS };
static const double per[UNITS] = {1, 1, 1000, 1000, 1000, 1e6};
static const int wide[UNITS] = {4, 8, 4, 8, 4, 4};
typedef struct { uint64_t at; int unit, even, odd, was, is; double from, last, r; } cnt_t;     /* was: 1 grew as time does, 2 as the pictures do */
enum { SP_NO, SP_LOOK, SP_SURE, SP_KNOWN, SP_NONE };
static cnt_t cnt[MAX_CNT]; static int ncnt, sp_st, sp_fps, sp_second, sp_round; static uint64_t sp_t, sp_from, sp_next;

static double val(const uint8_t *p, int u) {
  float f; double d; uint32_t i;
  if(u == U_F || u == U_FMS) { memcpy(&f, p, 4); return (double)f; }
  if(u == U_D || u == U_DMS) { memcpy(&d, p, 8); return d; }
  memcpy(&i, p, 4); return i;
}
static int about(double r, double x, double by) { return fabs(r - x) < x * by; }
static double pics(int fps) { double x = fps / 30.; return x > 1.3 && x < 2.6 ? x : 0; }

static void grown(double dt, int fps) {
  double x = pics(fps); int n[3] = {0}; for(int i = 0; i < ncnt; i++) n[cnt[i].was]++;
  for(int i = 0; i < nbits; i++) { const uint8_t *a = A + bits[i].off, *b = B + bits[i].off;
    for(uint32_t k = 0; k + 8 <= bits[i].len && k < PIECE; k += 4) {
      if(!(k & 63) && k + 64 <= bits[i].len && !memcmp(a + k, b + k, 64)) { k += 60; continue; }
      if(!memcmp(a + k, b + k, 4)) { if((bits[i].at + k) & 7 || !memcmp(a + k, b + k, 8)) continue; }
      for(int u = 0; u < UNITS; u++) {
        if(wide[u] == 8 && (bits[i].at + k) & 7) continue;
        double p = val(a + k, u), q = val(b + k, u); if(!(p > .2 && q > p && q < 4e9) || (u == U_F && q > 1e5)) continue;
        double r = (q - p) / per[u] / dt; int w = about(r, 1, .2) ? 1 : x > 0 && about(r, x, .2) ? 2 : 0;
        if(!w || n[w] >= (w == 1 ? MAX_CNT * 2 / 3 : MAX_CNT / 3) || ncnt >= MAX_CNT) continue;
        n[w]++; memset(&cnt[ncnt], 0, sizeof(cnt[0])); cnt[ncnt].at = bits[i].at + k; cnt[ncnt].unit = u; cnt[ncnt++].was = w; break;
      }
    } }
}
/* A new measure begins, a bit later: what changed just now has to arrive */
static void sp_mark(uint64_t now, int wait) { sp_from = 0; sp_next = now + (uint64_t)wait; for(int i = 0; i < ncnt; i++) cnt[i].even = cnt[i].odd = 0; }
static void sp_begin(const tempo_in *in) { walk(in); ncnt = 0; sp_st = SP_LOOK; sp_second = 0; sp_next = 0; sp_round = 0; }
/* One reading of all of them. After three seconds: how fast did each go? */
static int sample(const tempo_in *in) {
  uint8_t b[8]; uint64_t now = plat_ms(); int first = !sp_from; double dt = (double)(now - sp_from) / 1000, x = pics(in->fps);
  for(int i = 0; i < ncnt; i++) { cnt_t *c = &cnt[i];
    if(plat_read(in->pid, c->at, b, (size_t)wide[c->unit])) { c->is = 0; c->from = c->last = NAN; continue; }
    double v = val(b, c->unit); if(first) c->from = v;
    else if(c->unit <= U_DMS) {                         /* does it grow in whole steps of 1/30 s? */
      double st = (v - c->last) / per[c->unit] * 30, soft = c->unit == U_F ? v * 4e-6 : c->unit == U_FMS ? v * 4e-9 : 0;
      if(st > .5 && soft < .1) { if(fabs(st - floor(st + .5)) < .02 + soft) c->even++; else c->odd++; }
    }
    c->last = v;
  }
  if(first) { sp_from = now; return 0; }
  if(dt < 3) return 0;
  for(int i = 0; i < ncnt; i++) { cnt_t *c = &cnt[i]; double r = c->r = (c->last - c->from) / per[c->unit] / dt; c->is = about(r, 1, .06) ? 1 : x > 0 && about(r, x, .08) ? 2 : about(r, .5, .08) ? 3 : 0; }
  sp_from = 0; sp_round++; return 1;
}
static int sp_step(const tempo_in *in) {
  if(in->now < sp_next || sp_st == SP_NONE || sp_st == SP_NO) return 0;
  if(sp_st == SP_LOOK) {
    if(sp_second) {
      sp_second = 0; double dt = (double)(plat_ms() - sp_t) / 1000; if(in->fps > sp_fps - 5 && in->fps < sp_fps + 5 && load(in->pid, B) && dt < 2) grown(dt, in->fps);
      sp_next = in->now + 60; return 0;
    }
    if(ncnt < MAX_CNT && more(in->pid)) { sp_t = plat_ms(); sp_fps = in->fps; sp_second = 1; sp_next = in->now + 500; return 0; }
    sp_st = SP_SURE; sp_mark(in->now, 0);
  }
  sp_next = in->now + 330;
  if(!sample(in)) return 0;
  if(sp_st == SP_SURE) { int n = 0; for(int i = 0; i < ncnt; i++) if(cnt[i].is == 1 || cnt[i].is == 2) { cnt[n] = cnt[i]; cnt[n].was = cnt[i].is; n++; } ncnt = n; sp_st = n ? SP_KNOWN : SP_NONE; }
  return 1;
}
static int tally(int was, int is) { int n = 0; for(int i = 0; i < ncnt; i++) n += (!was || cnt[i].was == was) && cnt[i].is == is; return n; }
/* grows as the pictures do, and by whole 1/30 s, or that cannot be seen in it */
static int suspect(const cnt_t *c) { return c->was == 2 && c->is == 2 && c->odd <= c->even / 4; }

/* --- numbers that say 30 ---------------------------------------------------- */
enum { K_FS, K_FMS, K_DS, K_DMS, K_US, K_NS, K_FR, K_DR, K_IR, KINDS };          /* a time in s, ms, as double, whole us and ns; a rate as float, double and whole number */
typedef struct { pnum_t v[TEMPO_NUM]; int n, ints, score; } set_t;
static set_t set[MAX_SET]; static int nset;
int tempo_kind_ok(int k) { return k >= 0 && k < KINDS; }
static int width(int k) { return k == K_DS || k == K_DMS || k == K_DR ? 8 : 4; }
static int is_time(int k) { return k <= K_NS; }
static int is_step(int k) { return k == K_FS || k == K_FMS || k == K_DS || k == K_DMS; }
static int says30(const uint8_t *p, int k) {
  float f; double d; uint32_t u; memcpy(&u, p, 4); memcpy(&f, p, 4); if(width(k) == 8) memcpy(&d, p, 8); else d = 0;
  switch(k) {
    case K_FS: return u >= 0x3d088887 && u <= 0x3d08888b;
    case K_FMS: return f > 33.299f && f < 33.341f;
    case K_DS: return fabs(d - 1 / 30.) < 2e-8;
    case K_DMS: return d > 33.299 && d < 33.341;
    case K_US: return u == 33333 || u == 33334 || u == 33366 || u == 33367;
    case K_NS: return (u >= 33333332 && u <= 33333334) || u == 33366666 || u == 33366667;
    case K_FR: return f == 30 || (f > 29.969f && f < 29.971f);
    case K_DR: return d == 30 || (d > 29.969 && d < 29.971);
    default: return u == 30;
  }
}
/* The same for 60: twice the rate, half the time */
static void twice(uint8_t *p, int k) {
  float f; double d; uint32_t u;
  if(width(k) == 8) { memcpy(&d, p, 8); d = is_time(k) ? d / 2 : d * 2; memcpy(p, &d, 8); }
  else if(k == K_FS || k == K_FMS || k == K_FR) { memcpy(&f, p, 4); f = is_time(k) ? f / 2 : f * 2; memcpy(p, &f, 4); }
  else { memcpy(&u, p, 4); u = is_time(k) ? u / 2 : u * 2; memcpy(p, &u, 4); }
}

static void add_set(set_t *s) {
  int times = 0, forms = 0, rates = 0, same = 0; unsigned have = 0;
  for(int i = 0; i < s->n; i++) { int k = s->v[i].kind; times += is_time(k); rates += k == K_FR || k == K_DR; same += have >> k & 1; forms += !(have >> k & 1); have |= 1u << k; }
  /* Settings with a name, as engines from the Quake family on keep them: the same value as a float and as a whole number, side by side */
  if(!s->score && !times && s->n == 2 && s->v[0].kind + s->v[1].kind == K_FR + K_IR && s->v[0].kind != s->v[1].kind && s->v[1].off - s->v[0].off == 4) s->score = 5;
  if(!s->score) {
    if(!times || same > 2) return;                     /* a row of the same number is a table of something else */
    s->score = (have & (1 << K_US | 1 << K_NS) ? 4 : have & (1 << K_FMS | 1 << K_DMS | 1 << K_DS) ? 3 : 2) + (rates ? 3 : 0) + (s->ints ? 1 : 0) + (forms > 1 ? 2 : 0) + (s->v[0].slot ? 0 : 1);
  }
  for(int i = 0; i < nset; i++) for(int a = 0; a < s->n; a++) if(set[i].v[0].slot == s->v[a].slot && set[i].v[0].off == s->v[a].off) return;
  int at = nset; if(nset < MAX_SET) nset++; else { at = 0; for(int i = 1; i < MAX_SET; i++) if(set[i].score < set[at].score) at = i; if(set[at].score >= s->score) return; }
  set[at] = *s;
}
static void sets_in(const bit_t *b, int unreal) {
  set_t s = {0}; uint32_t last = 0; int over = 0; const uint8_t *p = A + b->off;
  for(uint32_t k = 0; k + 8 <= b->len; k += 4) {
    /* This engine keeps "between so many and so many a second" next to its fixed rate: rate, kind, from, kind, to */
    if(unreal && k + 20 <= b->len && k < PIECE) {
      float fix, lo, hi; uint32_t t1, t2; memcpy(&fix, p + k, 4); memcpy(&t1, p + k + 4, 4); memcpy(&lo, p + k + 8, 4); memcpy(&t2, p + k + 12, 4); memcpy(&hi, p + k + 16, 4);
      if(hi == 30 && t1 <= 2 && t2 <= 2 && lo >= 1 && lo < 30 && fix >= 10 && fix <= 240) {
        set_t e = {0}; e.score = 9; e.v[e.n++] = (pnum_t){b->slot, (uint32_t)(b->slot ? k + 16 : b->at + k + 16 - base_), K_FR}; if(fix == 30) e.v[e.n++] = (pnum_t){b->slot, (uint32_t)(b->slot ? k : b->at + k - base_), K_FR};
        add_set(&e);
      }
    }
    int kind = -1; for(int q = 0; q < KINDS && kind < 0; q++) if((width(q) == 4 || !((b->at + k) & 7)) && says30(p + k, q)) kind = q;
    if((s.n || over) && k - last > 32) { if(!over) add_set(&s); memset(&s, 0, sizeof(s)); over = 0; if(k >= PIECE) return; }
    if(kind < 0) continue;
    last = k + (uint32_t)width(kind) - 4; if(s.n == TEMPO_NUM) { over = 1; continue; }
    s.v[s.n++] = (pnum_t){b->slot, b->slot ? k : (uint32_t)(b->at + k - base_), kind}; s.ints += kind == K_IR; if(width(kind) == 8) k += 4;
  }
  if(s.n && !over) add_set(&s);
}
static int better(const void *a, const void *b) { return ((const set_t *)b)->score - ((const set_t *)a)->score; }

/* --- a set, changed and put back ------------------------------------------- */
static struct { uint64_t at; int kind; uint8_t was[8], put[8]; } now_[2 * TEMPO_NUM]; static int nnow;      /* all that is changed at the moment */
static uint64_t where(int pid, uint64_t base, const pnum_t *v) {
  uint64_t q; if(!v->slot) return base + v->off;
  return plat_read(pid, base + v->slot, &q, 8) || q < 0x10000 || q >> 47 || q & 7 ? 0 : q + v->off;
}
static void undo(int pid, int from) {
  uint8_t b[8]; for(int i = nnow - 1; i >= from; i--) { size_t w = (size_t)width(now_[i].kind);
    if(!plat_read(pid, now_[i].at, b, w) && !memcmp(b, now_[i].put, w)) plat_write_data(pid, now_[i].at, now_[i].was, w); }         /* the game wrote something else meanwhile: that is its own */
  if(from < nnow) nnow = from;
}
/* 1 = all of it is changed. 0 = nothing is: not all of them say 30 */
static int apply(int pid, uint64_t base, const pnum_t *v, int n, int ints) {
  int from = nnow; uint8_t b[8]; uint64_t at[2 * TEMPO_NUM];
  for(int i = 0; i < n; i++) { if(v[i].kind == K_IR && !ints) continue; at[i] = where(pid, base, &v[i]); if(!at[i] || plat_read(pid, at[i], b, (size_t)width(v[i].kind)) || !says30(b, v[i].kind)) return 0; }
  for(int i = 0; i < n; i++) { if((v[i].kind == K_IR && !ints) || nnow >= 2 * TEMPO_NUM) continue; size_t w = (size_t)width(v[i].kind);
    int k = nnow; now_[k].at = at[i]; now_[k].kind = v[i].kind;
    if(plat_read(pid, at[i], now_[k].was, w) || !says30(now_[k].was, v[i].kind)) { undo(pid, from); return 0; }
    memcpy(now_[k].put, now_[k].was, w); twice(now_[k].put, v[i].kind); nnow++;
    if(plat_write_data(pid, at[i], now_[k].put, w) || plat_read(pid, at[i], b, w) || memcmp(b, now_[k].put, w)) { undo(pid, from); return 0; } }
  return nnow > from;
}
/* A new level may have written its 30 again. 0 = something else stands there now */
static int hold(int pid) {
  uint8_t b[8]; int ok = 1; for(int i = 0; i < nnow; i++) { size_t w = (size_t)width(now_[i].kind);
    if(plat_read(pid, now_[i].at, b, w)) { ok = 0; continue; }
    if(!memcmp(b, now_[i].put, w)) continue;
    if(memcmp(b, now_[i].was, w) || plat_write_data(pid, now_[i].at, now_[i].put, w)) ok = 0; }
  return ok;
}
static const char *say_num(int pid, char *m, size_t n, const pnum_t *v, int k, int ints) {
  static const char *const name[KINDS] = {"1/30", "33.3", "1/30 (double)", "33.3 (double)", "33333 us", "33333333 ns", "30.0", "30.0 (double)", "30"};
  size_t at = 0; m[0] = 0; (void)pid; for(int i = 0; i < k && at + 60 < n; i++) if(v[i].kind != K_IR || ints) at += (size_t)snprintf(m + at, n - at, "%s%s at %s0x%x%s%.0x", at ? ", " : "", name[v[i].kind], v[i].slot ? "[base+" : "base+", v[i].slot ? v[i].slot : v[i].off, v[i].slot ? "]+0x" : "", v[i].slot ? v[i].off : 0);
  return m;
}

/* --- what happens when ------------------------------------------------------ */
enum { P_IDLE, P_SPEED, P_SETS, P_NEXT, P_TRY, P_CHECK, P_STEP, P_STEPPED, P_HELD, P_END };
enum { G_WAIT, G_LOOK, G_BACK, G_THIRTY, G_AGAIN, G_FAST, G_END };
int tempo_busy(const tempo_t *p) { return p->state > P_IDLE && p->state < P_HELD; }
static void state(tempo_t *p, int *st, int to) { if(*st != to) { *st = to; p->save = 1; } }
static void keep_now(const set_t *a, int ints, const set_t *b, keep_t *k) {
  memset(k, 0, sizeof(*k)); for(int s = 0; s < 2; s++) { const set_t *q = s ? b : a; if(!q) continue; for(int i = 0; i < q->n; i++) if(q->v[i].kind != K_IR || (ints && !s)) k->v[k->n++] = q->v[i]; }
}
static void give_up(tempo_t *p, const tempo_in *in, int *st, const char *why) {
  undo(in->pid, 0); p->state = P_END; p->is_on = 0; state(p, st, PS_NOTHING); if(p->fixing) p->fixing = 2;
  plat_log("%s: %s: nothing is changed", in->tid, why);
}
static int step_like(const set_t *s) { for(int i = 0; i < s->n; i++) if(is_step(s->v[i].kind)) return 1; return 0; }
static int overlaps(const set_t *a, const set_t *b) { return a->v[0].slot == b->v[0].slot && a->v[0].off == b->v[0].off; }

/* Its speed. For games that run at 60 and whose clock nobody knows */
static void guard(tempo_t *p, const tempo_in *in) {
  if(p->guard == G_END || in->now < p->gnext) return;
  switch(p->guard) {
    case G_WAIT: if(!in->guard || !in->on || in->fps < 42 || tempo_busy(p)) { p->gnext = in->now + 1000; p->good = 0; return; }
      if(++p->good < 5) { p->gnext = in->now + 1000; return; }
      p->good = 0; sp_begin(in); p->guard = G_LOOK; return;
    case G_LOOK: {
      if(!in->on || in->fps < 42 || tempo_busy(p)) { p->guard = G_WAIT; p->gnext = in->now + 20000; return; }
      sp_step(in); if(sp_st != SP_KNOWN && sp_st != SP_NONE) return;
      int bad = 0; for(int i = 0; i < ncnt; i++) bad += suspect(&cnt[i]);
      plat_log("%s: %d numbers grow like a clock, %d by the picture as in a game that goes too fast", in->tid, tally(1, 1), bad);
      if(!bad) { p->guard = ++p->looks < 3 ? G_WAIT : G_END; p->gnext = in->now + 90000ull * (uint64_t)p->looks; return; }
      p->ab = 1; p->guard = G_BACK; p->round0 = in->round; p->gsince = in->now; p->gnext = in->now + 1500; plat_log("%s: its limit is back for some seconds, to see which", in->tid); return; }
    case G_BACK:
      if(in->fps >= 26 && in->fps <= 34 && in->round > p->round0) { sp_mark(in->now, 300); p->guard = G_THIRTY; return; }
      if(in->fps > 34) p->round0 = in->round;
      if(in->now - p->gsince > 12000) { p->ab = 0; p->guard = G_END; plat_log("%s: did not go back to 30: its speed is not known", in->tid); }
      return;
    case G_THIRTY: {
      if(!sp_step(in)) { if(in->now - p->gsince > 25000) { p->ab = 0; p->guard = G_END; } return; }
      int tied = 0, free_ = tally(1, 1), n = 0;
      for(int i = 0; i < ncnt; i++) if(cnt[i].was == 2 && cnt[i].is == 1 && cnt[i].odd <= cnt[i].even / 4) { tied++; cnt[n++] = cnt[i]; }
      p->ab = 0; plat_log("%s: %d of its clocks go by the picture, %d by the time", in->tid, tied, free_);
      if(tied < 2 || (tied < 3 && tied * 4 < free_)) { p->guard = G_END; return; }          /* one alone may be a small thing on the screen. Three or more are no chance, however many others there are: a game at twice its speed had 4, next to 26 that go by the time */
      ncnt = n; p->guard = G_AGAIN; p->gsince = in->now; return; }
    case G_AGAIN: if(in->fps < 42) { if(in->now - p->gsince > 30000) p->guard = G_WAIT; return; }
      sp_mark(in->now, 1000); p->guard = G_FAST; return;
    case G_FAST:
      if(!in->on || in->fps < 42 || tempo_busy(p)) { sp_mark(in->now, 2000); return; }
      if(!sp_step(in)) return;
      { double r = 0; int n = 0; for(int i = 0; i < ncnt; i++) if(cnt[i].r > .3) { r += cnt[i].r; n++; }
        if(n) { p->speed = (int)(r / n * 100 + .5); p->round++; if(p->speed > 115 && !p->fix_said) { p->fix_said = 1; plat_log("%s: its own time goes at %d%% of real time: TOO FAST", in->tid, p->speed); } } }
      return;
    default: return;
  }
}

int tempo_fix(tempo_t *p, const tempo_in *in, int st) {
  if(p->fixing == 2 || !in->wish || p->pid != in->pid || st == PS_CLOSED || st == PS_NOTHING || p->state == P_HELD || p->is_on) return 0;
  if(!p->fixing) { p->fixing = 1; p->state = P_IDLE; plat_log("%s: its step is looked for", in->tid); }
  return 1;
}

void tempo_out(tempo_t *p) { if(p->pid) undo(p->pid, 0); p->pid = 0; }

void tempo_step(tempo_t *p, const tempo_in *in, keep_t *keep, int *st) {
  if(p->pid != in->pid) { memset(p, 0, sizeof(*p)); p->pid = in->pid; nnow = 0; sp_st = SP_NO; p->since = in->now; p->round0 = -1; }
  if(!in->base) return;
  guard(p, in);
  if(p->guard == G_FAST && p->speed > 115 && p->is_on && p->round > 1) {            /* what was kept at an earlier start turns out to be too fast */
    undo(in->pid, 0); p->is_on = 0; p->state = P_END; memset(keep, 0, sizeof(*keep)); state(p, st, PS_NOTHING); p->speed = 0; p->guard = G_END; p->save = 1; plat_log("%s: too fast with it: put back, and not done again", in->tid); return; }
  if((!in->on || !in->wish) && !p->ab) {                 /* has its limit back */
    if(nnow) { undo(in->pid, 0); plat_log("%s: its own numbers are back", in->tid); }
    if(*st == PS_TRY) state(p, st, PS_LOOK);
    p->is_on = 0; if(p->fixing == 1) p->fixing = 0; if(p->state != P_END || !in->wish) p->state = P_IDLE; p->next = 0; return;
  }
  if(p->ab) { if(nnow) undo(in->pid, 0); p->is_on = 0; if(p->state == P_HELD) p->state = P_IDLE; return; }
  if(*st == PS_NONE && p->state == P_END) { p->state = P_IDLE; p->fixing = 0; }          /* asked for once more */
  if(in->now < p->next) return;
  char m[420];
  switch(p->state) {
    case P_IDLE:
      if(keep->n) {                                      /* known from an earlier start: as soon as all of it says 30 */
        p->next = in->now + 200; if(!apply(in->pid, in->base, keep->v, keep->n, 1)) { if(in->now - p->since < 180000 || !in->stuck) return;
          memset(keep, 0, sizeof(*keep)); state(p, st, PS_LOOK); p->save = 1; plat_log("%s: what held it at 30 is not there any more: looked for again", in->tid); return; }
        p->is_on = 1; p->bad = 0; p->since = in->now; p->state = P_HELD; plat_log("%s: %s: 60 there, known from before", in->tid, say_num(in->pid, m, sizeof(m), keep->v, keep->n, 1)); state(p, st, PS_HELD); return;
      }
      if((!in->stuck && !p->fixing) || *st == PS_CLOSED || *st == PS_NOTHING) { p->next = in->now + 1000; return; }
      p->round0 = in->round; p->state = P_SPEED; p->guard = G_WAIT; p->gnext = in->now + 60000; state(p, st, PS_LOOK); sp_begin(in); return;
    case P_SPEED:
      sp_step(in); if(sp_st != SP_KNOWN && sp_st != SP_NONE) return;
      plat_log("%s: %d numbers grow like a clock%s", in->tid, tally(0, 1), p->fixing ? ", with those that go by the picture" : "");
      if(p->fixing ? !tally(2, 2) : !tally(1, 1)) { give_up(p, in, st, "its speed cannot be measured"); return; }
      walk(in); nset = 0; p->state = P_SETS; return;
    case P_SETS:
      p->next = in->now + 100; if(more(in->pid)) { for(int i = 0; i < nbits; i++) if(bits[i].len) sets_in(&bits[i], in->unreal); return; }
      { uint64_t v[16]; int k = forms_vars(in->pid, v, 16); for(int i = 0; i < k; i++) if(v[i] >= in->base && v[i] - in->base < 1u << 30) { set_t s = {0}; s.n = 1; s.score = 6; s.v[0] = (pnum_t){0, (uint32_t)(v[i] - in->base), K_FR}; add_set(&s); } }
      qsort(set, (size_t)nset, sizeof(set_t), better); plat_log("%s: %d places that say 30 in %llu MB", in->tid, nset, (unsigned long long)seen_ >> 20);
      if(!nset) { give_up(p, in, st, "no such place"); return; }
      state(p, st, PS_TRY); p->set = -1; p->big = 0; p->left = TRIES; p->nstep = -1; p->bad = 0; p->state = p->fixing ? P_STEP : P_NEXT; p->next = in->now + 500; return;       /* that it is being tried is on the disk before anything is written */
    case P_NEXT:
      if(p->fixing) { give_up(p, in, st, "none of them is its step"); return; }
      p->next = in->now + 1000;
      if(in->fps < 27 || in->fps > 33) { if(++p->bad > 120) give_up(p, in, st, "it does not stay at 30"); return; }          /* a level is loading: later */
      if(p->set >= 0 && set[p->set].ints && !p->big) p->big = 1; else { p->set++; p->big = 0; }
      if(p->set >= nset || !p->left--) { give_up(p, in, st, "none of them holds it at 30"); return; }
      { set_t *s = &set[p->set]; int same = 1; if(p->big) for(int i = 0; i < s->n; i++) same &= s->v[i].kind != K_IR;
        if((p->big && same) || !apply(in->pid, in->base, s->v, s->n, p->big)) { p->left++; return; }
        plat_log("%s: tried: %s", in->tid, say_num(in->pid, m, sizeof(m), s->v, s->n, p->big)); }
      p->since = in->now; p->round0 = in->round; p->state = P_TRY; p->next = in->now + 200; return;
    case P_TRY:
      p->next = in->now + 200;
      if(in->round < p->round0 + 2 || in->now - p->since < 2500) { if(in->now - p->since < 15000) return; }
      if(in->fps < 50 || in->fps > 75 || in->now - p->since >= 15000 || !hold(in->pid)) { undo(in->pid, 0); p->state = P_NEXT; p->next = in->now + 2500; return; }
      sp_mark(in->now, 500); p->good = 0; p->state = P_CHECK; return;
    case P_CHECK:
      if(in->fps < 50 || in->now - p->since > 30000) { undo(in->pid, 0); p->state = P_NEXT; p->next = in->now + 2500; return; }
      if(!sp_step(in)) return;
      { int fast = tally(1, 2), right = tally(1, 1); if(!fast && right && ++p->good < 2) return;
        plat_log("%s: %d pictures a second with it. %d of its clocks go as before, %d too fast", in->tid, in->fps, right, fast);
        if(!fast && right) { keep_now(&set[p->set], p->big, NULL, keep); goto kept; }
        if(!fast) { undo(in->pid, 0); p->state = P_NEXT; p->next = in->now + 2500; return; }
        /* that is what holds it, but its step is the same as before */
        for(int i = 0; i < ncnt; i++) cnt[i].was = cnt[i].is == 2 ? 2 : cnt[i].is == 1 ? 1 : 0;
        p->nstep = -1; p->left = TRY_STEP; p->state = P_STEP; } return;
    case P_STEP:
      if(p->fixing && p->nstep < 0) p->left = TRY_STEP;
      while(++p->nstep < nset) if(step_like(&set[p->nstep]) && (p->fixing || !overlaps(&set[p->nstep], &set[p->set]))) break;
      if(p->nstep >= nset || !p->left--) { give_up(p, in, st, p->fixing ? "none of them is its step" : "at 60 it goes too fast and its step is not found"); return; }
      p->seen = nnow; if(!apply(in->pid, in->base, set[p->nstep].v, set[p->nstep].n, 0)) { p->left++; return; }
      plat_log("%s: tried as its step: %s", in->tid, say_num(in->pid, m, sizeof(m), set[p->nstep].v, set[p->nstep].n, 0));
      sp_mark(in->now, 500); p->since = in->now; p->good = 0; p->state = P_STEPPED; return;
    case P_STEPPED:
      if(in->fps < 42 || in->now - p->since > 25000) { undo(in->pid, p->seen); p->state = P_STEP; p->next = in->now + 1500; return; }
      if(!sp_step(in)) return;
      { int right = tally(2, 1), fast = tally(2, 2), slow = tally(1, 3); if(right > fast && right && !slow) { if(++p->good < 2) return; plat_log("%s: %d of its clocks go right with it", in->tid, right); keep_now(p->fixing ? NULL : &set[p->set], p->big, &set[p->nstep], keep); goto kept; } }
      undo(in->pid, p->seen); p->state = P_STEP; p->next = in->now + 500; return;
    case P_HELD:
      p->next = in->now + 500; if(!hold(in->pid)) { if(++p->bad > 20) { undo(in->pid, 0); p->is_on = 0; p->bad = 0; p->state = P_IDLE; p->since = in->now; } } else p->bad = 0;
      if(in->stuck && in->now - p->since > 30000) {       /* it is there and does nothing: another version of the game? */
        undo(in->pid, 0); p->is_on = 0; memset(keep, 0, sizeof(*keep)); p->save = 1; p->state = P_IDLE; state(p, st, PS_LOOK); plat_log("%s: at 30 in spite of it: put back, looked for again", in->tid); }
      return;
    default: return;
  }
kept:
  p->state = P_HELD; p->is_on = 1; p->fixing = p->fixing ? 3 : 0; p->since = in->now; p->bad = 0; p->guard = G_WAIT; p->gnext = in->now + 30000; p->looks = 0; p->speed = 0; p->save = 1; state(p, st, PS_HELD);
  plat_log("%s: kept: %s. Remembered for its next start", in->tid, say_num(in->pid, m, sizeof(m), keep->v, keep->n, 1));
}
