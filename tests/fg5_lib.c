/* SPDX-License-Identifier: GPL-3.0-or-later
 * The programs of gpu/fg5.c for the processor, to be called from fg5_chip.py. Pictures are three floats a pixel. */
#define HOST
#include "../gpu/fg5.c"
#undef W
#undef H
static struct { float *p; int w, h, steps; } pic_[3]; int outside;
rgb_t host_load(const v8i *t, int x, int y) { int k = (int)t->w[0]; if(x < 0 || y < 0 || x >= pic_[k].w || y >= pic_[k].h) { outside++; return (rgb_t){0, 0, 0}; } float *f = pic_[k].p + ((long)y * pic_[k].w + x) * 3; return (rgb_t){f[0], f[1], f[2]}; }
static float step(float v, int s) { v = v < 0 ? 0 : v > 1 ? 1 : v; return (float)(int)(v * (float)s + .5f) / (float)s; }
void host_store(const v8i *t, int x, int y, rgb_t c) { int k = (int)t->w[0], s = pic_[k].steps; if(k != 2 || x < 0 || y < 0 || x >= pic_[k].w || y >= pic_[k].h) { outside++; return; } float *f = pic_[k].p + ((long)y * pic_[k].w + x) * 3; f[0] = step(c.x, s); f[1] = step(c.y, s); f[2] = step(c.z, s); }
typedef void prog_t(unsigned long long, int, int, int, int, int);
void run(int k, float *old, float *new_, float *out, void *mem, int w, int h, int cw, int ch, int half, int zero, int steps, int arg, int x0, int y0, int x1, int y1) {
  static prog_t *const prog[] = {PROGS}; table_t t = {{{0}}, {{1}}, {{2}}, (unsigned long long)mem, w, h, cw, ch, half, zero}; float *p[] = {old, new_, out};
  for(int i = 0; i < 3; i++) { pic_[i].p = p[i]; pic_[i].w = w; pic_[i].h = h; pic_[i].steps = steps; }
#pragma omp parallel for schedule(dynamic)
  for(int j = y0; j < y1; j++) for(int i = x0; i < x1; i++) for(int y = 0; y < 8; y++) for(int x = 0; x < 8; x++) prog[k]((unsigned long long)&t, arg, i, j, x, y);
}
