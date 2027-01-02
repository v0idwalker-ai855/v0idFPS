/* SPDX-License-Identifier: GPL-3.0-or-later
 * A pretend PS5 game with a pretend chip and TV, for the pictures in between.
 * The chip reads the real packets out of the game's list and runs the real
 * programs (gpu/fg5.c, for the processor); the TV shows one picture every 60th
 * of a second and writes down which. What it cannot tell: whether the real chip
 * takes these packets, how pictures are laid out in tiles, how long it takes.
 * argv: root tid flags, or "pictures", full, half or quarter, how light: how good they are, in dB.
 * D compressed  L in lines  M, O little memory of either kind  R the system takes no more pictures
 * N it does not take a flip of ours  F lists nearly full  U other lists  T TV at 120 Hz  S 60 a second
 * B the chip never reports  E goes by flip events  W ... and lets the chip wait  H 3840 x 2160
 * C three pictures  X with an option  V gets slower by it  Z a library that comes late  K 10 bit  P flips from the processor
 * Y nearly no memory of either kind  I one place in memory never says that a picture has left the TV  G asks how big the TV is, 4 times the memory
 * p takes a block of 6236 MB, a number that stands five times in its code, of 4 more  q the same and closes if it is less  h the same and hangs  m another such number  c among its constants too
 * s asks how much there is and leaves 4 MB of it  e the system does not say how much is free
 * v gets slower by it unless ours are made the lightest way  J starts its next picture when it hears that the last one shows, and needs most of its time for it
 * A for the whole program: asks for 30 like any game  Q has the function for its lists, never calls it */
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define HOST
#include "../gpu/fg5.c"
#undef W
#undef H
#undef CW
#undef CH
#include "../gpu/blob5.h"
#include "../src/gpu5_bin.h"
typedef uint32_t u32; typedef uint64_t u64;
static int wrong, badargs; static char first[200];
#define WRONG(...) do { if(!wrong++) snprintf(first, sizeof(first), __VA_ARGS__); } while(0)

/* pictures, one line after the other */
static void size_of(const v8i *t, int *w, int *h) { *w = (int)((t->w[2] & 0xfff) << 2 | t->w[1] >> 30) + 1; *h = (int)(t->w[2] >> 14 & 0x3fff) + 1; }
static u32 *pixel(const v8i *t, int x, int y) {
  int w, h; static u32 none; size_of(t, &w, &h);
  if(t->w[3] != 0x91b00fac || x < 0 || y < 0 || x >= w || y >= h) { WRONG("pixel %d %d of %d x %d", x, y, w, h); return &none; }
  return (u32 *)(((u64)(t->w[1] & 0xff) << 32 | t->w[0]) << 8) + (size_t)y * (size_t)w + x;
}
static int ten(const v8i *t) { u32 f = t->w[1] >> 20 & 0x1ff; if(f != 50 && f != 56) WRONG("format %u", f); return f == 50; }
static u32 pack3(rgb_t c, int hdr) { float m = hdr ? 1023 : 255; int s = hdr ? 10 : 8; u32 r = (u32)(fminf(1, fmaxf(0, c.x)) * m + .5f), g = (u32)(fminf(1, fmaxf(0, c.y)) * m + .5f), b = (u32)(fminf(1, fmaxf(0, c.z)) * m + .5f); return r | g << s | b << 2 * s | (hdr ? 3u << 30 : 255u << 24); }
static rgb_t unpack3(u32 v, int hdr) { float m = hdr ? 1023 : 255; int s = hdr ? 10 : 8; u32 k = hdr ? 1023 : 255; return (rgb_t){(float)(v & k) / m, (float)(v >> s & k) / m, (float)(v >> 2 * s & k) / m}; }
rgb_t host_load(const v8i *t, int x, int y) { return unpack3(*pixel(t, x, y), ten(t)); }
void host_store(const v8i *t, int x, int y, rgb_t c) { *pixel(t, x, y) = pack3(c, ten(t)); }
static float grain(int x, int y) { unsigned n = (unsigned)x * 374761393u + (unsigned)y * 668265263u; n = (n ^ n >> 13) * 1274126177u; return (float)((n ^ n >> 16) & 65535) / 65535; }
static float soft(float x, float y) { int i = (int)floorf(x), j = (int)floorf(y); float a = x - (float)i, b = y - (float)j; a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b);
  return (grain(i, j) * (1 - a) + grain(i + 1, j) * a) * (1 - b) + (grain(i, j + 1) * (1 - a) + grain(i + 1, j + 1) * a) * b; }
static void draw(u32 *p, int w, int h, float t, float vx, float vy, float zoom, int hdr) {
  for(int y = 0; y < h; y++) for(int x = 0; x < w; x++) {
    float u = ((float)x - vx * t) / zoom, v = ((float)y - vy * t) / zoom, k = .5f * soft(u / 41, v / 41) + .3f * soft(u / 13, v / 13) + .2f * soft(u / 5, v / 5); rgb_t c = {k, .8f * k + .1f, 1 - k};
    if(y > h - 40 && y < h - 16 && x > 40 && x < 240) c = x % 16 < 8 ? (rgb_t){1, 1, 1} : (rgb_t){.05f, .05f, .05f};       /* numbers on top */
    p[(size_t)y * (size_t)w + (size_t)x] = pack3(c, hdr);
  } }
static double db(const u32 *a, const u32 *b, int n, int hdr) { double s = 0; for(int i = 0; i < n; i++) { rgb_t p = unpack3(a[i], hdr), q = unpack3(b[i], hdr); double x = p.x - q.x, y = p.y - q.y, z = p.z - q.z; s += (x * x + y * y + z * z) / 3; } return s > 0 ? 10 * log10(n / s) : 99; }
typedef void prog_t(unsigned long long, int, int, int, int, int);
static void all_groups(prog_t *f, u64 tab, int arg, int gx, int gy) { for(int j = 0; j < gy; j++) for(int i = 0; i < gx; i++) for(int y = 0; y < 8; y++) for(int x = 0; x < 8; x++) f(tab, arg, i, j, x, y); }

/* ---- the chip ---- */
static double secs(void); static volatile u64 label14; static int stuck;
static struct { u32 n; int width; float vx, vy, zoom; } truth; static int runs, lists, quick, mute, hdr, slower, light, level_now; static double best_db = 99, mix_db; static u32 *want_pic;
static int ticks, torn, words, cur = -1; static u64 own[2];
static int queue[64], shown[4096], nshown; static int64_t queue_arg[64], shown_arg[4096]; static unsigned qw, qr; static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static void on_tv(int idx, int64_t arg) { pthread_mutex_lock(&lock); queue[qw % 64] = idx; if(idx == 14) label14 = 1; queue_arg[qw++ % 64] = arg; pthread_mutex_unlock(&lock); }
static void check_made(const table_t *t) {
  int w, h; size_of(&t->out, &w, &h); size_t n = (size_t)w * (size_t)h; u32 *old = pixel(&t->old, 0, 0), *new_ = pixel(&t->new_, 0, 0), *out = pixel(&t->out, 0, 0), *mix = malloc(n * 4);
  draw(want_pic, w, h, (float)truth.n - .5f, truth.vx, truth.vy, truth.zoom, hdr); for(size_t i = 0; i < n; i++) { rgb_t a = unpack3(old[i], hdr), b = unpack3(new_[i], hdr); mix[i] = pack3((rgb_t){(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2}, hdr); }
  double d = db(out, want_pic, (int)n, hdr); if(d < best_db) { best_db = d; mix_db = db(mix, want_pic, (int)n, hdr); } free(mix);
}
static int chip(const u32 *p, const u32 *end) {
  const u32 *begin = NULL; u32 sh[0x300] = {0}; int disp = 0, clean = 1, flushed = 0; static const struct { u32 at, r; prog_t *f; int cells; } prog[] = {{FG5_TINY, FG5_TINY_R, main_tiny, 4}, {FG5_SHRINK, FG5_SHRINK_R, main_shrink, 1}, {FG5_SEARCH, FG5_SEARCH_R, main_search, 1}, {FG5_CUT, FG5_CUT_R, main_cut, 2}, {FG5_EXACT, FG5_EXACT_R, main_exact, 1}, {FG5_CALM, FG5_CALM_R, main_calm, 1}, {FG5_QUAD, FG5_QUAD_R, main_quad, 3}};
  /* which programs, by how light ours are made; and the word each gets */
  enum { ALL = 10 }; static const int orders[LEVELS5][ALL] = {{0, 1, 2, 3, 5, 5, 5, 5, 4, 6}, {0, 1, 2, 3, 5, 5, 5, 5, 4, 6}}, argss[LEVELS5][ALL] = {{0, 0, 0, 0, 8, 4 | 1 << 8, 2, 1 | 1 << 8, 2, 1 | 1 << 8}, {0, 0, 0, 0, 8, 4 | 1 << 8, 2, 1 | 1 << 8, 2, 0 | 1 << 8}};
  int may = (1 << LEVELS5) - 1, lv = 0; const int *order = orders[0], *args = argss[0];
  while(p < end) {
    u32 h = p[0], op = h >> 8 & 255, n = (h >> 16 & 0x3fff) + 1; u64 a;
    if(h >> 30 != 3 || p + 1 + n > end) { WRONG("no packet: %08x", h); break; }
    switch(op) {
    case 0x10: if(p[1] == 0xf11b) on_tv((int)p[3], (int64_t)((u64)p[6] << 32 | p[5])); break;
    case 0x93: { a = (u64)p[3] << 32 | p[2]; if(n != 8 || p[1] != 0x113 || a != (u64)&label14) WRONG("wait"); double s = secs(); while(label14 && secs() - s < 2) usleep(200); if(label14) WRONG("the chip waits for ever for ours"); begin = p; break; }
    case 0x46: if(!begin) begin = p; if(p[1] != 0x407) WRONG("event %x", p[1]); flushed = 1; break;
    case 0x49: a = (u64)p[4] << 32 | p[3]; if(n == 7 && p[1] == 0x0620e528 && p[2] == 0x63010000) { *(volatile u64 *)a = (u64)(secs() * 1e8); ticks++; break; } if(n != 7 || (p[1] != 0x0620e514 && p[1] != 0x0620e528) || p[2] != 0x23010000) WRONG("release"); if(begin && p[1] == 0x0620e528) words = (int)(p + 8 - begin); if(!mute || p[1] == 0x0620e514) *(volatile u32 *)a = p[5]; if(disp && disp != ALL) WRONG("label after %d", disp); break;
    case 0x3c: a = (u64)p[3] << 32 | p[2]; if(p[1] != 0x13 || p[5] != ~0u || *(volatile u32 *)a != p[4]) WRONG("the chip waits for ever"); break;
    case 0x58: if(n != 7 || !flushed || (p[7] != 0x3a0 && p[7] != 0x53a1)) WRONG("acquire"); clean = 1; break;
    case 0x76: if(!(h & 2)) WRONG("not compute"); for(u32 i = 1; i < n; i++) sh[p[1] + i - 1] = p[1 + i]; break;
    case 0x15: {
      u64 code = (u64)sh[0x20d] << 40 | (u64)sh[0x20c] << 8, tab = (u64)sh[0x241] << 32 | sh[0x240]; const table_t *t = (const table_t *)tab; int k = 0, w, h_;
      for(int l = 0; l < LEVELS5; l++) if(disp >= ALL || (code - prog[orders[l][disp]].at) & 0xfff || memcmp((const void *)code, gpu_fg5 + prog[orders[l][disp]].at, 64) || (int)sh[0x242] != argss[l][disp] || t->half != (int)half5((u32)t->w)) may &= ~(1 << l);
      if(!may) { WRONG("program %d fits no level", disp); disp++; break; }
      lv = __builtin_ctz((unsigned)may); order = orders[lv]; args = argss[lv]; k = order[disp];
      if(!(h & 2) || n != 4) { WRONG("dispatch %d", disp); break; }
      if(!clean && k != 5) WRONG("no barrier before %d", disp);
      const uint8_t *c = (const uint8_t *)code; if((code - prog[k].at) & 0xfff || memcmp(c, gpu_fg5 + prog[k].at, 64) || sh[0x212] != prog[k].r || sh[0x213] != 0x986 || sh[0x207] != 8 || sh[0x208] != 8 || sh[0x209] != 1 || (int)sh[0x242] != args[disp]) WRONG("program %d", disp);
      size_of(&t->out, &w, &h_); int cw = ((w >> t->half) + 7) / 8, ch = ((h_ >> t->half) + 7) / 8;
      if(t->w != w || t->h != h_ || t->cw != cw || t->ch != ch || w != truth.width || (tab & 255)) WRONG("table");
      int c8 = prog[k].cells; if((int)p[1] != (c8 == 4 ? ((w >> t->half) + 7) / 8 : c8 == 3 ? (w + 15) / 16 : c8 == 2 ? 1 : c8 ? (cw + 7) / 8 : (w + 7) / 8) || (int)p[2] != (c8 == 4 ? ((h_ >> t->half) + 7) / 8 : c8 == 3 ? (h_ + 15) / 16 : c8 == 2 ? 1 : c8 ? (ch + 7) / 8 : (h_ + 7) / 8) || p[3] != 1 || p[4] != 5) WRONG("size of %d", disp);
      if(!disp) { u64 at = (u64)(t->out.w[1] & 0xff) << 40 | (u64)t->out.w[0] << 8; int own_ = at == own[0] ? 14 : at == own[1] ? 15 : -1; pthread_mutex_lock(&lock); torn += own_ < 0 || cur == own_; for(unsigned q = qr; q != qw; q++) torn += queue[q % 64] == own_; pthread_mutex_unlock(&lock); }       /* never into one that shows or is about to */
      if(lists < quick) all_groups(prog[k].f, tab, args[disp], (int)p[1], (int)p[2]);
      if(++disp == ALL && __builtin_popcount((unsigned)may) == 1 && lists < quick) { runs++; check_made(t); }
      clean = flushed = 0; break; }
    default: WRONG("packet %x", op);
    }
    p += n + 1;
  }
  if(disp) { lists++; if(disp != ALL || __builtin_popcount((unsigned)may) != 1) WRONG("%d programs", disp); level_now = lv; if(slower || (light && lv < LEVELS5 - 1)) usleep(45000); }
  return disp;
}

/* ---- the TV ---- */
static u64 vblanks, flips_done, last_arg; static int hz = 60; static double t0;
static double secs(void) { struct timespec a; clock_gettime(CLOCK_MONOTONIC, &a); return (double)a.tv_sec + (double)a.tv_nsec / 1e9; }
static int rate; static u64 vb_time;
static void *tv(void *p) {
  (void)p; double step = 1 / (hz * .999), next = t0 = secs();
  for(;;) {
    next += step; double left = next - secs(); if(left > 0) usleep((unsigned)(left * 1e6));
    pthread_mutex_lock(&lock); vblanks++; vb_time = (u64)((secs() - t0) * 1e6) + 1000000; if(qr != qw && !(vblanks % (u64)(rate + 1))) { if(cur == 14 && queue[qr % 64] != 14 && !stuck) label14 = 0; cur = queue[qr % 64]; last_arg = (u64)queue_arg[qr++ % 64]; flips_done++; if(nshown < 4096) { shown_arg[nshown] = (int64_t)last_arg; shown[nshown++] = cur; } } pthread_mutex_unlock(&lock);
  }
  return NULL;
}

/* ---- the system ---- */
#define HANDLE 0x1234567
static u64 room = 300, flex = 200; static int holds, single; static int allocs, releases, maps, unmaps, regs, ours, unregs, take = 1, refuse;
static u64 DmemSize(void) { return 13ull << 30; }
static int mum; static int Avail(int64_t a, int64_t b, u64 al, int64_t *phys, u64 *size) { if(mum) return (int)0x8002000c; badargs += a || b != 13ll << 30 || al != 0x200000; *phys = 0x40000000; *size = room << 20; return 0; }
static u32 Safe(u32 **up, u32 n, u32 zero, u32 h, int idx) { badargs += n != 32 || zero || h != HANDLE || idx != 14; u32 *p = *up; memset(p, 0, 128); p[0] = 0xc0079300; p[1] = 0x113; p[2] = (u32)(u64)&label14; p[3] = (u32)((u64)&label14 >> 32); p[6] = p[7] = ~0u; p[8] = 0x40; p[9] = 0xc0151000; *up = p + 32; return 0; }       /* as vicefx describes it */
static int USleep(u32 us) { holds++; return usleep(us); } static u64 Clock(void) { return (u64)((secs() - t0) * 1e6); }
static int ResStat(int h, u32 *o) { badargs += h != HANDLE; memset(o, 0, 48); o[0] = o[2] = 3840; o[1] = o[3] = 2160; o[4] = 60; return 0; }
static int Alloc(int64_t a, int64_t b, u64 n, u64 al, int type, int64_t *phys) { if(type == 0) { badargs += a || b != 13ll << 30 || n != 0x14000 || al != 0x4000; *phys = 0x50000000; return 0; } badargs += a || b != 13ll << 30 || al != 0x200000 || type != 3 || n & 0x1fffff; if(n > room << 20) return (int)0x80020023; allocs++; *phys = 0x40000000; return 0; }
static int Map(void **out, u64 n, int prot, int flags, int64_t phys, u64 al) { if(phys == 0x50000000) { badargs += prot != 3 || flags || n != 0x14000 || al != 0x4000; *out = mmap(NULL, n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return 0; } badargs += prot != 0x33 || flags || phys != 0x40000000 || al != 0x200000; maps++; char *m = mmap(NULL, n + al, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); *out = (void *)(((u64)m + al - 1) & ~(al - 1)); return 0; }
static int Munmap(void *a, u64 n) { (void)a; (void)n; unmaps++; return 0; }
static int Release(int64_t phys, u64 n) { badargs += phys != 0x40000000 || !n; releases++; return 0; }
static int FlexRoom(u64 *o) { *o = flex << 20; return 0; }
static int MapFlex(void **out, u64 n, int prot, int flags) { badargs += prot != 3 || flags; *out = mmap(NULL, n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return 0; }
static int Mprot(void *a, u64 n, int prot) { badargs += n != 0x4000 || prot != 1 || ((u64)a & 0x3fff); return mprotect(a, n, PROT_READ | PROT_EXEC); }
static int Reg(int h, int set, int start, const pic5_t *p, int n, const attr5_t *a, int cat, void *opt) {
  badargs += h != HANDLE || cat != 7; if(set == 3) { ours++; badargs += start != 14 || (n == 2) == single || (n == 2 && p[1].data - p[0].data < (u64)a->width * a->height * 4) || p[0].meta || p[n - 1].meta || opt; if(!take) return (int)0x80290001; own[0] = p[0].data; own[1] = n == 2 ? p[1].data : 0; } else regs++; return set; }
static int Unreg(int h, int set) { badargs += h != HANDLE || set != 3; unregs++; return 0; }
static int FlipStat(int h, u64 *o) { badargs += h != HANDLE; pthread_mutex_lock(&lock); memset(o, 0, 128); o[0] = flips_done; o[1] = (u64)(secs() * 1e6); o[3] = last_arg; o[6] = (u64)(qw - qr) << 32; o[7] = (u32)cur; pthread_mutex_unlock(&lock); return 0; }
static int VbStat(int h, u64 *o) { badargs += h != HANDLE; pthread_mutex_lock(&lock); o[0] = vblanks; o[1] = vb_time; o[2] = o[3] = 0; pthread_mutex_unlock(&lock); return 0; }
static int SetRate(int h, int r) { badargs += h != HANDLE; rate = r; return 0; }
static int Open(void) { return HANDLE; }
static int Event(void) { return 0; }
typedef struct { u32 *bottom, *top, *up, *down; void *more, *user; u32 kept; } dcb_t; static int other;
static u32 *SetFlip(dcb_t *d, u32 h, int idx, u32 mode, int64_t arg) {
  badargs += h != HANDLE || mode != 1; u32 *p = d->up; if(idx >= 14 && refuse) return NULL;
  if(d->up + 24 > d->down) return NULL;
  memset(p, 0, 96); p[0] = 0xc0161000; p[1] = 0xf11b; p[2] = h; p[3] = (u32)idx; p[4] = mode; p[5] = (u32)arg; p[6] = (u32)((u64)arg >> 32); d->up += 24; if(other) d->kept++; return p; }

static int number(const char *w, int level) {
  int hh = 720, ww = 1280, half = !strcmp(w, "half") ? 1 : !strcmp(w, "quarter") ? 2 : 0; float z = half ? 2 : 1; hdr = 1; size_t n = (size_t)ww * (size_t)hh; u64 v[4]; for(int i = 0; i < 4; i++) v[i] = (u64)mmap(NULL, n * 4, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  static const float way[][2] = {{0, 0}, {10, -4}, {24, 6}, {56, 14}, {90, 20}, {9000, 0}};         /* the last: another place */
  for(int k = 0; k < 6; k++) {
    static table_t t; draw((u32 *)v[0], ww, hh, 0, way[k][0], way[k][1], z, 1); draw((u32 *)v[1], ww, hh, 1, way[k][0], way[k][1], z, 1); want_pic = (u32 *)v[3];
    if(k == 5) for(size_t i = 0; i < n; i++) { rgb_t q = unpack3(((u32 *)v[0])[i], 1); ((u32 *)v[0])[i] = pack3((rgb_t){q.x * .5f, q.y * .5f, q.z * .5f}, 1); }
    for(int i = 0; i < 3; i++) { v8i *d = i == 0 ? &t.old : i == 1 ? &t.new_ : &t.out; u32 q[8] = {(u32)(v[i] >> 8), (u32)(v[i] >> 40) | 50u << 20 | (u32)((ww - 1) & 3) << 30, (u32)(ww - 1) >> 2 | (u32)(hh - 1) << 14, 0x91b00fac, 0, 0x700000, 0, 0}; memcpy(d, q, 32); }
    t.w = ww; t.h = hh; t.half = half; t.cw = ((ww >> half) + 7) / 8; t.ch = ((hh >> half) + 7) / 8; free((void *)t.mem); t.mem = (u64)malloc((size_t)(t.cw * t.ch) * 16 + 64 + (size_t)(ww >> half) * (size_t)(hh >> half) * 8); int gx = (t.cw + 7) / 8, gy = (t.ch + 7) / 8; u64 a = (u64)&t;
    all_groups(main_tiny, a, 0, ((ww >> half) + 7) / 8, ((hh >> half) + 7) / 8); all_groups(main_shrink, a, 0, gx, gy); all_groups(main_search, a, 0, gx, gy); all_groups(main_cut, a, 0, 1, 1); int cut = ((int *)t.mem)[4 * t.cw * t.ch]; wrong += cut != (k == 5);
    for(int i = 0; i < 4; i++) all_groups(main_calm, a, 8 >> i | (i & 1) << 8, gx, gy);
    all_groups(main_exact, a, 2, gx, gy); all_groups(main_quad, a, (!level) | (level > 1) << 1 | 1 << 8, (ww + 15) / 16, (hh + 15) / 16);
    truth.n = 1; truth.zoom = z; truth.vx = way[k][0]; truth.vy = way[k][1]; best_db = 1e9; check_made(&t); printf("%.0f %.0f %.1f %.1f %d\n", (double)way[k][0], (double)way[k][1], best_db, mix_db, wrong + (cut && memcmp((u32 *)v[2], (u32 *)v[1], n * 4)));
  }
  return wrong;
}

int main(int c, char **v) {
  if(c > 2 && !strcmp(v[1], "pictures")) return number(v[2], c > 3 ? atoi(v[3]) : 0);
  if(c < 4) return 2;
  const char *f = v[3]; u64 base = 0x100000000ull; size_t text = 0x8000; pthread_t th; char path[256], tmp[256];
#define IS(ch) (!!strchr(f, ch))
  uint8_t *t = mmap((void *)base, text, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
  u64 *got = mmap(t + text, 0x8000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); memset(t, 0x90, 0x5000); const u64 stock = 0x185c00000ull, extra = 0x14ce00000ull; int block = IS('p') || IS('q');
  for(int i = 0; block && i < (IS('x') ? 10 : 5); i++) for(int k = 0; k < 1 + IS('m'); k++) { uint8_t *z = t + 0x1000 + i * 77 + k * 40; z[0] = 0x48 + (i & 1); z[1] = 0xb8 + (uint8_t)(i & 7); memcpy(z + 2, k ? &extra : &stock, 8); }
  if(IS('x')) { t[0x1c00] = 0xbf; int pages = (int)(stock >> 14); memcpy(t + 0x1c01, &pages, 4); }              /* and its number of pages */
  { const u64 two[] = {0x23f000000ull, 0x23f800000ull, 0x13f800000ull}; for(int i = 0; block && i < 18; i++) { uint8_t *z = t + 0x1800 + i * 31; z[0] = 0x48; z[1] = 0xb8; memcpy(z + 2, &two[i % 3], 8); } }      /* two numbers side by side, as one big game has them */
  mprotect(t, text, PROT_READ | PROT_EXEC); if(IS('c')) { u64 *k = mmap(t + text + 0x8000, 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); k[9] = stock; mprotect(k, 0x4000, PROT_READ); } mum = IS('e');
  hz = IS('T') ? 120 : 60; hdr = IS('K'); mute = IS('B'); slower = IS('V'); light = IS('v'); refuse = IS('N'); take = !IS('R'); other = IS('U'); if(IS('M')) room = IS('H') ? 76 : 60; if(IS('G')) room = 18; if(getenv("FG5_ROOM")) room = (u64)atoi(getenv("FG5_ROOM")); if(IS('Y')) room = 9; if(IS('O') || IS('Y')) flex = 1; stuck = IS('I'); single = IS('M') || IS('G');
  int n = IS('C') ? 3 : 2, w = IS('H') || IS('G') ? 3840 : 640, h = IS('H') || IS('G') ? 2160 : 360; quick = IS('H') || IS('G') || IS('S') ? 0 : 4;         /* drawing takes time that a game at 60 does not have */ truth.width = w; truth.zoom = 1; truth.vx = 12; truth.vy = -4; want_pic = malloc((size_t)w * (size_t)h * 4);
  got[5] = IS('P') ? 0 : (u64)&SetFlip; if(IS('Z')) got[5] = 0;
  got[6] = (u64)&Reg; got[7] = (u64)&FlipStat; if(IS('E')) got[8] = (u64)&Event; if(IS('W')) got[9] = (u64)&DmemSize;
  snprintf(path, sizeof(path), "%s/run/%d", v[1], getpid()); snprintf(tmp, sizeof(tmp), "%s/tmp%d", v[1], getpid());
  for(int late = 0; late < 1 + IS('Z'); late++) {
    FILE *o = fopen(tmp, "w"); fprintf(o, "tid %s\nmod eboot.bin %lx\n", v[2], base);
    const struct { const char *n; void *p; } sym[] = {{"sceVideoOutRegisterBuffers2", Reg}, {"sceVideoOutUnregisterBuffers", Unreg}, {"sceVideoOutGetFlipStatus", FlipStat}, {"sceVideoOutGetVblankStatus", VbStat}, {"sceVideoOutAddFlipEvent", Event}, {"sceKernelGetDirectMemorySize", DmemSize}, {"sceKernelAvailableDirectMemorySize", Avail},
      {"sceKernelAllocateDirectMemory", Alloc}, {"sceKernelMapDirectMemory", Map}, {"sceKernelMunmap", Munmap}, {"sceKernelReleaseDirectMemory", Release}, {"sceKernelAvailableFlexibleMemorySize", FlexRoom}, {"sceKernelMapFlexibleMemory", MapFlex}, {"sceKernelMprotect", Mprot}, {"sceKernelUsleep", USleep}, {"sceKernelGetProcessTime", Clock}, {"sceAgcDriverWaitUntilSafeForRendering", Safe}, {"sceVideoOutGetResolutionStatus", ResStat}};
    for(size_t i = 0; i < sizeof(sym) / sizeof(*sym); i++) fprintf(o, "sym %s %lx\n", sym[i].n, (u64)sym[i].p);
    if(IS('s')) got[13] = (u64)&DmemSize;
    if(IS('G')) got[12] = (u64)&ResStat;
    if(IS('A')) { got[4] = (u64)&SetRate; got[3] = (u64)&Open; fprintf(o, "sym sceVideoOutSetFlipRate %lx\nsym sceVideoOutOpen %lx\n", (u64)&SetRate, (u64)&Open); }
    if(late == IS('Z')) { fprintf(o, "sym sceAgcDcbSetFlip %lx\n", (u64)&SetFlip); if(IS('W')) fprintf(o, "sym sceAgcDcbWaitUntilSafeForRendering %lx\n", (u64)&DmemSize); }
    fclose(o); rename(tmp, path);
    if(!late) { printf("%d %lx %lx %lx\n", getpid(), (u64)t + text - 2560, (u64)got + 0x8000 - 32, (u64)&got[5]); fflush(stdout); }
    usleep(getenv("VF_HURRY") ? (unsigned)atoi(getenv("VF_HURRY")) * 1000 : 1200000);          /* in a hurry: names its pictures right at its start */
    if(late) got[5] = (u64)&SetFlip;
  }
  /* the game */
  if(block) { u64 z[5]; for(int i = 0; i < 5; i++) { memcpy(&z[i], (void *)(t + 0x1002 + i * 77), 8); badargs += z[i] != z[0]; } room = 4 + ((stock - z[0]) >> 20); if(IS('h') && z[0] != stock) for(;;) pause(); if(IS('q') && z[0] != stock) { unlink(path); return 1; } }
  if(IS('s')) { u64 z = ((u64 (*)(void))((volatile u64 *)got)[13])(); room = 4 + ((DmemSize() - z) >> 20); badargs += z > DmemSize(); }
  if(got[12]) { u32 o[12]; badargs += ((int (*)(int, u32 *))((volatile u64 *)got)[12])(HANDLE, o) != 0; w = (int)o[0]; h = (int)o[1]; }
  u32 *pic[3]; pic5_t p[3]; memset(p, 0, sizeof(p)); size_t len = ((size_t)w * (size_t)h * 4 + 0x3fffff) & ~(size_t)0x1fffff; char *pool = mmap(NULL, len * 4, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); pool = (char *)(((u64)pool + 0x1fffff) & ~0x1fffffull);
  for(int i = 0; i < n; i++) { pic[i] = (u32 *)(pool + len * (size_t)i); p[i].data = (u64)pic[i]; if(IS('D')) p[i].meta = 0x1000; }
  attr5_t at = {.tiling = IS('L'), .width = (u32)w, .height = (u32)h, .format = hdr ? 0x8100000000000000ull : 0x8000000000000000ull}; int64_t opt = 0;
  badargs += ((int (*)(int, int, int, const pic5_t *, int, const attr5_t *, int, void *))((volatile u64 *)got)[6])(HANDLE, 0, 0, p, n, &at, 7, IS('X') ? &opt : NULL) != 0;
  if(got[4]) badargs += ((int (*)(int, int))((volatile u64 *)got)[4])(HANDLE, 1) != 0;
  pthread_create(&th, NULL, tv, NULL); truth.width = w; free(want_pic); want_pic = malloc((size_t)w * (size_t)h * 4); static u32 mem[3][4096]; size_t cap = IS('F') ? 200 : 4096; double next = secs(); int odd_cur = 0, frames = 0, orig = 0, changed = 0;
  for(u32 k = 1;; k++) {
    int i = (int)(k % (u32)n); next += IS('S') ? 1 / 59.94 : 2 / 59.94;
    /* as the chip does it: only into a picture that is not shown any more */
    for(;;) { pthread_mutex_lock(&lock); int busy = cur == i; for(unsigned q = qr; q != qw; q++) busy |= queue[q % 64] == i; pthread_mutex_unlock(&lock); if(!busy) break; usleep(300); }
    truth.n = k; if(lists < quick) draw(pic[i], w, h, (float)k, truth.vx, truth.vy, 1, hdr);
    dcb_t d = {mem[k % 3], mem[k % 3] + 4096, mem[k % 3], mem[k % 3] + 4096, NULL, NULL, 0}; if(cap < 4096) d.top = d.down = d.bottom + cap; *d.up++ = 0xc0021000; *d.up++ = 0; *d.up++ = 0; *d.up++ = 0;
    u64 fl = IS('Q') ? 0 : ((volatile u64 *)got)[5]; int64_t arg = 0x500000000ll + k;
    if(fl) { u32 *ret = ((u32 *(*)(dcb_t *, u32, int, u32, int64_t))fl)(&d, HANDLE, i, 1, arg); badargs += ret != d.up - 24; int dis = chip(d.bottom, d.up); changed += dis != 0; if(!dis) { orig++; badargs += d.up - d.bottom != 28; } }
    u64 st[16]; badargs += ((int (*)(int, u64 *))((volatile u64 *)got)[7])(HANDLE, st); if((int)st[7] >= n) odd_cur++;
    if(IS('J')) { double from = secs(); for(;;) { ((int (*)(int, u64 *))((volatile u64 *)got)[7])(HANDLE, st); if(((int)st[7] == i && (int64_t)st[3] == arg) || secs() - from > .2) break; usleep(300); } usleep(24000); next = secs(); }
    if(++frames % 8 == 0) {
      struct timeval none = {0, 0}; fd_set r; FD_ZERO(&r); FD_SET(0, &r);
      if(select(1, &r, NULL, NULL, &none) > 0) {
        char ch; if(read(0, &ch, 1) != 1) break;
        if(ch == 'r') badargs += ((int (*)(int, int))((volatile u64 *)got)[4])(HANDLE, 1) != 0;
        if(ch == 'g') { at.width = 1280; badargs += ((int (*)(int, int, int, const pic5_t *, int, const attr5_t *, int, void *))((volatile u64 *)got)[6])(HANDLE, 0, 0, p, n, &at, 7, NULL) != 0; at.width = (u32)w; }
        if(ch == 'p') {
          /* what the TV showed: ours by turns, each right before the picture of the game it leads to, with the word of the one before */
          int made = 0, order = 0, twice = 0, last14 = 0, g = 0; pthread_mutex_lock(&lock);
          for(int q = 1; q < nshown; q++) {
            if(shown[q] >= 14) { made++; order += shown[q - 1] >= 14 || shown_arg[q] != shown_arg[q - 1] || (q + 1 < nshown && (shown[q + 1] >= 14 || shown_arg[q + 1] != shown_arg[q] + 1)); twice += shown[q] == last14; last14 = shown[q]; }
            else { int b = shown[q - 1] >= 14 ? q - 2 : q - 1; if(b >= 0) g += shown_arg[q] != shown_arg[b] + 1; }
          }
          pthread_mutex_unlock(&lock);
          printf("{\"made\":%d,\"order\":%d,\"twice\":%d,\"lost\":%d,\"wrong\":%d,\"badargs\":%d,\"odd_cur\":%d,\"lists\":%d,\"untouched\":%d,\"runs\":%d,\"db\":%.1f,\"mix\":%.1f,\"allocs\":%d,\"maps\":%d,\"unmaps\":%d,\"releases\":%d,\"ours\":%d,\"unregs\":%d,\"imports\":%d,\"queue\":%d,\"torn\":%d,\"rate\":%d,\"words\":%d,\"level\":%d,\"first\":\"%s\"}\n", made, order, twice, g, wrong, badargs, odd_cur, changed, orig, runs, best_db, mix_db, allocs, maps, unmaps, releases, ours, unregs,
            got[5] == (IS('P') ? 0 : (u64)&SetFlip) && got[6] == (u64)&Reg && got[7] == (u64)&FlipStat, (int)(qw - qr), torn, rate, words, level_now, first); fflush(stdout);
        }
      }
    }
    double left = next - secs(); if(left > 0) usleep((unsigned)(left * 1e6)); else next = secs();
  }
  unlink(path); return 0;
}
