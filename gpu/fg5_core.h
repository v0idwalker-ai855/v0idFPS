/* SPDX-License-Identifier: GPL-3.0-or-later
 * A picture between two pictures, made from nothing but these two. For each 8 x 8
 * cell of the new picture the way things moved is looked for: which piece of the
 * old picture, so far to one side, looks like which piece of the new one, as far
 * to the other side. First on small pictures, then closer and closer.
 * The same lines run on the graphics chip (fg.c) and in the test (tests/fg.c).
 * Needs: PIX(which,x,y) a colour, SMALL(which,cx,cy) a brightness, CELL(cx,cy), LOOK, SIDE: see below. */
typedef struct { int x, y; } way_t;
#ifdef UNPACK
UNPACK
#endif
FN int clampi(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }
FN float absf(float v) { return v < 0 ? -v : v; }
FN float lum(rgb_t c) { return c.x * .299f + c.y * .587f + c.z * .114f; }
FN float at(ARGS, int which, int x, int y) { return lum(PIX(which, clampi(x, W - 1), clampi(y, H - 1))); }

/* 1: a cell of the small picture */
FN float shrink(ARGS, int which, int cx, int cy) {
  float s = 0;
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) s += at(PASS, which, cx * 8 + i * 2, cy * 8 + j * 2);
  return s * (1 / 16.f);
}
FN float small(ARGS, int which, int x, int y) { return SMALL(which, clampi(x, CW - 1), clampi(y, CH - 1)); }

/* Two pieces of bare dark wall are always alike, and two of a lamp with a pattern never quite: going by the difference alone a lamp or a window was gone in
 * ours, with wall from either side of it in its place. So what two pieces have in them, counted in the one that has less, speaks for them. And where a way
 * leads out of the picture there is nothing to compare: neither good nor bad */
#ifndef BEYOND
#define BEYOND .1f
#define RICH 1.f
#define RICH_SMALL .5f
#endif
#define INSIDE(px, py) ((px) >= 0 && (py) >= 0 && (px) < W && (py) < H)
/* how unlike the two pieces are, 4 x 4 looks over 16 x 16 pixels */
FN float unlike(ARGS, int x, int y, int dx, int dy) {
  float e = 0, ta = 0, tb = 0, la = 0, lb = 0;
  LOOP for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
    int px = x - 6 + i * 4, py = y - 6 + j * 4;
    float a = at(PASS, 0, px - dx, py - dy), b = at(PASS, 1, px + dx, py + dy); int in = INSIDE(px - dx, py - dy) && INSIDE(px + dx, py + dy);
    e += in ? absf(a - b) : BEYOND * .4f; if(i) { ta += absf(a - la); tb += absf(b - lb); }
    la = a; lb = b;
  }
  e -= (ta < tb ? ta : tb) * RICH;
  return e + (float)(clampi(dx, 64) + clampi(-dx, 64) + clampi(dy, 64) + clampi(-dy, 64)) * .0015f;
}

/* 2: the way of a cell, half of it: from the middle to either picture */
FN way_t search(ARGS, int cx, int cy) {
  float best = 1e9f; int bx = 0, by = 0;
  for(int dy = -REACH; dy <= REACH; dy++) for(int dx = -REACH; dx <= REACH; dx++) {
    float e = (float)(dx * dx + dy * dy) * .0007f, ta = 0, tb = 0, la = 0, lb = 0;
    for(int j = -2; j <= 2; j += 2) for(int i = -2; i <= 2; i += 2) {
      float a = small(PASS, 0, cx + i - dx, cy + j - dy), b = small(PASS, 1, cx + i + dx, cy + j + dy); e += absf(a - b); if(i > -2) { ta += absf(a - la); tb += absf(b - lb); }
      la = a; lb = b;
    }
    e -= (ta < tb ? ta : tb) * RICH_SMALL;
    int less = e < best; best = less ? e : best; bx = less ? dx : bx; by = less ? dy : by;
  }
  /* from there, and from standing still: whichever ends up closer */
  int x = cx * 8 + 4, y = cy * 8 + 4, rx = 0, ry = 0; float all = 1e9f;
  for(int from = 0; from < 2; from++) {
    int qx = from ? 0 : bx * 8, qy = from ? 0 : by * 8; float e0 = unlike(PASS, x, y, qx, qy);
    LOOP for(int s = from ? 1 : 4; s; s >>= 1) {
      int ox = qx, oy = qy;
      LOOP for(int j = -1; j <= 1; j++) for(int i = -1; i <= 1; i++) {
        float e = unlike(PASS, x, y, ox + i * s, oy + j * s);
        int less = e < e0; e0 = less ? e : e0; qx = less ? ox + i * s : qx; qy = less ? oy + j * s : qy;
      }
    }
    int less = e0 < all; all = less ? e0 : all; rx = less ? qx : rx; ry = less ? qy : ry;
  }
  way_t w = {rx, ry}; return w;
}

/* 4: is this another scene, or a fade? Then nothing in between makes sense.
 * 8 x 8 looks: most ways do not fit, or all of it got brighter or darker */
#ifndef SURE
#define NEWER 2.f
#define ALONE 4.f
#define BAD 1.6f
#define MANY 44
#endif
FN float apart(ARGS, int x, int y, int dx, int dy) {          /* the difference alone */
  float e = 0;
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) { int px = x - 6 + i * 4, py = y - 6 + j * 4; e += absf(at(PASS, 0, px - dx, py - dy) - at(PASS, 1, px + dx, py + dy)); }
  return e;
}
FN int another(ARGS) {
  int bad = 0; float m = 0;
  for(int j = 0; j < 8; j++) for(int i = 0; i < 8; i++) {
    int cx = (i * 2 + 1) * CW / 16, cy = (j * 2 + 1) * CH / 16; way_t w = CELL(cx, cy);
    bad += apart(PASS, cx * 8 + 4, cy * 8 + 4, w.x >> SMALLER, w.y >> SMALLER) > BAD; m += small(PASS, 0, cx, cy) - small(PASS, 1, cx, cy);
  }
  return bad > MANY || absf(m) > 3.2f;
}

/* What follows also looks at the pictures themselves, at full size.
 * Needs: LOOK(which,x,y) a colour at full size, CELL(cx,cy) a way in whole pixels, SIDE what a cell measures as a power of two. */
FN float far3(rgb_t a, rgb_t b) { return absf(a.x - b.x) + absf(a.y - b.y) + absf(a.z - b.z); }
/* 3a: a way found on smaller pictures, a pixel at a time closer on the full ones. from: the first step. Four looks side by side in each of four places:
 * looks that are far from each other all come from slow memory, and 45 rounds of them took the chip 10 ms. These are near each other, in every round */
FN way_t exact(ARGS, int cx, int cy, way_t w, int from) {
  int half = 1 << (SIDE - 1), x = (cx << SIDE) + half, y = (cy << SIDE) + half, gap = half >> 1, kx = w.x, ky = w.y; float best = 1e9f;
  for(int s = from; s; s >>= 1) {
    int ox = kx, oy = ky;
    LOOP for(int k = 0; k < 9; k++) {
      int qx = ox + (k % 3 - 1) * s, qy = oy + (k / 3 - 1) * s; float e = k == 4 ? -.02f : 0;
      LOOP for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
        int px = x + (i < 2 ? -gap : gap) + (i & 1) * 2, py = y + (j < 2 ? -gap : gap) + (j & 1) * 2;
        rgb_t a = LOOK(0, clampi(px - qx, FW - 1), clampi(py - qy, FH - 1)), b = LOOK(1, clampi(px + qx, FW - 1), clampi(py + qy, FH - 1)); e += absf(lum(a) - lum(b));
      }
      int less = e < best; best = less ? e : best; kx = less ? qx : kx; ky = less ? qy : ky;
    }
  }
  way_t r = {kx, ky}; return r;
}

/* 3b, on the smaller pictures again: what fits is not always the way. On a plain wall everything fits, and a cell that chose badly is seen as a square that is broken: light
 * on the wall with a piece missing. So a cell weighs its own way and those around it once more, and being unlike the others has a price, up to
 * CAP pixels. hop: how far away it asks, first far, then close */
#ifndef PRICE
#define PRICE .4f
#define CAP 64
#endif
FN way_t calm(ARGS, int cx, int cy, int hop) {
  int vx[9], vy[9], x = cx * 8 + 4, y = cy * 8 + 4, gap = 2, mid = 1 << SMALLER >> 1, top = SIDE > 4 ? CAP << (SIDE - 4) : CAP; way_t w = {0, 0}; float best = 1e9f;
  for(int k = 0; k < 9; k++) { way_t o = CELL(clampi(cx + (k % 3 - 1) * hop, CW - 1), clampi(cy + (k / 3 - 1) * hop, CH - 1)); vx[k] = o.x; vy[k] = o.y; }
  LOOP for(int c = 0; c < 9; c++) {
    way_t o = CELL(clampi(cx + (c % 3 - 1) * hop, CW - 1), clampi(cy + (c / 3 - 1) * hop, CH - 1)); int qx = o.x, qy = o.y, sx = (qx + mid) >> SMALLER, sy = (qy + mid) >> SMALLER, far = 0; float e = c == 4 ? -.01f : 0, ta = 0, tb = 0; rgb_t la = {0, 0, 0}, lb = {0, 0, 0};
    for(int k = 0; k < 9; k++) { int ax = vx[k] - qx, ay = vy[k] - qy, d = (ax < 0 ? -ax : ax) + (ay < 0 ? -ay : ay); far += d > top ? top : d; }
    LOOP for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
      int px = x + (2 * i - 3) * gap, py = y + (2 * j - 3) * gap;
      rgb_t a = PIX(0, clampi(px - sx, W - 1), clampi(py - sy, H - 1)), b = PIX(1, clampi(px + sx, W - 1), clampi(py + sy, H - 1)); int in = INSIDE(px - sx, py - sy) && INSIDE(px + sx, py + sy);
      e += in ? far3(a, b) : BEYOND; if(i) { ta += far3(a, la); tb += far3(b, lb); }
      la = a; lb = b;
    }
    e -= (ta < tb ? ta : tb) * RICH;
    e += (float)far * (SIDE > 4 ? PRICE / 32 : SIDE > 3 ? PRICE / 16 : PRICE / 8); int less = e < best; best = less ? e : best; w.x = less ? qx : w.x; w.y = less ? qy : w.y;
  }
  return w;
}

/* Whether something in a cell stands still while the rest moves, like letters and bars on top: edges that are at the same place in both pictures. Edges, as
 * where something dark passes something light there is always a thin line along which the two pictures happen to be alike: taken for standing still
 * it was seen as dark specks and scribbles around everything that moved */
#ifndef EDGE
#define EDGE .25f
#define SAME .06f
#define ENOUGH 3
#endif
FN int still(ARGS, int cx, int cy) {
  int n = 0, all = 0;
  LOOP for(int j = 0; j < 8; j++) for(int i = 0; i < 8; i++) {
    int x = clampi(cx * 8 + i, W - 2), y = clampi(cy * 8 + j, H - 2); rgb_t a = PIX(0, x, y), b = PIX(0, x + 1, y + 1);
    int edge = far3(a, b) > EDGE; all += edge; n += edge && far3(a, PIX(1, x, y)) < SAME && far3(b, PIX(1, x + 1, y + 1)) < SAME;
  }
  return n >= ENOUGH && n * 4 > all;
}

typedef struct { rgb_t a[4], b[4]; float d[4], e; } fours_t;
/* four pixels and, if wide, four around them, on both sides of a way: how unlike, as cross5 counts it */
FN fours_t both(ARGS, int x, int y, int dx, int dy, int wide) {
  fours_t q; q.e = 0;
  for(int k = 0; k < 4; k++) {
    int i = x + (k & 1), j = y + (k >> 1); q.a[k] = LOOK(0, clampi(i - dx, FW - 1), clampi(j - dy, FH - 1)); q.b[k] = LOOK(1, clampi(i + dx, FW - 1), clampi(j + dy, FH - 1)); q.d[k] = far3(q.a[k], q.b[k]);
    /* at the edge of the picture only one of the two has it */
    int ia = i - dx >= 0 && j - dy >= 0 && i - dx < FW && j - dy < FH, ib = i + dx >= 0 && j + dy >= 0 && i + dx < FW && j + dy < FH;
    if(!ia || !ib) { if(ib) q.a[k] = q.b[k]; else if(ia) q.b[k] = q.a[k]; q.d[k] = ia || ib ? .12f : 3; }
    q.e += q.d[k];
  }
  if(wide) {
    float e = 0; for(int k = 0; k < 4; k++) { int i = x + (k == 0 ? -2 : k == 1 ? 3 : k == 2), j = y + (k == 2 ? -2 : k == 3 ? 3 : k == 1); e += far3(LOOK(0, clampi(i - dx, FW - 1), clampi(j - dy, FH - 1)), LOOK(1, clampi(i + dx, FW - 1), clampi(j + dy, FH - 1))); }
    q.e = (q.e + e) * .5f;
  }
  q.e *= 1.25f; return q;
}
/* 5: four pixels at a time, x and y even. Ways that come into question: the one in the middle of the four cells around them, standing still (what stands
 * still on top, like numbers and bars, keeps standing still), and at an edge, where the four do not go the same way, each of them. Not the best of
 * them but all, each as much as it fits: with one alone the next four pixels choose another, and an edge falls to pieces. Where nothing fits it is
 * the newer picture alone, moved the same way. wide: looks further around; plain: without the ones at an edge */
typedef struct { rgb_t m[4], b[4]; float w; } mix_t;
FN void add(mix_t *m, const fours_t *p, float prior) {
  float w = prior * RCP(p->e + .14f); w *= w; m->w += w;
  for(int k = 0; k < 4; k++) { m->m[k].x += (p->a[k].x + p->b[k].x) * w; m->m[k].y += (p->a[k].y + p->b[k].y) * w; m->m[k].z += (p->a[k].z + p->b[k].z) * w; m->b[k].x += p->b[k].x * w; m->b[k].y += p->b[k].y * w; m->b[k].z += p->b[k].z * w; }
}
FN void between4(ARGS, int x, int y, int wide, int plain, rgb_t *o) {
  mix_t q; q.w = 0; for(int k = 0; k < 4; k++) q.m[k].x = q.m[k].y = q.m[k].z = q.b[k].x = q.b[k].y = q.b[k].z = 0;
  int m = 1 << SIDE, u = x + 1 - m / 2, v = y + 1 - m / 2, cx = u >> SIDE, cy = v >> SIDE, fx = u & (m - 1), fy = v & (m - 1), vx[4], vy[4], mx = m * m / 2, my = mx, share[4], stays = 0;
  for(int k = 0; k < 4; k++) { int a = clampi(cx + (k & 1), CW - 1), b = clampi(cy + (k >> 1), CH - 1); way_t c = CELL(a, b); stays |= STAYS(a, b); share[k] = (k & 1 ? fx : m - fx) * (k >> 1 ? fy : m - fy); vx[k] = c.x; vy[k] = c.y; mx += c.x * share[k]; my += c.y * share[k]; }
  int kx = mx >> (2 * SIDE), ky = my >> (2 * SIDE); fours_t s = both(PASS, x, y, 0, 0, wide); float first = s.e, best = first; add(&q, &s, stays ? 1.f : .05f);
  if(first > .02f && (kx | ky)) { fours_t p = both(PASS, x, y, kx, ky, wide); first = p.e; best = first < best ? first : best; add(&q, &p, 2.f); }
  if(first > .2f) {
    if(!plain) LOOP for(int k = 0; k < 4; k++) {
      if(vx[k] == kx && vy[k] == ky) continue;
      fours_t c = both(PASS, x, y, vx[k], vy[k], wide); add(&q, &c, (float)share[k] * (4 * RCP((float)(m * m)))); best = c.e < best ? c.e : best;
    }
  }
  float t = (best - NEWER) * (1 / (ALONE - NEWER)), i = RCP(q.w); t = t < 0 ? 0 : t > 1 ? 1 : t;
  for(int k = 0; k < 4; k++) {
    rgb_t a = {q.m[k].x * i * .5f, q.m[k].y * i * .5f, q.m[k].z * i * .5f}, b = {q.b[k].x * i, q.b[k].y * i, q.b[k].z * i};
    /* one that stands still at the edge of what is on top, next to some that do not */
    rgb_t z = {(s.a[k].x + s.b[k].x) * .5f, (s.a[k].y + s.b[k].y) * .5f, (s.a[k].z + s.b[k].z) * .5f}; if(stays && s.d[k] < .01f && far3(a, z) > .3f) a = b = z;
    o[k].x = a.x + (b.x - a.x) * t; o[k].y = a.y + (b.y - a.y) * t; o[k].z = a.z + (b.z - a.z) * t;
  }
}
