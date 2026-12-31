/* SPDX-License-Identifier: GPL-3.0-or-later
 * fg5_core.h for the graphics chip of the PS5 (gfx1013, 64 threads at a time).
 * build.py makes the functions with the name main_ into programs; with HOST the
 * test runs the same lines on the processor.
 * Pictures wider than 2560 are looked through at half their size, every way
 * found counts twice then: a quarter of the work, and things may move as far. */
#ifdef HOST
#define GLOBAL
#define CONST
typedef struct { float x, y, z; } rgb_t; typedef struct { unsigned w[8]; } v8i;
rgb_t host_load(const v8i *t, int x, int y); void host_store(const v8i *t, int x, int y, rgb_t c);
#define FN static inline
FN rgb_t pix(v8i t, int x, int y) { return host_load(&t, x, y); }
FN void set(v8i t, int x, int y, rgb_t c) { host_store(&t, x, y, c); }
#else
#define GLOBAL __attribute__((address_space(1)))
#define CONST __attribute__((address_space(4)))
typedef struct { float x, y, z; } rgb_t;
typedef float v4f __attribute__((ext_vector_type(4))); typedef int v8i __attribute__((ext_vector_type(8)));
#define FN static __attribute__((always_inline))
v4f img_load(int m, int x, int y, v8i t, int a, int b) __asm__("llvm.amdgcn.image.load.2d.v4f32.i32");
void img_store(v4f c, int m, int x, int y, v8i t, int a, int b) __asm__("llvm.amdgcn.image.store.2d.v4f32.i32");
FN rgb_t pix(v8i t, int x, int y) { v4f c = img_load(7, x, y, t, 0, 0); rgb_t r = {c.x, c.y, c.z}; return r; }
FN void set(v8i t, int x, int y, rgb_t c) { img_store((v4f){c.x, c.y, c.z, 1}, 15, x, y, t, 0, 0); }
#endif
/* as blob5.c writes it, 32 words: the pictures, room for small pictures and ways, size, cells, halved */
typedef struct { v8i old, new_, out; unsigned long long mem; int w, h, cw, ch, half, zero; } table_t;
typedef GLOBAL int *room_t;
/* all that fg_core.h sees by name. row: cells in a row, n: cells, sp: the picture is halved, sw: the ways are; px, py: the pixel asked for */
typedef struct { v8i t0, t1; room_t mem; int w, h, cw, ch, from, row, n, sp, sw, px, py; } all_t;
#define ARGS const all_t c_ __attribute__((unused))
#define PASS c_
#define W c_.w
#define H c_.h
#define CW c_.cw
#define CH c_.ch
#define REACH 4
#define PIX(p, x, y) pix((p) ? c_.t1 : c_.t0, (x) << c_.sp, (y) << c_.sp)
#define SMALL(p, x, y) ((GLOBAL float *)c_.mem)[((p) ? c_.n : 0) + (y) * c_.row + (x)]
#define WAY(a, b) way(c_, a, b)
FN int pack(int x, int y) { return (int)(((unsigned)x & 0xffff) | (unsigned)y << 16); }
/* the cell (a, b) of those around the pixel; halved, cells are 16 wide */
#define UNPACK FN way_t way(ARGS, int a, int b) { \
  if(c_.sw) { int hi = c_.n / c_.row - 1; a += ((c_.px - 8) >> 4) - ((c_.px - 4) >> 3); b += ((c_.py - 8) >> 4) - ((c_.py - 4) >> 3); a = a < 0 ? 0 : a > c_.row - 1 ? c_.row - 1 : a; b = b < 0 ? 0 : b > hi ? hi : b; } \
  int v = c_.mem[(2 + c_.from) * c_.n + b * c_.row + a]; way_t w = {(int)(short)v * (1 << c_.sw), (v >> 16) * (1 << c_.sw)}; return w; } \
  FN way_t cell(ARGS, int a, int b) { int v = c_.mem[(2 + c_.from) * c_.n + b * c_.row + a]; way_t w = {(int)(short)v, v >> 16}; return w; }
/* for the lighter way: always at full size */
#define LOOK(p, x, y) pix((p) ? c_.t1 : c_.t0, x, y)
#define FW c_.px
#define FH c_.py
#define SIDE (3 + c_.sp)
#define CELL(a, b) cell(c_, a, b)
#ifdef HOST
#define LOOP
#else
#define LOOP _Pragma("clang loop unroll(disable)")
#endif
#include "fg5_core.h"
#define MAIN(n) void main_##n(unsigned long long tab, int arg, int gx, int gy, int tx, int ty)
#define OPEN const CONST table_t *t = (const CONST table_t *)tab; int x = gx * 8 + tx, y = gy * 8 + ty; \
  all_t c_ = {t->old, t->new_, (room_t)t->mem, t->w >> t->half, t->h >> t->half, t->cw, t->ch, arg >> 8, t->cw, t->cw * t->ch, t->half, 0, x, y}
#define CELLS OPEN; if(x >= CW || y >= CH) return
#define AT(k) c_.mem[(k) * c_.n + y * c_.row + x]
MAIN(shrink) { CELLS; (void)arg; ((GLOBAL float *)c_.mem)[y * c_.row + x] = shrink(PASS, 0, x, y); ((GLOBAL float *)c_.mem)[c_.n + y * c_.row + x] = shrink(PASS, 1, x, y); }
MAIN(search) { CELLS; way_t w = search(PASS, x, y); AT(2) = pack(w.x, w.y); }
MAIN(agree) { CELLS; way_t w = agree(PASS, x, y, arg & 255); AT(3 - c_.from) = pack(w.x, w.y); }
MAIN(cut) { OPEN; if(x | y) return; c_.mem[4 * c_.n] = another(PASS); }
MAIN(between) { OPEN; c_.sw = c_.sp; c_.sp = 0; W = t->w; H = t->h; CW <<= c_.sw; CH <<= c_.sw; if(x >= W || y >= H) return; rgb_t c = c_.mem[4 * c_.n] ? pix(t->new_, x, y) : between(PASS, x, y); set(t->out, x, y, c); }
/* the lighter way. FW, FH: what is the pixel asked for above is the size of the picture here */
#define FULL c_.px = t->w; c_.py = t->h
MAIN(exact) { CELLS; FULL; way_t w = CELL(x, y); w.x *= 1 << c_.sp; w.y *= 1 << c_.sp; w = exact(PASS, x, y, w, 1 << c_.sp >> 1); AT(3 - c_.from) = pack(w.x, w.y); }
MAIN(quad) {
  OPEN; FULL; x *= 2; y *= 2; if(x >= FW || y >= FH) return; rgb_t c[4];
  if(c_.mem[4 * c_.n]) for(int k = 0; k < 4; k++) c[k] = pix(t->new_, clampi(x + (k & 1), FW - 1), clampi(y + (k >> 1), FH - 1)); else between4(PASS, x, y, arg & 1, c);
  for(int k = 0; k < 4; k++) { int i = x + (k & 1), j = y + (k >> 1); if(i < FW && j < FH) set(t->out, i, j, c[k]); }
}
