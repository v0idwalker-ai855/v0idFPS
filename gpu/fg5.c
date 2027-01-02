/* SPDX-License-Identifier: GPL-3.0-or-later
 * fg5_core.h for the graphics chip of the PS5 (gfx1013, 64 threads at a time).
 * build.py makes the functions with the name main_ into programs; with HOST the
 * test runs the same lines on the processor.
 * Big pictures are looked through at half or a quarter of their size (half5), every
 * way found counts that much more then: less work, and things may move as far. */
#ifdef HOST
#define GLOBAL
#define CONST
typedef struct { float x, y, z; } rgb_t; typedef struct { unsigned w[8]; } v8i;
rgb_t host_load(const v8i *t, int x, int y); void host_store(const v8i *t, int x, int y, rgb_t c);
#define FN static inline
#define RCP(v) (1 / (v))
FN rgb_t pix(v8i t, int x, int y) { return host_load(&t, x, y); }
FN void set(v8i t, int x, int y, rgb_t c) { host_store(&t, x, y, c); }
#else
#define GLOBAL __attribute__((address_space(1)))
#define CONST __attribute__((address_space(4)))
typedef struct { float x, y, z; } rgb_t;
typedef float v4f __attribute__((ext_vector_type(4))); typedef int v8i __attribute__((ext_vector_type(8)));
#define FN static __attribute__((always_inline))
#define RCP(v) __builtin_amdgcn_rcpf(v)      /* exact enough, and one step instead of ten */
v4f img_load(int m, int x, int y, v8i t, int a, int b) __asm__("llvm.amdgcn.image.load.2d.v4f32.i32");
void img_store(v4f c, int m, int x, int y, v8i t, int a, int b) __asm__("llvm.amdgcn.image.store.2d.v4f32.i32");
FN rgb_t pix(v8i t, int x, int y) { v4f c = img_load(7, x, y, t, 0, 0); rgb_t r = {c.x, c.y, c.z}; return r; }
FN void set(v8i t, int x, int y, rgb_t c) { img_store((v4f){c.x, c.y, c.z, 1}, 15, x, y, t, 0, 0); }
#endif
/* as blob5.c writes it, 32 words: the pictures, room for small pictures and ways, size, cells, halved */
typedef struct { v8i old, new_, out; unsigned long long mem; int w, h, cw, ch, half, zero; } table_t;
typedef GLOBAL int *room_t;
/* all that fg_core.h sees by name. row: cells in a row, n: cells, sp: the picture is halved, px, py: the size of the picture itself */
typedef struct { v8i t0, t1; room_t mem; int w, h, cw, ch, from, row, n, sp, px, py; } all_t;
#define ARGS const all_t c_ __attribute__((unused))
#define PASS c_
#define W c_.w
#define H c_.h
#define CW c_.cw
#define CH c_.ch
#define REACH 6
/* both pictures made smaller, packed into a word a pixel, behind the ways: small enough to stay in the chip's fast memory while the ways are looked for */
#define TINY (4 * c_.n + 16)
FN rgb_t tiny(GLOBAL int *m, int at) { unsigned v = (unsigned)m[at]; rgb_t r = {(float)(v & 2047) * (1 / 2047.f), (float)(v >> 11 & 2047) * (1 / 2047.f), (float)(v >> 22) * (1 / 1023.f)}; return r; }
#define PIX(p, x, y) tiny(c_.mem, TINY + ((p) ? c_.w * c_.h : 0) + (y) * c_.w + (x))
#define SMALLER c_.sp
#define SMALL(p, x, y) ((GLOBAL float *)c_.mem)[((p) ? c_.n : 0) + (y) * c_.row + (x)]
/* a way in one word, 15 bits across, and the 16th: something in this cell stands still */
FN int pack(int x, int y) { return (int)(((unsigned)x & 0x7fff) | (unsigned)y << 16); }
#define UNPACK FN way_t cell(ARGS, int a, int b) { int v = c_.mem[(2 + c_.from) * c_.n + b * c_.row + a]; way_t w = {(int)((unsigned)v << 17) >> 17, v >> 16}; return w; }
/* always at full size */
#define LOOK(p, x, y) pix((p) ? c_.t1 : c_.t0, x, y)
#define FW c_.px
#define FH c_.py
#define SIDE (3 + c_.sp)
#define CELL(a, b) cell(c_, a, b)
#define STAYS(a, b) (c_.mem[(2 + c_.from) * c_.n + (b) * c_.row + (a)] >> 15 & 1)
#ifdef HOST
#define LOOP
#else
#define LOOP _Pragma("clang loop unroll(disable)")
#endif
#include "fg5_core.h"
#define MAIN(n) void main_##n(unsigned long long tab, int arg, int gx, int gy, int tx, int ty)
#define OPEN const CONST table_t *t = (const CONST table_t *)tab; int x = gx * 8 + tx, y = gy * 8 + ty; \
  all_t c_ = {t->old, t->new_, (room_t)t->mem, t->w >> t->half, t->h >> t->half, t->cw, t->ch, arg >> 8, t->cw, t->cw * t->ch, t->half, t->w, t->h}
#define CELLS OPEN; if(x >= CW || y >= CH) return
#define AT(k) c_.mem[(k) * c_.n + y * c_.row + x]
FN int word(rgb_t c) { int r = (int)(c.x * 2047.f + .5f), g = (int)(c.y * 2047.f + .5f), b = (int)(c.z * 1023.f + .5f); return (int)((unsigned)clampi(r, 2047) | (unsigned)clampi(g, 2047) << 11 | (unsigned)clampi(b, 1023) << 22); }
/* four of the pixels behind each smaller one */
FN rgb_t fewer(v8i t, int x, int y, int sp, int w, int h) {
  rgb_t s = {0, 0, 0}; int d = 1 << sp >> 1;
  for(int k = 0; k < 4; k++) { rgb_t c = pix(t, clampi((x << sp) + (d >> 1) + (k & 1) * d, w - 1), clampi((y << sp) + (d >> 1) + (k >> 1) * d, h - 1)); s.x += c.x * .25f; s.y += c.y * .25f; s.z += c.z * .25f; }
  return s;
}
MAIN(tiny) { OPEN; (void)arg; if(x >= W || y >= H) return; int at = TINY + y * W + x; c_.mem[at] = word(fewer(t->old, x, y, c_.sp, FW, FH)); c_.mem[at + W * H] = word(fewer(t->new_, x, y, c_.sp, FW, FH)); }
MAIN(shrink) { CELLS; (void)arg; ((GLOBAL float *)c_.mem)[y * c_.row + x] = shrink(PASS, 0, x, y); ((GLOBAL float *)c_.mem)[c_.n + y * c_.row + x] = shrink(PASS, 1, x, y); }
MAIN(search) { CELLS; way_t w = search(PASS, x, y); AT(2) = pack(w.x << c_.sp, w.y << c_.sp); }          /* from here on in pixels of the picture itself */
MAIN(cut) { OPEN; if(x | y) return; c_.mem[4 * c_.n] = another(PASS); }
MAIN(exact) { CELLS; way_t w = exact(PASS, x, y, CELL(x, y), arg & 255); AT(3 - c_.from) = pack(w.x, w.y) | still(PASS, x, y) << 15; }
MAIN(calm) { CELLS; way_t w = calm(PASS, x, y, arg & 255); AT(3 - c_.from) = pack(w.x, w.y); }
MAIN(quad) {
  OPEN; x *= 2; y *= 2; if(x >= FW || y >= FH) return; rgb_t c[4];
  if(c_.mem[4 * c_.n]) for(int k = 0; k < 4; k++) c[k] = pix(t->new_, clampi(x + (k & 1), FW - 1), clampi(y + (k >> 1), FH - 1)); else between4(PASS, x, y, arg & 1, arg >> 1 & 1, c);
  for(int k = 0; k < 4; k++) { int i = x + (k & 1), j = y + (k >> 1); if(i < FW && j < FH) set(t->out, i, j, c[k]); }
}
