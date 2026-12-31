/* SPDX-License-Identifier: GPL-3.0-or-later
 * A picture between two pictures, made from nothing but these two.
 *   G  how the world moves, one way for each 16 x 16 block, only to find C
 *   C  how the camera moves: one rule for all of the picture, from the ways that fit.
 *      It says where to look, and whether this is another scene
 *   S  where each block of the newer picture came from, shared with those around
 *      it. Every pixel takes the way between those of four blocks: things bend
 *      along, and nothing is torn at an edge. This is what the picture is made of
 *   F  numbers and lines on top: what stands still while the world goes on below
 * The same lines run on the graphics chip (fg.c) and in the test (tests/fg.c).
 * Needs: TEX(which,x,y) a colour, smooth between pixels (+.5 is the middle of
 * one); GET, GET3, PUT, PUT2, TOP the memory in words, SAD and ALIGN for four
 * brightnesses in a word; BITS16 how many bits are set; SMALL before a loop that must stay
 * one; MIDDLE of three numbers; ROOT; PART = one through it; TIMES for
 * whole numbers under 2^23. Ways are half of the way from the old picture to the
 * newer one, in 1/16 of a pixel. */
typedef struct { float x, y; } spot_t;
FN int clampi(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }
FN int absi(int v) { return v < 0 ? -v : v; }
FN float absf(float v) { return v < 0 ? -v : v; }
FN float unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
FN float lum(rgb_t c) { return c.x * .299f + c.y * .587f + c.z * .114f; }
FN float far_(rgb_t a, rgb_t b) { return absf(a.x - b.x) + absf(a.y - b.y) + absf(a.z - b.z); }
FN unsigned way(int x, int y, int more) { return ((unsigned)x & 0xfff) | ((unsigned)y & 0xfff) << 12 | (unsigned)more << 24; }
FN int way_x(unsigned w) { return (int)(w << 20) >> 20; }
FN int way_y(unsigned w) { return (int)(w << 8) >> 20; }

/* the memory, in words; BW x BH blocks. Two pictures at 1/4, two at 1/8, then ways */
#define NB (BW * BH)
#define EP ((BW + 1) / 2)                  /* words in a line at 1/8 */
#define EN (EP * BH * 2)
#define AT_Q(w) ((w) * 4 * NB)
#define AT_E(w) (8 * NB + (w) * EN)
#define AT_COARSE (8 * NB + 2 * EN)
#define AT_B (AT_COARSE + NB)              /* from the newer picture's blocks */
#define AT_G(r) (AT_B + NB + (r) * NB)
#define AT_F (AT_G(2))                     /* one for each 8 x 8 cell */
#define AT_S (AT_F + 4 * NB)               /* once more from the newer picture's blocks, with what is around them */
#define AT_H (AT_S + NB)                   /* one for each 8 x 8 cell: for how long something on top has stood still there */
#define AT_CUT (AT_H + 4 * NB)
#define AT_LAST (AT_CUT + 1)               /* the camera of the picture before: how good, then six numbers */
#define AT_START (AT_LAST + 7)             /* where to start looking: which of 512 */
#define AT_C (AT_START + 1)                /* which of 64 tries is the best one; six numbers each */

/* the way of the camera at a place, in pixels. A camera that turns moves the sides of the picture more than the
 * middle: LENS is how wide it looks, (1.6)^2 is about 64 degrees */
#define LENS (1 / 2.56f)
#define FITS 260                           /* of 1000: less than this is no camera */
#define MIDX(bx) ((float)((bx) * 16 + 8 - W / 2) * (2 * PART((float)W)))
#define MIDY(by) ((float)((by) * 16 + 8 - H / 2) * (2 * PART((float)W)))
typedef struct { float ax, bx, cx, ay, by, cy; int ok; } camera_t;
FN spot_t seen(camera_t c, float x, float y) { float q = (c.ax * x + c.ay * y) * LENS; spot_t r = {c.ax + c.bx * x + c.cx * y + q * x, c.ay + c.by * x + c.cy * y + q * y}; return r; }
FN camera_t six(ARGS, int at, int ok) { tri_t a = GET3(at), b = GET3(at + 3); camera_t c = {NUM(a.a), NUM(a.b), NUM(a.c), NUM(b.a), NUM(b.b), NUM(b.c), ok}; return c; }
FN camera_t before(ARGS) { return six(PASS, AT_LAST + 1, (int)GET(AT_LAST)); }
FN camera_t camera(ARGS) { int w = (int)GET(AT_C); return six(PASS, AT_C + 1 + (w & 63) * 6, w >> 6 >= FITS); }
FN int limit(float v, int most) { int i = (int)(v < 0 ? v - .5f : v + .5f); return i < -most ? -most : i > most ? most : i; }

/* 1: a block of the small pictures, brightness as the eye sees it: dark places have more steps */
FN void shrink(ARGS, int bx, int by) {
  if(!(bx | by)) { camera_t c = camera(PASS); PUT(AT_LAST, c.ok); PUT(AT_LAST + 1, BITS(c.ax)); PUT(AT_LAST + 2, BITS(c.bx)); PUT(AT_LAST + 3, BITS(c.cx)); PUT(AT_LAST + 4, BITS(c.ay)); PUT(AT_LAST + 5, BITS(c.by)); PUT(AT_LAST + 6, BITS(c.cy)); PUT(AT_C, 0); PUT(AT_START, 0); }
  SMALL for(int w = 0; w < 2; w++) {
    int e[4] = {0, 0, 0, 0};
    SMALL for(int j = 0; j < 4; j++) {
      unsigned row = 0; int e0 = 0, e1 = 0;
      for(int i = 0; i < 4; i++) {
        float x = (float)(bx * 16 + i * 4), y = (float)(by * 16 + j * 4);
        rgb_t a = TEX(w, x + 1, y + 1), b = TEX(w, x + 3, y + 1), c = TEX(w, x + 1, y + 3), d = TEX(w, x + 3, y + 3);
        a.x += b.x + c.x + d.x; a.y += b.y + c.y + d.y; a.z += b.z + c.z + d.z;
        int v = (int)(ROOT(lum(a)) * 127.4f + .5f); row |= (unsigned)v << (i * 8); if(i < 2) e0 += v; else e1 += v;
      }
      if(j < 2) { e[0] += e0; e[1] += e1; } else { e[2] += e0; e[3] += e1; }
      PUT(AT_Q(w) + (by * 4 + j) * BW + bx, row);
    }
    for(int j = 0; j < 2; j++) PUT2((AT_E(w) + (by * 2 + j) * EP) * 2 + bx, (unsigned)((e[j * 2] + 2) >> 2 | (e[j * 2 + 1] + 2) >> 2 << 8));
  }
  for(int j = 0; j < 2; j++) for(int i = 0; i < 2; i++) PUT(AT_F + (by * 2 + j) * BW * 2 + bx * 2 + i, 0);
}

/* 2: which way all of the picture goes, roughly. 512 tries, every 16 pixels, up to 240 to a side and 128 up or down;
 * the last ones are the camera of before. What stands still on the TV has no say: numbers, dark corners, who is followed */
FN camera_t start(ARGS, int n) { camera_t c = {(float)(n % 31 - 15) * 8, 0, 0, (float)(n / 31 - 8) * 8, 0, 0, 1}, l = before(PASS); return n >= 496 && l.ok ? l : c; }
FN camera_t started(ARGS) { return start(PASS, (int)GET(AT_START) & 511); }
/* looks at 1/8: how unlike it is if it all went that way, and of those where something changed how many that explains.
 * What did not change counts little: it may be on top, or dark. But where hardly anything did, the camera is still */
typedef struct { unsigned e, k, good, n; } look_t;
FN look_t looks(ARGS, camera_t c) {
  look_t r = {0, 1, 0, 1};
  SMALL for(int i = 0; i < 256; i++) {
    int x = ((i & 31) * 2 + 1) * EP / 64, y = ((i >> 5) * 2 + 1) * BH / 8; spot_t g = seen(c, (float)(x * 32 + 16 - W / 2) * (2 * PART((float)W)), (float)(y * 8 + 4 - H / 2) * (2 * PART((float)W)));
    int ax = x * 4 - limit(g.x * .25f, 60), ay = y - limit(g.y * .25f, 30), in = ax >= 0 && ax < EP * 4 - 4 && ay >= 0 && ay < BH * 2;
    int o = AT_E(0) + clampi(ay, BH * 2 - 1) * EP + clampi(ax >> 2, EP - 2); unsigned b = GET(AT_E(1) + y * EP + x), z = SAD(GET(AT_E(0) + y * EP + x), b, 0), d = SAD(ALIGN(GET(o + 1), GET(o), (unsigned)ax & 3), b, 0);
    int new_ = in && z > 24, w = new_ ? 4 : in; r.e += (unsigned)(w * (d < 48 ? (int)d : 48)); r.n += (unsigned)w; r.k += (unsigned)new_; r.good += (unsigned)(new_ && d * 2 < z && d < 40);
  }
  return r;
}
FN void sweep(ARGS, int n) {
  look_t r = looks(PASS, start(PASS, n));
  int f = clampi((r.k < 12 || r.good * 8 < r.k ? 9999 : (int)((float)r.e * PART((float)r.n) * 64)) + (n < 496 ? absi(n % 31 - 15) + absi(n / 31 - 8) + 32 : 0), 65535);         /* explains next to nothing: then none is as good as any */
  TOP(AT_START, (unsigned)(65535 - f) << 9 | (unsigned)n);
}

/* 3: roughly, in steps of 8 pixels, from a block of the newer picture: once for all around it (the world), once for itself */
#define RX 10
#define RY 6
FN void coarse(ARGS, int bx, int by) {
  unsigned best = ~0u, nbest = ~0u, k, nk, bl[8], br[8], bm[8];
  int x0 = bx * 2 - 3, y0 = by * 2 - 3, hi = AT_E(1) + EN - 8, ox = 0, oy = 0;
  camera_t c = started(PASS); { spot_t g = seen(c, MIDX(bx), MIDY(by)); ox = limit(g.x * .25f, 22); oy = limit(g.y * .25f, 10); }          /* around where the camera was going */
  for(int j = 0; j < 8; j++) {
    int o = clampi(AT_E(1) + clampi(y0 + j, BH * 2 - 1) * EP + (x0 >> 2), hi); tri_t t = GET3(o); unsigned s = (unsigned)x0 & 3;
    bl[j] = ALIGN(t.b, t.a, s); br[j] = ALIGN(t.c, t.b, s); bm[j] = ALIGN(br[j], bl[j], 2);
  }
  SMALL for(int dy = -RY; dy <= RY; dy++) {
    unsigned all[2 * RX + 1], in[2 * RX + 1];
    for(int i = 0; i < 2 * RX + 1; i++) all[i] = in[i] = 0;
    SMALL for(int j = 1; j < 7; j++) {
      int x = x0 - RX - ox, o = clampi(clampi(y0 + j - dy - oy, BH * 2 - 1) * EP + (x >> 2), EN - 8); unsigned s = (unsigned)x & 3, al[2 * RX + 5], r[7];
      four_t p = GET4(AT_E(0) + o), q = GET4(AT_E(0) + o + 4);
      r[0] = ALIGN(p.b, p.a, s); r[1] = ALIGN(p.c, p.b, s); r[2] = ALIGN(p.d, p.c, s); r[3] = ALIGN(q.a, p.d, s); r[4] = ALIGN(q.b, q.a, s); r[5] = ALIGN(q.c, q.b, s); r[6] = ALIGN(q.d, q.c, s);
      for(int i = 0; i < 2 * RX + 5; i++) al[i] = i & 3 ? ALIGN(r[i / 4 + 1], r[i / 4], i & 3) : r[i / 4];
      for(int i = 0; i < 2 * RX + 1; i++) { all[i] = SAD(al[i], bl[j], all[i]); all[i] = SAD(al[i + 4], br[j], all[i]); in[i] = SAD(al[i + 2], bm[j], in[i]); }
    }
    for(int i = 0; i < 2 * RX + 1; i++) {
      unsigned far = (unsigned)(absi(i - RX) + absi(dy)), e = (all[i] + far * 6) << 9 | (unsigned)((dy + RY) * (2 * RX + 1) + i), ne = (in[i] + far * 2) << 9 | (e & 511);      /* i counts from the right: way = RX - i */
      best = e < best ? e : best; nbest = ne < nbest ? ne : nbest;
    }
  }
  k = best & 511; nk = nbest & 511;
  int ax = RX - (int)(k % (2 * RX + 1)) + ox, ay = (int)(k / (2 * RX + 1)) - RY + oy, nx = RX - (int)(nk % (2 * RX + 1)) + ox, ny = (int)(nk / (2 * RX + 1)) - RY + oy;
  PUT(AT_COARSE + by * BW + bx, (unsigned)(ax + 64) | (unsigned)(ay + 64) << 8 | (unsigned)(nx + 64) << 16 | (unsigned)(ny + 64) << 24);
}
/* steps of 8 pixels, 0 = the world, 1 = itself */
FN int rough_x(unsigned w, int n) { return (int)(w >> (n * 16) & 255) - 64; }
FN int rough_y(unsigned w, int n) { return (int)(w >> (n * 16 + 8) & 255) - 64; }

/* how unlike at 1/4: 8 x 8 looks, a in the old picture, b in the newer one */
FN unsigned unlike(ARGS, int ax, int ay, int bx, int by) {
  unsigned e = 0;
  for(int j = 0; j < 8; j++) {
    int o = clampi(clampi(ay + j, BH * 4 - 1) * BW + (ax >> 2), 4 * NB - 3), p = clampi(clampi(by + j, BH * 4 - 1) * BW + (bx >> 2), 4 * NB - 3);
    tri_t a = GET3(AT_Q(0) + o), b = GET3(AT_Q(1) + p); unsigned s = (unsigned)ax & 3, t = (unsigned)bx & 3;
    e = SAD(ALIGN(a.b, a.a, s), ALIGN(b.b, b.a, t), e); e = SAD(ALIGN(a.c, a.b, s), ALIGN(b.c, b.b, t), e);
  }
  return e;
}
FN int nb_at(ARGS, int bx, int by, int i, int j) { return clampi(by + j, BH - 1) * BW + clampi(bx + i, BW - 1); }

/* 4: a block of the newer picture, in steps of 4 pixels: what it is itself */
/* where between two steps it fits best, from how unlike both sides are */
FN int between_steps(unsigned l, unsigned m, unsigned r) { int d = (int)(l > r ? l : r) - (int)m; return limit((float)((int)l - (int)r) * 16 * PART((float)(d < 1 ? 1 : d)), 16); }
FN void own(ARGS, int bx, int by) {
  int x = bx * 4 - 2, y = by * 4 - 2, kx = 0, ky = 0, ox = 0, oy = 0; unsigned best = ~0u, side[4] = {0, 0, 0, 0};
  unsigned was = GET(AT_B + by * BW + bx);
  SMALL for(int k = 0; k < 33; k++) {         /* as before, as around it, all but still, for who is followed when the camera turns fast; then closer twice */
    int dx = 0, dy = 0; unsigned more = 30;
    if(k < 6) { unsigned c = GET(AT_COARSE + nb_at(PASS, bx, by, k == 1 ? -1 : k == 2, k == 3 ? -1 : k == 4)); dx = rough_x(c, k < 5) * 2; dy = rough_y(c, k < 5) * 2; }
    else if(k < 7) { dx = clampi((way_x(was) >> 5) + 40, 80) - 40; dy = clampi((way_y(was) >> 5) + 28, 56) - 28; }
    else if(k < 16) { dx = ((k - 7) % 3 - 1) * 4; dy = ((k - 7) / 3 - 1) * 4; more = k == 11 ? 0 : 30; }
    else { int i = k < 25 ? k - 16 : k - 24, s = k < 25 ? 2 : 1; if(k == 16 || k == 25) { ox = kx; oy = ky; } dx = ox + (i % 3 - 1) * s; dy = oy + (i / 3 - 1) * s; more = 0; }
    unsigned e = unlike(PASS, x - dx, y - dy, x, y) + more; side[0] = k == 28 ? e : side[0]; side[1] = k == 30 ? e : side[1]; side[2] = k == 26 ? e : side[2]; side[3] = k == 32 ? e : side[3]; int less = e < best; best = less ? e : best; kx = less ? dx : kx; ky = less ? dy : ky;
  }
  int hx = kx * 32, hy = ky * 32;
  if(kx == ox && ky == oy) { hx += between_steps(side[0], best, side[1]); hy += between_steps(side[2], best, side[3]); }
  PUT(AT_B + by * BW + bx, way(hx, hy, 0));
}

/* a block asks those around it: the way that fits here too and that more of them share */
FN void share(ARGS, int bx, int by, int from, int to) {
  int x = bx * 4 - 2, y = by * 4 - 2, nx[9], ny[9], kx = 0, ky = 0, fx = 0, fy = 0; unsigned best = ~0u; camera_t c = started(PASS); spot_t g = seen(c, MIDX(bx), MIDY(by));
  SMALL for(int k = 0; k < 9; k++) { unsigned w = GET(from + nb_at(PASS, bx, by, k % 3 - 1, k / 3 - 1)); nx[k] = way_x(w); ny[k] = way_y(w); }
  SMALL for(int k = 0; k < 11; k++) {
    int hx = k < 9 ? nx[k] : k < 10 ? limit(g.x * 16, 1600) : 0, hy = k < 9 ? ny[k] : k < 10 ? limit(g.y * 16, 900) : 0, dx = (hx + 16) >> 5, dy = (hy + 16) >> 5; unsigned e = 0;
    SMALL for(int i = 0; i < 9; i++) { int f = (absi(hx - nx[i]) + absi(hy - ny[i])) >> 2; e += (unsigned)(f > 64 ? 64 : f); }
    e = (e * 3) + unlike(PASS, x - dx, y - dy, x, y); int less = e < best; best = less ? e : best; kx = less ? dx : kx; ky = less ? dy : ky; fx = less ? hx : fx; fy = less ? hy : fy;
  }
  unsigned m = unlike(PASS, x - kx, y - ky, x, y); int hx = kx * 32 + between_steps(unlike(PASS, x - kx + 1, y - ky, x, y), m, unlike(PASS, x - kx - 1, y - ky, x, y)), hy = ky * 32 + between_steps(unlike(PASS, x - kx, y - ky + 1, x, y), m, unlike(PASS, x - kx, y - ky - 1, x, y));
  PUT(to + by * BW + bx, way(hx, hy, 0));
}

/* 5: a block of the picture in between, in steps of 4 pixels: how the world moves there. Of the ways around it
 * the one that fits best and that the others share */
FN void world(ARGS, int bx, int by) {
  int x = bx * 4 - 2, y = by * 4 - 2, nx[9], ny[9], kx = 0, ky = 0, ox = 0, oy = 0; unsigned best = ~0u;
  SMALL for(int k = 0; k < 9; k++) { unsigned c = GET(AT_COARSE + nb_at(PASS, bx, by, (k % 3 - 1) * 2, (k / 3 - 1) * 2)); nx[k] = rough_x(c, 0) * 2; ny[k] = rough_y(c, 0) * 2; }
  unsigned was = GET(AT_G(1) + by * BW + bx), side[4] = {0, 0, 0, 0}, round = 0; int wx = way_x(was), wy = way_y(was), cx = 0, cy = 0; camera_t c = started(PASS);
  wx = clampi(((wx + 16) >> 5) + 50, 100) - 50; wy = clampi(((wy + 16) >> 5) + 28, 56) - 28;
  { spot_t g = seen(c, MIDX(bx), MIDY(by)); cx = limit(g.x * .5f, 50); cy = limit(g.y * .5f, 28); }
  SMALL for(int k = 0; k < 21; k++) {
    int dx = k < 10 ? wx : k < 11 ? cx : 0, dy = k < 10 ? wy : k < 11 ? cy : 0; unsigned e = 0;
    if(k < 12) {
      if(k < 9) { dx = nx[k]; dy = ny[k]; }
      SMALL for(int i = 0; i < 9; i++) { int f = absi(dx - nx[i]) + absi(dy - ny[i]); e += (unsigned)(f > 6 ? 6 : f); }
      e *= 8;
    } else { if(k == 12) { ox = kx; oy = ky; best = ~0u; } dx = ox + (k - 12) % 3 - 1; dy = oy + (k - 12) / 3 - 1; e = k == 16 ? 0 : 20; }
    unsigned r = unlike(PASS, x - (dx >> 1), y - (dy >> 1), x + dx - (dx >> 1), y + dy - (dy >> 1));
    round += k > 11 ? r : 0; side[0] = k == 15 ? r : side[0]; side[1] = k == 17 ? r : side[1]; side[2] = k == 13 ? r : side[2]; side[3] = k == 19 ? r : side[3];
    e += r; int less = e < best; best = less ? e : best; kx = less ? dx : kx; ky = less ? dy : ky;
  }
  /* between two steps, from how unlike both sides are; and how clearly this way is the best one */
  int hx = kx * 32, hy = ky * 32;
  if(kx == ox && ky == oy) { int m = (int)(side[0] > side[1] ? side[0] : side[1]) - (int)best + 1, n = (int)(side[2] > side[3] ? side[2] : side[3]) - (int)best + 1; hx += limit((float)((int)side[0] - (int)side[1]) * 16 * PART((float)(m < 1 ? 1 : m)), 16); hy += limit((float)((int)side[2] - (int)side[3]) * 16 * PART((float)(n < 1 ? 1 : n)), 16); }
  int clear = clampi((int)(round - 9 * best) >> 3, 255);
  PUT(AT_G(0) + by * BW + bx, way(hx, hy, clear));
}

/* 6: the camera. 64 tries, each from the way of one block; then closer from there, what is too far off counts less
 * and less. Whichever explains the most of what can be seen clearly */
FN void guess(ARGS, int n) {
  camera_t c = {0, 0, 0, 0, 0, 0, 0}; float good = 0, all = 1;
  if(n < 2) { c = n ? started(PASS) : before(PASS); if(!c.ok) c.ax = c.bx = c.cx = c.ay = c.by = c.cy = 0; }
  else { unsigned w = GET(AT_G(0) + ((n >> 3) * 2 + 1) * BH / 16 * BW + ((n & 7) * 2 + 1) * BW / 16); c.ax = (float)way_x(w) * (1 / 16.f); c.ay = (float)way_y(w) * (1 / 16.f); }
  SMALL for(int k = 0; k < 6; k++) {
    float near = k < 1 ? 1 / 144.f : k < 2 ? 1 / 64.f : k < 3 ? 1 / 25.f : k < 5 ? 1 / 9.f : 1 / 4.f, s = .01f, sx = 0, sy = 0, xx = .3f, xy = 0, yy = .3f, u = 0, ux = 0, uy = 0, v = 0, vx = 0, vy = 0; good = 0; all = 1;
    SMALL for(int i = 0; i < 80; i++) {
      int bx = ((i & 15) * 2 + 1) * BW / 32, by = ((i >> 4) * 2 + 1) * BH / 10; unsigned w = GETS(AT_G(0) + by * BW + bx); float x = MIDX(bx), y = MIDY(by), q = (float)(w >> 24);
      spot_t m = seen(c, x, y); float gx = (float)way_x(w) * (1 / 16.f), gy = (float)way_y(w) * (1 / 16.f), dx = gx - m.x, dy = gy - m.y, r = 1 + (dx * dx + dy * dy) * near; r = PART(r * r) * q;
      all += q; good += r; float p = (c.ax * x + c.ay * y) * LENS; gx -= p * x; gy -= p * y;
      s += r; sx += r * x; sy += r * y; xx += r * x * x; xy += r * x * y; yy += r * y * y; u += r * gx; ux += r * gx * x; uy += r * gx * y; v += r * gy; vx += r * gy * x; vy += r * gy * y;
    }
    float p0 = xx * yy - xy * xy, p1 = sy * xy - sx * yy, p2 = sx * xy - sy * xx, d = PART(s * p0 + sx * p1 + sy * p2 + 1e-9f), q1 = s * yy - sy * sy, q2 = sx * sy - s * xy, q3 = s * xx - sx * sx;
    c.ax = (p0 * u + p1 * ux + p2 * uy) * d; c.bx = (p1 * u + q1 * ux + q2 * uy) * d; c.cx = (p2 * u + q2 * ux + q3 * uy) * d;
    c.ay = (p0 * v + p1 * vx + p2 * vy) * d; c.by = (p1 * v + q1 * vx + q2 * vy) * d; c.cy = (p2 * v + q2 * vx + q3 * vy) * d;
  }
  int o = AT_C + 1 + n * 6; PUT(o, BITS(c.ax)); PUT(o + 1, BITS(c.bx)); PUT(o + 2, BITS(c.cx)); PUT(o + 3, BITS(c.ay)); PUT(o + 4, BITS(c.by)); PUT(o + 5, BITS(c.cy));
  look_t r = looks(PASS, c); TOP(AT_C, (unsigned)clampi((int)(good * PART(all) * 100) + (int)((float)r.good * PART((float)r.k) * 900) + (r.k < 12 ? 900 : 0), 1000) << 6 | (unsigned)n);
}

/* 7: the middle one of the nine ways around, or the camera's if that fits better on the real pictures, and how sure that is */
#define CAP .06f
typedef struct { float e, s, q; } fit_t;     /* how unlike; the sum of the brightnesses and of their squares */
FN fit_t fit(ARGS, float x, float y, int hx, int hy) {
  fit_t r = {0, 0, 0}; float dx = (float)hx * (1 / 16.f), dy = (float)hy * (1 / 16.f);
  SMALL for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
    float px = x - 9 + (float)i * 6, py = y - 9 + (float)j * 6, b = lum(TEX(1, px, py)), d = absf(lum(TEX(0, px - 2 * dx, py - 2 * dy)) - b);
    r.e += d < CAP ? d : CAP; r.s += b; r.q += b * b;
  }
  return r;
}
FN int low(int a, int b) { return a < b ? a : b; }
FN int high(int a, int b) { return a > b ? a : b; }
FN int mid(int a, int b, int c) { return high(low(a, b), low(high(a, b), c)); }
/* the middle one of nine */
FN int nine(const int *v) {
  int l = high(high(low(low(v[0], v[1]), v[2]), low(low(v[3], v[4]), v[5])), low(low(v[6], v[7]), v[8])), h = low(low(high(high(v[0], v[1]), v[2]), high(high(v[3], v[4]), v[5])), high(high(v[6], v[7]), v[8]));
  return mid(l, mid(mid(v[0], v[1], v[2]), mid(v[3], v[4], v[5]), mid(v[6], v[7], v[8])), h);
}
FN void closer(ARGS, int bx, int by) {
  float x = (float)(bx * 16 + 8), y = (float)(by * 16 + 8), best = 1e9f, rough = 0; int hx = 0, hy = 0, nx[9], ny[9], cx = 0, cy = 0; camera_t c = camera(PASS);
  if(c.ok) { spot_t g = seen(c, MIDX(bx), MIDY(by)); cx = limit(g.x * 16, 1900); cy = limit(g.y * 16, 1000); }
  SMALL for(int k = 0; k < 9; k++) { unsigned w = GET(AT_S + nb_at(PASS, bx, by, k % 3 - 1, k / 3 - 1)); nx[k] = way_x(w); ny[k] = way_y(w); }
  int mx = nine(nx), my = nine(ny);
  SMALL for(int k = 0; k < 2; k++) {
    int dx = k ? cx : mx, dy = k ? cy : my;
    fit_t r = fit(PASS, x, y, dx, dy); float e = r.e, v = r.q * 16 - r.s * r.s;
    /* where the old picture did not reach there is nothing to compare with: then it goes with the camera */
    float ox = x - (float)cx * .125f, oy = y - (float)cy * .125f; int less = k ? c.ok && (e < best || ox < 8 || ox > W - 8 || oy < 8 || oy > H - 8) : 1; best = less ? e : best; rough = less ? v : rough; hx = less ? dx : hx; hy = less ? dy : hy;
  }
  /* what is left must be little for how much there is to see, and three around it must go the same way. Quick to doubt, slow to trust again: that must not change to and fro */
  int same = 0, off = absi(hx - cx) + absi(hy - cy); SMALL for(int i = 0; i < 9; i++) same += absi(hx - nx[i]) + absi(hy - ny[i]) < 48;
  if(c.ok && off < 24) same = 9;
  int sure = (int)(unit((float)(same - 2) * .34f) * unit(2.5f - 5 * best * PART(ROOT(rough > 0 ? rough : 0) + .5f)) * 255), was = (int)(GET(AT_G(1) + by * BW + bx) >> 24) + 90; sure = sure < was ? sure : was > 255 ? 255 : was;
  PUT(AT_G(1) + by * BW + bx, way(hx, hy, sure));
}

/* 8: numbers and lines on top. Each cell remembers for how long something has stood still in it while the camera moved */
typedef struct { float e; int off, still; } lone_t;       /* how unlike; which of the 16 looks are far off, and which fit exactly */
FN lone_t lone(ARGS, const float *b, float x, float y, float dx, float dy) {
  lone_t r = {0, 0, 0}; float m = 0;
  SMALL for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) { int k = j * 4 + i; float d = absf(lum(TEX(0, x + (float)(i * 2 + 1) - dx, y + (float)(j * 2 + 1) - dy)) - b[k]); r.e += d; m = d > m ? d : m; r.off |= (d > .08f) << k; r.still |= (d < .02f) << k; }
  r.e = r.e * (1 / 16.f) + m * .25f; return r;
}
FN void apart(ARGS, int cx, int cy) {
  float x = (float)(cx * 8), y = (float)(cy * 8), b[16]; int bx = cx >> 1, by = cy >> 1;
  unsigned g = GET(AT_G(1) + by * BW + bx); 
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) b[j * 4 + i] = lum(TEX(1, x + (float)(i * 2 + 1), y + (float)(j * 2 + 1)));
  /* a line or a letter on top: half of what the world does not explain stands still, picture after picture */
  int here = AT_H + cy * BW * 2 + cx, held = (int)(GET(here) & 15), gx = way_x(g), gy = way_y(g), was = 0, on = 0; camera_t c = camera(PASS);
  if(c.ok) { spot_t s = seen(c, MIDX(bx), MIDY(by)); gx = limit(s.x * 16, 1900); gy = limit(s.y * 16, 1000); }
  if(absi(gx) + absi(gy) < 32) on = -1;                      /* the world stands still as well: nothing to learn */
  else SMALL for(int k = 0; k < 2; k++) {
    lone_t r = lone(PASS, b, x, y, k ? 0 : (float)gx * .125f, k ? 0 : (float)gy * .125f);
    if(!k) { if(r.e < .03f) { on = -1; break; } was = r.off; } else on = BITS16(was & r.still) > 1 && BITS16(was & r.still) * 2 >= BITS16(was);
  }
  if(on >= 0) { held = on ? held + 4 : held - 1; held = held < 0 ? 0 : held > 15 ? 15 : held; PUT(here, (unsigned)held); }
  if(held < 6 || absi(gx) + absi(gy) < 32) return;
  /* there, and where the world would be taken from below it in either picture */
  SMALL for(int k = 0; k < 3; k++) {
    int px = cx * 8 - (k == 1 ? gx >> 4 : k == 2 ? -gx >> 4 : 0), py = cy * 8 - (k == 1 ? gy >> 4 : k == 2 ? -gy >> 4 : 0);
    SMALL for(int j = (py - 2) >> 3; j <= (py + 9) >> 3; j++) SMALL for(int i = (px - 2) >> 3; i <= (px + 9) >> 3; i++)
      if(i >= 0 && j >= 0 && i < BW * 2 && j < BH * 2) TOP(AT_F + j * BW * 2 + i, 1u << 24);
  }
}

/* 9: is this another scene, or a fade? Then nothing in between makes sense. 8 x 8 looks: hardly a way that is sure,
 * or all of it got brighter or darker */
#define LOST 54
FN int another(ARGS) {
  int bad = 0, m = 0;
  SMALL for(int k = 0; k < 64; k++) {
    int bx = ((k & 7) * 2 + 1) * BW / 16, by = ((k >> 3) * 2 + 1) * BH / 16; unsigned a = 0, b = 0;
    for(int j = 0; j < 4; j++) { int o = (by * 4 + j) * BW + bx; a = SAD(GET(AT_Q(0) + o), 0, a); b = SAD(GET(AT_Q(1) + o), 0, b); }
    bad += GET(AT_G(1) + by * BW + bx) >> 24 < 128; m += (int)a - (int)b;
  }
  if(camera(PASS).ok) bad = 0;
  return bad >= LOST || absi(m) > 64 * 16 * 24;
}

/* 10: a pixel */
FN rgb_t mixed(rgb_t a, rgb_t b, float t) { rgb_t o = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; return o; }
FN rgb_t middle3(rgb_t a, rgb_t b, rgb_t c) { rgb_t o = {MIDDLE(a.x, b.x, c.x), MIDDLE(a.y, b.y, c.y), MIDDLE(a.z, b.z, c.z)}; return o; }
/* cx, cy: its 8 x 8 cell, the same for all that are made at a time */
/* the way at a place in the newer picture, between those of the four blocks around it */
FN spot_t where(ARGS, float x, float y) {
  float fx = x * (1 / 16.f) + 15.5f, fy = y * (1 / 16.f) + 15.5f; int i = (int)fx, j = (int)fy; float u = fx - (float)i, v = fy - (float)j; i -= 16; j -= 16; spot_t r = {0, 0};
  for(int k = 0; k < 4; k++) { unsigned w = GET(AT_G(1) + nb_at(PASS, i, j, k & 1, k >> 1)); float t = (k & 1 ? u : 1 - u) * (k & 2 ? v : 1 - v) * (1 / 16.f); r.x += (float)way_x(w) * t; r.y += (float)way_y(w) * t; }
  return r;
}
/* inside of the picture, and nothing stands still on top there */
FN int free_(ARGS, float x, float y) { if(x < 0 || x >= W || y < 0 || y >= H) return 0; return (GET(AT_H + ((int)y >> 3) * BW * 2 + ((int)x >> 3)) & 15) < 6; }
FN rgb_t between(ARGS, int px, int py, int cx, int cy) {
  float x = (float)px + .5f, y = (float)py + .5f; unsigned f = GETS(AT_F + cy * BW * 2 + cx);
  /* what is here half way is a bit further on in the newer picture: where, a few steps closer each time */
  spot_t h = where(PASS, x, y); for(int k = 0; k < 3; k++) h = where(PASS, x + h.x, y + h.y);
  float gx = h.x, gy = h.y; rgb_t a = TEX(0, x - gx, y - gy), b = TEX(1, x + gx, y + gy), o; int side = 0;
  if(x - gx < 0 || x - gx > W || y - gy < 0 || y - gy > H) side = 1;            /* only one of the two still shows it */
  if(x + gx < 0 || x + gx > W || y + gy < 0 || y + gy > H) side = 2;
  if(side) {                                 /* what stands still on top there is not it */
    if(side == 1) a = b; else b = a;
    if(far_(a, side == 1 ? TEX(0, x + gx, y + gy) : TEX(1, x - gx, y - gy)) < .08f) a = b = TEX(1, x, y);
  }
  /* Where the two do not agree, the way of the camera is asked as well: if there both show the same, or only one shows it, that is what is behind.
   * Never from a place where something stands still on top. Who is followed agrees with his own way and stays as he is */
  { camera_t c = camera(PASS); float e = far_(a, b);
    if(c.ok && (side || e > .05f)) {
      spot_t g = seen(c, (x - W / 2) * (2 * PART((float)W)), (y - H / 2) * (2 * PART((float)W)));
      int ia = free_(PASS, x - g.x, y - g.y), ib = free_(PASS, x + g.x, y + g.y);
      if(ia | ib) {
        rgb_t p = TEX(0, x - g.x, y - g.y), q = TEX(1, x + g.x, y + g.y); float t = 1;
        if(!ia) p = q;
        if(!ib) q = p;
        if(ia & ib) {
          float h = far_(p, q);
          SMALL for(int k = 0; k < 2; k++) { float u = x + (float)(k * 2 - 1) * 3, v = y + (float)(k * 2 - 1) * 3; e += far_(TEX(0, u - gx, v - gy), TEX(1, u + gx, v + gy)); h += far_(TEX(0, u - g.x, v - g.y), TEX(1, u + g.x, v + g.y)); }
          t = side ? 1 : unit(((e - h) * .33f - .05f) * 8);
        } else if(!side) t = unit((e - .15f) * 8);
        a = mixed(a, p, t); b = mixed(b, q, t);
      }
    }
  }
  o = mixed(a, b, .5f);
  if(f) {                                    /* numbers and lines are here, or not far */
    rgb_t c = TEX(0, x, y), d = TEX(1, x, y); float e = unit(far_(a, b) * 8 - 1);
    if(e > 0) {                              /* one of the two has them in front of it: then it is the other one */
      float a1 = far_(a, TEX(1, x - gx, y - gy)), b1 = far_(b, TEX(0, x + gx, y + gy)), t = (b1 - a1) * 2 * PART(a1 + b1 + .02f); rgb_t m = middle3(a, b, d);
      m = mixed(m, t > 0 ? b : a, unit(absf(t) - .8f)); o = mixed(o, m, e);
    }
    float n0 = far_(c, TEX(1, x + 2 * gx, y + 2 * gy)), n1 = far_(d, TEX(0, x - 2 * gx, y - 2 * gy)), n = n0 < n1 ? n0 : n1, q = far_(c, d), is = unit((n - q) * 16 - .5f), still = unit(2 - q * 32);
    o = mixed(o, mixed(c, d, .5f), is > still ? is : still);
  }
  return o;
}
