/* SPDX-License-Identifier: GPL-3.0-or-later
 * The picture in between, on the processor, compared with the true one.
 *   fg VX VY [h|c]        one picture of a plain scene, a hard one (h) or a cut (c). Prints in dB how
 *                         close it is, how close just mixing the two is, and how close showing the old
 *                         one again is; the same for a bar that stands still; cut found; junk in %,
 *                         strictly and with a pixel of tolerance
 *   fg s NAME [VX VY]     eight pictures in a row: pan, turn, walk, dark, limb
 *   fg r OLD NEW TRUE|- [OUT]   real pictures, .ppm of W x H. More pairs may follow, in the order they came */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { float x, y, z; } rgb_t;
#ifndef W
#define W 960
#define H 540
#endif
#define FN static
#define ARGS int u_ __attribute__((unused))
#define PASS u_
static rgb_t pic[2][H][W], want[H][W], out[H][W], mix[H][W], last[H][W], lastw[H][W];
#ifndef OLD
#define BW ((W + 15) / 16)
#define BH ((H + 15) / 16)
#define WORDS ((BW * 23 + 2) * BH + 400)     /* as cells_of() in src/watch.c */
typedef struct { unsigned a, b, c; } tri_t; typedef struct { unsigned a, b, c, d; } four_t;
static unsigned mem[WORDS]; static int top;
static unsigned *word(int i) { if(i < 0 || i >= WORDS) { printf("outside: %d\n", i); exit(1); } if(i > top) top = i; return mem + i; }
#define GET(i) (*word(i))
#define GETS(i) (*word(i))
static tri_t GET3(int i) { tri_t t = {*word(i), mem[i + 1], *word(i + 2)}; return t; }
static four_t GET4(int i) { four_t t = {*word(i), mem[i + 1], mem[i + 2], *word(i + 3)}; return t; }
#define PUT(i, v) (*word(i) = (v))
#define PUT2(i, v) (((unsigned short *)mem)[(word((i) / 2), (i))] = (unsigned short)(v))
static void TOP(int i, unsigned v) { unsigned *w = word(i); if(v > *w) *w = v; }
#define ROOT sqrtf
#define BITS16 __builtin_popcount
#define NUM(u) (((union { unsigned a; float b; }){u}).b)
#define BITS(f) (((union { float b; unsigned a; }){f}).a)
#define TIMES(a, b) ((a) * (b))
#define PART(v) (1 / (v))
#define SMALL
static float MIDDLE(float a, float b, float c) { float lo = fminf(a, b), hi = fmaxf(a, b); return fmaxf(lo, fminf(hi, c)); }
static inline unsigned SAD(unsigned a, unsigned b, unsigned s) { for(int i = 0; i < 32; i += 8) s += (unsigned)abs((int)(a >> i & 255) - (int)(b >> i & 255)); return s; }
static inline unsigned ALIGN(unsigned hi, unsigned lo, unsigned s) { return (unsigned)(((unsigned long)hi << 32 | lo) >> ((s & 3) * 8)); }
static inline rgb_t TEX(int w, float x, float y) {                     /* as the graphics chip does it: 8 bits between two pixels */
  int fx = (int)floorf((x - .5f) * 256 + .5f), fy = (int)floorf((y - .5f) * 256 + .5f), i = fx >> 8, j = fy >> 8; float u = (float)(fx & 255) / 256, v = (float)(fy & 255) / 256; if(i < -9999) i = -9999; if(j < -9999) j = -9999;
#define C(v, m) ((v) < 0 ? 0 : (v) >= (m) ? (m) - 1 : (v))
  rgb_t a = pic[w][C(j, H)][C(i, W)], b = pic[w][C(j, H)][C(i + 1, W)], c = pic[w][C(j + 1, H)][C(i, W)], d = pic[w][C(j + 1, H)][C(i + 1, W)];
#define L(q) ((a.q * (1 - u) + b.q * u) * (1 - v) + (c.q * (1 - u) + d.q * u) * v)
  rgb_t r = {L(x), L(y), L(z)}; return r;
}
#include "../gpu/fg_core.h"
#define BLOCKS for(int y = 0; y < BH; y++) for(int x = 0; x < BW; x++)
static int make(void) {
  BLOCKS shrink(0, x, y);
  for(int i = 0; i < 512; i++) sweep(0, i);
  BLOCKS coarse(0, x, y);
  BLOCKS own(0, x, y);
  BLOCKS world(0, x, y);
  for(int i = 0; i < 64; i++) guess(0, i);
  BLOCKS share(0, x, y, AT_B, AT_S);
  BLOCKS closer(0, x, y);
  for(int y = 0; y < BH * 2; y++) for(int x = 0; x < BW * 2; x++) apart(0, x, y);
  int cut = another(0);
  for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) out[y][x] = cut ? pic[1][y][x] : between(0, x, y, x >> 3, y >> 3);
  return cut;
}
#endif
#ifdef OLD
#define settled make
#else
static int settled(void) { make(); make(); return make(); }          /* how sure it is builds up over a few pictures */
#endif
static float grain(int x, int y) { unsigned n = (unsigned)x * 374761393u + (unsigned)y * 668265263u; n = (n ^ n >> 13) * 1274126177u; return (float)((n ^ n >> 16) & 65535) / 65535; }
static float soft(float x, float y) { int i = (int)floorf(x), j = (int)floorf(y); float a = x - (float)i, b = y - (float)j; a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b);
  return (grain(i, j) * (1 - a) + grain(i + 1, j) * a) * (1 - b) + (grain(i, j + 1) * (1 - a) + grain(i + 1, j + 1) * a) * b; }
static float tex(float x, float y, int s) { x += (float)s * 311; return .4f * soft(x / 71, y / 71) + .3f * soft(x / 23, y / 23) + .2f * soft(x / 9, y / 9) + .1f * soft(x / 3, y / 3); }
/* harder: stones that repeat, hard edges, fine detail, a camera that also comes closer, grain of its own in every picture */
static int hard;
static float stone(float x, float y, int s) { float r = floorf(y / 22), u = x + (((int)r & 1) ? 17.f : 0), a = u - 34 * floorf(u / 34), b = y - 22 * r; float k = a < 2.5f || b < 2.5f ? .12f : .35f + .3f * grain((int)floorf(u / 34), (int)r); return k + .25f * (soft(x / 1.7f + (float)s, y / 1.7f) - .5f) * (k > .2f); }        /* rough at every size, like a landscape */
static void draw(rgb_t p[H][W], float t, float vx, float vy) {
  for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) {
    float u = (float)x - vx * t, v = (float)y - vy * t; rgb_t c;
    if(hard) { float z = 1 - .02f * t, g = .03f * (grain(x + (int)(t * 7919), y + (int)(t * 104729)) - .5f); u = (u - W / 2) * z; v = (v - H / 2) * z; c = (rgb_t){stone(u, v, 0) + g, .9f * stone(u, v, 3) + g, .8f * stone(u, v, 6) + g}; } else c = (rgb_t){tex(u, v, 0), tex(u, v, 2), tex(u, v, 5)};
    float ox = 200 + 30 * t, oy = 180 - 14 * t; if(fabsf((float)x - ox) < 50 && fabsf((float)y - oy) < 60) { float k = tex((float)x - ox + 900, (float)y - oy, 9); c = (rgb_t){k, .2f * k, 1 - k}; }     /* somebody walks across */
    if(y > H - 40 && y < H - 16 && x > 40 && x < 240) c = x % 16 < 8 ? (rgb_t){1, 1, 1} : (rgb_t){.05f, .05f, .05f};                                                    /* a bar on top */
    p[y][x] = c; } }
/* the pictures in a row. mark: 1 = an arm or a pole, 2 = a line or a letter that stands still on top */
static char kind; static unsigned char mark[H][W];
static float bone(float x, float y, float ax, float ay, float bx, float by) { bx -= ax; by -= ay; x -= ax; y -= ay; float t = (x * bx + y * by) / (bx * bx + by * by); t = t < 0 ? 0 : t > 1 ? 1 : t; return hypotf(x - bx * t, y - by * t); }
static rgb_t look(float x, float y, float t, float vx, float vy, unsigned char *m) {
  float u = x - vx * t, v = y - vy * t, k, d; int dark = kind == 'd' || kind == 'l'; rgb_t c;
  if(kind == 't') { float a = .03f * t, z = powf(.985f, t), p = x - W / 2, q = y - H / 2; u = (p * cosf(a) - q * sinf(a)) * z + 300; v = (p * sinf(a) + q * cosf(a)) * z; }
  k = .6f * tex(u, v, 1) + .4f * stone(u, v, 2); c = (rgb_t){k, k * .9f, k * .75f};
  if(dark) { float l = 1 / (1 + (powf(u - 500, 2) + powf(v - 150, 2)) / 9000); k = .03f + k * .11f + l * k * .7f; c = (rgb_t){k, k * .85f, k * .7f}; }
  if(kind != 'd') { float q = x - vx * 1.5f * t; q -= 230 * floorf(q / 230); if(q > 100 && q < 105 && kind != 'l') c = (rgb_t){.08f, .07f, .06f}, *m = 1; }           /* poles, closer than the wall */
  if(kind == 'w' || dark) {                                                  /* somebody runs: the middle of the picture follows, arms and legs swing */
    float cx = W / 2 + 12 * sinf(t), cy = H / 2 + 5 * sinf(2.1f * t), s = .9f * sinf(1.1f * t + .4f); rgb_t cloth = dark ? (rgb_t){.05f, .06f, .065f} : (rgb_t){.2f, .25f, .3f}, skin = dark ? (rgb_t){.62f, .6f, .55f} : (rgb_t){.8f, .7f, .6f};
    float g = .7f + .6f * soft((x - cx) / 4, (y - cy) / 4); cloth.x *= g; cloth.y *= g; cloth.z *= g;
    for(int i = -1; i < 2; i += 2) { float kx = cx + 60 * sinf(s * (float)i), ky = cy + 60 + 60 * cosf(s); if((d = fminf(bone(x, y, cx, cy + 60, kx, ky), bone(x, y, kx, ky, kx - 25, ky + 55))) < 13) c = cloth; }
    if(bone(x, y, cx, cy - 50, cx, cy + 60) < 30 || hypotf(x - cx - 5, y - cy + 105) < 20) c = cloth;
    float ex = cx - 10 + 62 * sinf(s * 1.2f), ey = cy - 45 + 62 * cosf(s * 1.2f); if((d = fminf(bone(x, y, cx - 10, cy - 45, ex, ey), bone(x, y, ex, ey, ex + 40, ey + 25))) < 9) { g = .75f + .5f * soft((x - ex) / 5, (y - ey) / 5); c = (rgb_t){skin.x * g, skin.y * g, skin.z * g}; *m = 1; }
  }
  if(kind == 'l') for(int i = 0; i < 4; i++) {                       /* bright limbs, 20 wide, each at a speed of its own */
    float cx = 120 + 230 * (float)i + (15 + 8 * (float)i) * (i & 1 ? -t : t), cy = 330 + (float)i * 6 * t, a = .5f + .15f * t * (i & 1 ? 1 : -1); if(bone(x, y, cx, cy, cx + 70 * sinf(a), cy + 70 * cosf(a)) < 10) { k = .45f + .3f * soft((x - cx) / 6, (y - cy) / 6); c = (rgb_t){k, k * .9f, k * .85f}; *m = 1; } }
  return c;
}
static void scene(rgb_t p[H][W], float t, float vx, float vy, int no) {
  for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) {
    rgb_t c = {0, 0, 0}; unsigned char m = 0; for(int i = 0; i < 4; i++) { rgb_t s = look((float)x + .25f + .5f * (float)(i & 1), (float)y + .25f + .5f * (float)(i >> 1), t, vx, vy, &m); c.x += s.x / 4; c.y += s.y / 4; c.z += s.z / 4; }
    float g = (grain(x + no * 7919, y + no * 104729) - .5f) * .012f; c.x += g; c.y += g; c.z += g;
    /* on top: a frame and two lines one pixel thin, bars, letters, a shade that lets the world through */
    int q = x - (W - 200), hud = 0; if(q >= 0 && q < 150 && (y == 50 || y == 72)) hud = 1; if((x == 60 || x == 120) && y > 60 && y < 110) hud = 1; if((y == 60 || y == 110) && x >= 60 && x <= 120) hud = 1;
    if(q > 100 && q < 150 && ((y > 34 && y < 47) || (y > 56 && y < 69)) && grain(q / 2, y / 2 + 77) > .5f && (q % 12) < 9) hud = 1;
    if(hud) c = (rgb_t){.8f, .8f, .75f}, m = 2; else if(x > 60 && x < 120 && y > 60 && y < 110) c.x = c.x * .4f + .1f, c.y = c.y * .4f + .1f, c.z = c.z * .4f + .1f;
    if(y > 30 && y < 36 && x > 60 && x < 260) c = (rgb_t){.45f, .08f, .06f};
    float *f = (float *)&c; for(int i = 0; i < 3; i++) f[i] = floorf(fmaxf(0, fminf(1, f[i])) * 255 + .5f) / 255;
    p[y][x] = c; mark[y][x] = m; } }
static double db(rgb_t a[H][W], rgb_t b[H][W], int y0, int y1, int x0, int x1) { double s = 0; int n = 0; for(int y = y0; y < y1; y++) for(int x = x0; x < x1; x++, n++) { double q = a[y][x].x - b[y][x].x, r = a[y][x].y - b[y][x].y, z = a[y][x].z - b[y][x].z; s += (q * q + r * r + z * z) / 3; } return s ? 10 * log10(n / s) : 99; }
/* in %: pixels that look like neither of the two pictures nor the truth. These are what flickers */
static double junk(void) { int k = 0; for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) { float *o = (float *)&out[y][x], *a = (float *)&pic[0][y][x], *b = (float *)&pic[1][y][x], *w = (float *)&want[y][x], e = 0; for(int i = 0; i < 3; i++) { float lo = fminf(fminf(a[i], b[i]), w[i]), hi = fmaxf(fmaxf(a[i], b[i]), w[i]); e = fmaxf(e, fmaxf(lo - o[i], o[i] - hi)); } k += e > .08f; } return 100. * k / (W * H); }
/* the same, but a pixel to the side is fine: only what comes from somewhere else counts */
static double alien(void) { int k = 0; for(int y = 1; y < H - 1; y++) for(int x = 1; x < W - 1; x++) { float *o = (float *)&out[y][x], e = 0; for(int i = 0; i < 3; i++) { float lo = 9, hi = -9; for(int j = 0; j < 9; j++) { int u = x + j % 3 - 1, v = y + j / 3 - 1; float p = ((float *)&pic[0][v][u])[i], q = ((float *)&pic[1][v][u])[i], w = ((float *)&want[v][u])[i]; lo = fminf(lo, fminf(p, fminf(q, w))); hi = fmaxf(hi, fmaxf(p, fmaxf(q, w))); } e = fmaxf(e, fmaxf(lo - o[i], o[i] - hi)); } k += e > .08f; } return 100. * k / (W * H); }
static void mixing(void) { for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) mix[y][x] = (rgb_t){(pic[0][y][x].x + pic[1][y][x].x) / 2, (pic[0][y][x].y + pic[1][y][x].y) / 2, (pic[0][y][x].z + pic[1][y][x].z) / 2}; }
static void save(const char *n, rgb_t p[H][W]) { FILE *f = fopen(n, "wb"); if(!f) return; fprintf(f, "P6\n%d %d\n255\n", W, H); for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) { float *c = (float *)&p[y][x]; for(int k = 0; k < 3; k++) fputc((int)(fmaxf(0, fminf(1, c[k])) * 255 + .5f), f); } fclose(f); }
static int load(const char *n, rgb_t p[H][W]) { FILE *f = fopen(n, "rb"); int w, h, m; if(!f || fscanf(f, "P6 %d %d %d", &w, &h, &m) != 3 || w != W || h != H) { printf("%s: not %d x %d\n", n, W, H); return -1; } fgetc(f); for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) { float *c = (float *)&p[y][x]; for(int k = 0; k < 3; k++) c[k] = (float)fgetc(f) / 255; } fclose(f); return 0; }
int main(int n, char **v) {
  if(n > 2 && v[1][0] == 's') {
    kind = v[2][0]; float vx = n > 4 ? strtof(v[3], 0) : kind == 'l' ? -11.3f : 21.4f, vy = n > 4 ? strtof(v[4], 0) : 1.7f; double q[7] = {0}, lostf = 0; int cuts = 0; long marks = 0, seen = 0, lines = 0, gone = 0, moved = 0;
    scene(pic[1], 0, vx, vy, 0);
    for(int k = 0; k < 8; k++) {
      memcpy(pic[0], pic[1], sizeof(want)); scene(pic[1], (float)k + 1, vx, vy, k + 1); scene(want, (float)k + .5f, vx, vy, 100 + k); cuts += make(); mixing();
      q[0] += db(out, want, 0, H, 0, W) / 8; q[1] += db(mix, want, 0, H, 0, W) / 8; q[2] += db(pic[0], want, 0, H, 0, W) / 8; q[3] += junk() / 8; q[4] += alien() / 8;
      /* what is marked: is there as much of it in ours, and are the lines where they belong */
      long a = 0, b = 0; for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) { float w = want[y][x].y, o = out[y][x].y; if(mark[y][x] == 2) { lines++; gone += fabsf(w - o) > .15f; } else if(y > 120 && kind != 'p' && kind != 't' && kind != 'w') { a += w > .38f; b += o > .38f; } }
      marks += a; seen += b < a ? b : a;
      /* how much of the picture is wrong in another way than in the picture before: flicker */
      if(k) for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) { float e = (out[y][x].x + out[y][x].y + out[y][x].z - want[y][x].x - want[y][x].y - want[y][x].z) / 3, l = (last[y][x].x + last[y][x].y + last[y][x].z - lastw[y][x].x - lastw[y][x].y - lastw[y][x].z) / 3; moved += fabsf(e - l) > .08f; float r = (pic[1][y][x].x + pic[1][y][x].y + pic[1][y][x].z - want[y][x].x - want[y][x].y - want[y][x].z) / 3; lostf += fabsf(r) > .08f; }
      memcpy(last, out, sizeof(out)); memcpy(lastw, want, sizeof(out));
      if(getenv("OUT") && k == 5) { save("/tmp/w/o0.ppm", pic[0]); save("/tmp/w/o1.ppm", out); save("/tmp/w/o2.ppm", pic[1]); save("/tmp/w/ow.ppm", want); }
    }
    printf("%.1f %.1f %.1f cuts %d junk %.2f %.3f flicker %.2f lost %.1f lines %.1f\n", q[0], q[1], q[2], cuts, q[3], q[4], 100. * (double)moved / (7. * W * H), marks ? 100. * (double)(marks - seen) / (double)marks : 0, lines ? 100. * (double)gone / (double)lines : 0); return 0;
  }
  if(n > 4 && v[1][0] == 'r') {
    for(int i = 2; i + 2 < n; i += 4) { if(load(v[i], pic[0]) || load(v[i + 1], pic[1])) return 1; int real = v[i + 2][0] != '-'; if(real && load(v[i + 2], want)) return 1; int cut = settled(); mixing(); if(real) printf("%.2f %.2f %.2f %d %.2f %.3f\n", db(out, want, 0, H, 0, W), db(mix, want, 0, H, 0, W), db(pic[0], want, 0, H, 0, W), cut, junk(), alien()); else printf("cut %d\n", cut); if(i + 3 < n && v[i + 3][0] != '-') save(v[i + 3], out); }
    return 0;
  }
  float vx = n > 2 ? strtof(v[1], 0) : 24, vy = n > 2 ? strtof(v[2], 0) : 6;
  hard = n > 3 && v[3][0] == 'h';
  draw(pic[0], 0, vx, vy); draw(pic[1], n > 3 && v[3][0] == 'c' ? 500 : 1, vx, vy); if(n > 3 && v[3][0] == 'c') for(int y = 0; y < H; y++) for(int x = 0; x < W; x++) pic[1][y][x].x *= .4f, pic[1][y][x].y *= .4f, pic[1][y][x].z *= .4f;        /* another, darker scene */
  draw(want, .5f, vx, vy);
  int cut = settled(); mixing();
  printf("%.1f %.1f %.1f %.1f %d %.2f %.3f\n", db(out, want, 0, H, 0, W), db(mix, want, 0, H, 0, W), db(pic[0], want, 0, H, 0, W), db(out, want, H - 38, H - 17, 44, 236), cut, junk(), alien());
  if(n > 3 && v[3][0] == '/') save(v[3], out);
}
