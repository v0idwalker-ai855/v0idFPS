/* SPDX-License-Identifier: GPL-3.0-or-later
 * fg_core.h for the graphics chip of the PS4 (GCN, gfx7). build.py makes the
 * functions with the name main_ into programs. */
typedef struct { float x, y, z; } rgb_t;
typedef float v4f __attribute__((ext_vector_type(4))); typedef int v4i __attribute__((ext_vector_type(4))); typedef int v3i __attribute__((ext_vector_type(3))); typedef int v8i __attribute__((ext_vector_type(8)));
#define FN static __attribute__((always_inline))
v4f img_smooth(int m, float x, float y, v8i t, v4i s, _Bool u, int a, int b) __asm__("llvm.amdgcn.image.sample.lz.2d.v4f32.f32");
void img_store(v4f c, int m, int x, int y, v8i t, int a, int b) __asm__("llvm.amdgcn.image.store.2d.v4f32.i32");
int buf_1(v4i r, int off, int s, int f) __asm__("llvm.amdgcn.raw.buffer.load.i32");
v3i buf_3(v4i r, int off, int s, int f) __asm__("llvm.amdgcn.raw.buffer.load.v3i32");
v4i buf_4(v4i r, int off, int s, int f) __asm__("llvm.amdgcn.raw.buffer.load.v4i32");
int buf_all(v4i r, int off, int f) __asm__("llvm.amdgcn.s.buffer.load.i32");                       /* the same for all 64 */
void put_1(int v, v4i r, int off, int s, int f) __asm__("llvm.amdgcn.raw.buffer.store.i32");
void put_2(short v, v4i r, int off, int s, int f) __asm__("llvm.amdgcn.raw.buffer.store.i16");
int put_max(int v, v4i r, int off, int s, int f) __asm__("llvm.amdgcn.raw.buffer.atomic.umax.i32");
float root(float v) __asm__("llvm.amdgcn.sqrt.f32");
int times(int a, int b) __asm__("llvm.amdgcn.mul.i24.i32");                              /* full speed, unlike a whole product */
float part(float v) __asm__("llvm.amdgcn.rcp.f32");
float med(float a, float b, float c) __asm__("llvm.amdgcn.fmed3.f32");
typedef struct { v8i old, new_, out; v4i mem; int w, h, cw, ch; } table_t;                        /* as blob.c writes it: 32 words */
typedef const __attribute__((address_space(4))) table_t *tab_t;
#define ARGS v8i t0, v8i t1, v4i mem, int BW, int BH, int W, int H
#define PASS t0, t1, mem, BW, BH, W, H
/* how to read between pixels (S#): in pixels, edges go on, the four around it, no smaller pictures */
#define SMOOTH (v4i){2 | 2 << 3 | 2 << 6 | 1 << 15, 0, 1 << 20 | 1 << 22, 0}
#define TEX(w, x, y) tex((w) ? t1 : t0, x, y)
#define GET(i) (unsigned)buf_1(mem, (i) * 4, 0, 0)
#define GETS(i) (unsigned)buf_all(mem, (i) * 4, 0)
#define PUT(i, v) put_1((int)(v), mem, (i) * 4, 0, 0)
#define PUT2(i, v) put_2((short)(v), mem, (i) * 2, 0, 0)
#define TOP(i, v) put_max((int)(v), mem, (i) * 4, 0, 0)
#define SAD __builtin_amdgcn_sad_u8
#define ALIGN __builtin_amdgcn_alignbyte
#define ROOT root
#define BITS16 __builtin_popcount
#define NUM(u) __builtin_bit_cast(float, (unsigned)(u))
#define BITS(f) __builtin_bit_cast(unsigned, (float)(f))
#define TIMES times
#define PART part
#define MIDDLE med
#define SMALL _Pragma("clang loop unroll(disable)")
typedef struct { unsigned a, b, c; } tri_t; typedef struct { unsigned a, b, c, d; } four_t;
FN rgb_t tex(v8i t, float x, float y) { v4f c = img_smooth(7, x, y, t, SMOOTH, 0, 0, 0); rgb_t r = {c.x, c.y, c.z}; return r; }
FN tri_t tri(v4i mem, int i) { v3i v = buf_3(mem, i * 4, 0, 0); tri_t t = {(unsigned)v.x, (unsigned)v.y, (unsigned)v.z}; return t; }
FN four_t four(v4i mem, int i) { v4i v = buf_4(mem, i * 4, 0, 0); four_t t = {(unsigned)v.x, (unsigned)v.y, (unsigned)v.z, (unsigned)v.w}; return t; }
#define GET3(i) tri(mem, i)
#define GET4(i) four(mem, i)
#include "fg_core.h"
#define OPEN tab_t t = (tab_t)tab; v8i t0 = t->old, t1 = t->new_; v4i mem = t->mem; int BW = (t->w + 15) >> 4, BH = (t->h + 15) >> 4, W = t->w, H = t->h, x = gx * 8 + tx, y = gy * 8 + ty; (void)arg; (void)t0; (void)t1
#define PROG(n) void main_##n(unsigned long tab, int arg, int gx, int gy, int tx, int ty) { OPEN; if(x >= BW || y >= BH) return; n(PASS, x, y); }
PROG(shrink) PROG(coarse) PROG(own) PROG(world) PROG(closer)
void main_share(unsigned long tab, int arg, int gx, int gy, int tx, int ty) { OPEN; if(x >= BW || y >= BH) return; share(PASS, x, y, AT_B, AT_S); }
void main_sweep(unsigned long tab, int arg, int gx, int gy, int tx, int ty) { OPEN; (void)x; (void)y; sweep(PASS, gx * 64 + ty * 8 + tx); }
void main_camera(unsigned long tab, int arg, int gx, int gy, int tx, int ty) { OPEN; (void)x; (void)y; guess(PASS, ty * 8 + tx); }
void main_apart(unsigned long tab, int arg, int gx, int gy, int tx, int ty) { OPEN; if(x >= BW * 2 || y >= BH * 2) return; apart(PASS, x, y); }
void main_cut(unsigned long tab, int arg, int gx, int gy, int tx, int ty) { OPEN; if(x | y) return; PUT(AT_CUT, another(PASS)); }
void main_between(unsigned long tab, int arg, int gx, int gy, int tx, int ty) {
  OPEN; if(x >= W || y >= H) return;
  rgb_t c = GETS(AT_CUT) ? tex(t1, (float)x + .5f, (float)y + .5f) : between(PASS, x, y, gx, gy); img_store((v4f){c.x, c.y, c.z, 1}, 15, x, y, t->out, 0, 0);
}
