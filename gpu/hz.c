/* SPDX-License-Identifier: GPL-3.0-or-later
 * In place of five functions of the video output, in games whose owner wants
 * 120 Hz. Many games open their output and then choose how it runs, which takes
 * back what was asked for before. So 120 is asked for in place of their own
 * choice, and that is made if the system says no. The third chance is right
 * before the pictures are named. All answers are written down, so that one start
 * of a game tells why there are no 120 Hz.
 * That it is mode 15, and these moments, are from ps5-force-120hz by dsancalm
 * and ps-patch-system by illusionyy (Apache-2.0); no code of theirs is in here.
 * The odd numbers are changed for the real addresses when this is copied. */
#include "hz.h"
__asm__(".section .text.entry,\"ax\",@progbits\n jmp rate\n .p2align 4\n jmp open_\n .p2align 4\n jmp conf\n .p2align 4\n jmp reg\n .p2align 4\n jmp reg2\n .previous\n");
#define ADDRESS(v, n) __asm__("movabs $" n ", %0" : "=r"(v))
#define HOOK __attribute__((used, visibility("hidden")))
static inline volatile hz_t *notes(void) { volatile hz_t *r; ADDRESS(r, "0x1122334455667700"); return r; }

static __attribute__((noinline)) int configure(int h, uint64_t mode, const void *a, const void *b, uint64_t c) {
  int (*f)(int, uint64_t, const void *, const void *, uint64_t); ADDRESS(f, "0x1122334455667701");
  int r = f(h, mode, a, b, c); notes()->now = mode == HZ_MODE && r >= 0; return r;
}
static __attribute__((noinline)) int ask(uint64_t f, int h, uint64_t *to) {      /* one of the functions that fill in something, with more room than any needs */
  _Pragma("clang loop unroll(disable)") for(int i = 0; i < 64; i++) ((volatile uint64_t *)to)[i] = 0;
  return f ? ((int (*)(int, void *))f)(h, to) : -1;
}
static __attribute__((noinline)) void beat(int h, int k) {
  volatile hz_t *r = notes(); uint64_t f, v[64]; ADDRESS(f, "0x1122334455667702");
  if(!ask(f, h, v)) { r->beat[k][0] = v[0]; r->beat[k][1] = v[1]; }
}
/* 1 = to be gone on with */
static __attribute__((noinline)) int met(int h) {
  volatile hz_t *r = notes(); int (*f)(int, uint64_t, const void *, const void *, uint64_t); ADDRESS(f, "0x1122334455667703");
  if(!r->want) return 0;
  if(!r->opens && !r->confs && !r->regs) {
    r->handle = h; beat(h, 0);
    _Pragma("clang loop unroll(disable)") for(int i = 0; i < 4; i++) r->can[i] = f(h, i ? 12 + (uint64_t)i : 1, 0, 0, 0);
  }
  return h == r->handle;
}

HOOK int rate(int h, int n) {
  int (*f)(int, int); ADDRESS(f, "0x1122334455667704");
  volatile hz_t *r = notes(); volatile int32_t *word = (volatile int32_t *)((uint64_t)r + sizeof(hz_t) + HZ_GAP); int as = r->as;
  word[0] = h; word[1] = n; word[2] = 1;                /* as the code of watch.c does it */
  if(as != AS_TWICE) return f(h, as == AS_OWN ? n : as);
  int e = f(h, 2 * n + 1); return e ? f(h, 2) : e;      /* the system may know no more than 2 */
}
HOOK int open_(int user, int bus, int index, const void *p) {
  int (*f)(int, int, int, const void *); ADDRESS(f, "0x1122334455667705");
  volatile hz_t *r = notes(); int h = f(user, bus, index, p);
  if(h >= 0 && !bus) r->handle = h;                     /* some close it and open it again: the latest is the one */
  if(h < 0 || bus || !met(h)) return h;                 /* only the one that goes to the TV */
  if(r->can[3] > 0) r->at_open = configure(h, HZ_MODE, 0, 0, 0);
  r->opens++;                                           /* last: the host looks at any moment, and looks again when this has changed */
  return h;
}
HOOK int conf(int h, uint64_t mode, const void *a, const void *b, uint64_t c) {
  volatile hz_t *r = notes(); int e;
  if(!met(h)) return configure(h, mode, a, b, c);
  r->mode = mode; r->extra = a || b || c;
  e = r->at_conf = configure(h, HZ_MODE, a, b, c);
  if(e < 0 && mode != HZ_MODE) { e = configure(h, mode, a, b, c); r->own = e; }
  r->confs++; return e;
}
static __attribute__((noinline)) void before(int h, int kind, uint64_t size, uint64_t format) {
  volatile hz_t *r = notes(); if(!met(h) || r->regs++) return;
  r->kind = (uint32_t)kind; r->w = (uint32_t)size; r->h = (uint32_t)(size >> 32); r->format = format;
  if(!r->now && !r->extra && r->can[3] > 0) r->at_reg = configure(h, HZ_MODE, 0, 0, 0);        /* a refusal leaves everything as it was */
}
static __attribute__((noinline)) int after(int h, int e) {
  volatile hz_t *r = notes(); uint64_t f, g, v[64]; ADDRESS(f, "0x1122334455667706"); ADDRESS(g, "0x1122334455667707");
  if(!r->want || h != r->handle) return e;
  beat(h, 1);
  if(r->regs != 1) return e;
  if(!ask(f, h, v)) _Pragma("clang loop unroll(disable)") for(int i = 0; i < 8; i++) r->res[i] = ((volatile uint32_t *)v)[i];
  if(!ask(g, h, v)) _Pragma("clang loop unroll(disable)") for(int i = 0; i < 12; i++) r->out[i] = ((volatile uint32_t *)v)[i];
  return e;
}
HOOK int reg(int h, int start, const void *a, int num, const uint32_t *at) {
  int (*f)(int, int, const void *, int, const void *); ADDRESS(f, "0x1122334455667708");
  before(h, 1, at ? at[3] | (uint64_t)at[4] << 32 : 0, at ? at[0] : 0);
  return after(h, f(h, start, a, num, at));
}
HOOK int reg2(int h, int set, int start, const void *p, int num, const uint32_t *at, int category, void *option) {
  int (*f)(int, int, int, const void *, int, const void *, int, void *); ADDRESS(f, "0x1122334455667709");
  before(h, 2, at ? at[3] | (uint64_t)at[4] << 32 : 0, at ? *(const uint64_t *)(at + 8) : 0);
  return after(h, f(h, set, start, p, num, at, category, option));
}
