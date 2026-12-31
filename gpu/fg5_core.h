/* SPDX-License-Identifier: GPL-3.0-or-later
 * A picture between two pictures, made from nothing but these two. For each 8 x 8
 * cell of the new picture the way things moved is looked for: which piece of the
 * old picture, so far to one side, looks like which piece of the new one, as far
 * to the other side. First on small pictures, then closer and closer.
 * The same lines run on the graphics chip (fg.c) and in the test (tests/fg.c).
 * Needs: PIX(which,x,y) a colour, SMALL(which,cx,cy) a brightness, WAY(cx,cy). */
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

/* how unlike the two pieces are, 4 x 4 looks over 16 x 16 pixels */
FN float unlike(ARGS, int x, int y, int dx, int dy) {
  float e = 0;
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
    int px = x - 6 + i * 4, py = y - 6 + j * 4;
    e += absf(at(PASS, 0, px - dx, py - dy) - at(PASS, 1, px + dx, py + dy));
  }
  return e + (float)(clampi(dx, 64) + clampi(-dx, 64) + clampi(dy, 64) + clampi(-dy, 64)) * .0015f;
}

/* 2: the way of a cell, half of it: from the middle to either picture */
FN way_t search(ARGS, int cx, int cy) {
  float best = 1e9f; int bx = 0, by = 0;
  for(int dy = -REACH; dy <= REACH; dy++) for(int dx = -REACH; dx <= REACH; dx++) {
    float e = (float)(dx * dx + dy * dy) * .0007f;
    for(int j = -2; j <= 2; j += 2) for(int i = -2; i <= 2; i += 2)
      e += absf(small(PASS, 0, cx + i - dx, cy + j - dy) - small(PASS, 1, cx + i + dx, cy + j + dy));
    int less = e < best; best = less ? e : best; bx = less ? dx : bx; by = less ? dy : by;
  }
  /* from there, and from standing still: whichever ends up closer */
  int x = cx * 8 + 4, y = cy * 8 + 4, rx = 0, ry = 0; float all = 1e9f;
  for(int from = 0; from < 2; from++) {
    int qx = from ? 0 : bx * 8, qy = from ? 0 : by * 8; float e0 = unlike(PASS, x, y, qx, qy);
    for(int s = from ? 1 : 4; s; s >>= 1) {
      int ox = qx, oy = qy;
      for(int j = -1; j <= 1; j++) for(int i = -1; i <= 1; i++) {
        float e = unlike(PASS, x, y, ox + i * s, oy + j * s);
        int less = e < e0; e0 = less ? e : e0; qx = less ? ox + i * s : qx; qy = less ? oy + j * s : qy;
      }
    }
    int less = e0 < all; all = less ? e0 : all; rx = less ? qx : rx; ry = less ? qy : ry;
  }
  way_t w = {rx, ry}; return w;
}

/* 3: a cell asks those around it. A way that fits here as well and that more of
 * them share is the better one; step is how far away it asks */
FN way_t agree(ARGS, int cx, int cy, int step) {
  way_t own = WAY(cx, cy), w = own; int x = cx * 8 + 4, y = cy * 8 + 4, sx = 0, sy = 0; float best = unlike(PASS, x, y, own.x, own.y) * 1.02f;
  for(int k = 0; k < 9; k++) {
    if(k == 4) continue;
    way_t o = WAY(clampi(cx + (k % 3 - 1) * step, CW - 1), clampi(cy + (k / 3 - 1) * step, CH - 1));
    float e = unlike(PASS, x, y, o.x, o.y); int less = e < best;
    best = less ? e : best; w.x = less ? o.x : w.x; w.y = less ? o.y : w.y; sx += o.x; sy += o.y;
  }
  /* and what they do on the whole, a pixel closer or further */
  sx = (sx + (sx < 0 ? -4 : 4)) / 8; sy = (sy + (sy < 0 ? -4 : 4)) / 8;
  float e = unlike(PASS, x, y, sx, sy); int less = e < best; w.x = less ? sx : w.x; w.y = less ? sy : w.y;
  return w;
}

FN float cross5(ARGS, int x, int y, int dx, int dy) {
  float e = 0;
  for(int k = 0; k < 5; k++) {
    int i = k == 1 ? -2 : k == 2 ? 2 : 0, j = k == 3 ? -2 : k == 4 ? 2 : 0;
    rgb_t a = PIX(0, clampi(x + i - dx, W - 1), clampi(y + j - dy, H - 1)), b = PIX(1, clampi(x + i + dx, W - 1), clampi(y + j + dy, H - 1));
    e += absf(a.x - b.x) + absf(a.y - b.y) + absf(a.z - b.z);
  }
  return e;
}

/* 4: is this another scene, or a fade? Then nothing in between makes sense.
 * 8 x 8 looks: most ways do not fit, or all of it got brighter or darker */
#ifndef SURE
#define SURE .5f
#define LOST 1.1f
#define BAD 1.6f
#define MANY 44
#endif
FN int another(ARGS) {
  int bad = 0; float m = 0;
  for(int j = 0; j < 8; j++) for(int i = 0; i < 8; i++) {
    int cx = (i * 2 + 1) * CW / 16, cy = (j * 2 + 1) * CH / 16; way_t w = WAY(cx, cy);
    bad += unlike(PASS, cx * 8 + 4, cy * 8 + 4, w.x, w.y) > BAD; m += small(PASS, 0, cx, cy) - small(PASS, 1, cx, cy);
  }
  return bad > MANY || absf(m) > 3.2f;
}

/* 5: a pixel. The way of the four cells around it if they agree, else the one of
 * them that fits best, or standing still: what stands still on top, like numbers
 * and bars, keeps standing still. Where nothing fits well it is the newer picture
 * as it is: a bit less smooth, but never a piece of somewhere else, which would flicker */
FN rgb_t between(ARGS, int x, int y) {
  rgb_t a = PIX(0, x, y), b = PIX(1, x, y), o = b;
  float same = absf(a.x - b.x) + absf(a.y - b.y) + absf(a.z - b.z), best = cross5(PASS, x, y, 0, 0) - .02f;
  best = same < .02f && best > .04f ? .04f : best;              /* the edge of something that stands still */
  if(best > 0) {
    int cx = (x - 4) >> 3, cy = (y - 4) >> 3, fx = (x - 4) & 7, fy = (y - 4) & 7, dx = 0, dy = 0;
    way_t w00 = WAY(clampi(cx, CW - 1), clampi(cy, CH - 1)), w10 = WAY(clampi(cx + 1, CW - 1), clampi(cy, CH - 1)), w01 = WAY(clampi(cx, CW - 1), clampi(cy + 1, CH - 1)), w11 = WAY(clampi(cx + 1, CW - 1), clampi(cy + 1, CH - 1));
    int mx = (w00.x * (8 - fx) + w10.x * fx) * (8 - fy) + (w01.x * (8 - fx) + w11.x * fx) * fy, my = (w00.y * (8 - fx) + w10.y * fx) * (8 - fy) + (w01.y * (8 - fx) + w11.y * fx) * fy;
    way_t near = fx < 4 ? (fy < 4 ? w00 : w01) : (fy < 4 ? w10 : w11), mid = {(mx + 32) >> 6, (my + 32) >> 6};
    float e = cross5(PASS, x, y, mid.x, mid.y); int less = e < best; best = less ? e : best; dx = less ? mid.x : dx; dy = less ? mid.y : dy;
    e = cross5(PASS, x, y, near.x, near.y); less = e < best; best = less ? e : best; dx = less ? near.x : dx; dy = less ? near.y : dy;
    a = PIX(0, clampi(x - dx, W - 1), clampi(y - dy, H - 1)); b = PIX(1, clampi(x + dx, W - 1), clampi(y + dy, H - 1));
  }
  float t = (best - SURE) * (1 / (LOST - SURE)); t = t < 0 ? 0 : t > 1 ? 1 : t;
  a.x = (a.x + b.x) * .5f; a.y = (a.y + b.y) * .5f; a.z = (a.z + b.z) * .5f;
  o.x = a.x + (o.x - a.x) * t; o.y = a.y + (o.y - a.y) * t; o.z = a.z + (o.z - a.z) * t;
  return o;
}

/* The lighter way, for games that leave little time: the small pictures are smaller still, a way is made exact once at
 * the end, and what is asked for every pixel above is asked once for four of them.
 * Needs: LOOK(which,x,y) a colour at full size, CELL(cx,cy) a way in whole pixels, SIDE what a cell measures as a power of two. */
#ifdef LOOK
FN float far3(rgb_t a, rgb_t b) { return absf(a.x - b.x) + absf(a.y - b.y) + absf(a.z - b.z); }
/* 3a: a way found on smaller pictures, a pixel at a time closer on the full ones. from: the first step */
FN way_t exact(ARGS, int cx, int cy, way_t w, int from) {
  int half = 1 << (SIDE - 1), x = (cx << SIDE) + half, y = (cy << SIDE) + half, gap = half >> 1, kx = w.x, ky = w.y; float best = 1e9f;
  for(int s = from; s; s >>= 1) {
    int ox = kx, oy = ky;
    LOOP for(int k = 0; k < 9; k++) {
      int qx = ox + (k % 3 - 1) * s, qy = oy + (k / 3 - 1) * s; float e = k == 4 ? -.02f : 0;
      LOOP for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
        int px = x + (2 * i - 3) * (gap >> 1), py = y + (2 * j - 3) * (gap >> 1);
        rgb_t a = LOOK(0, clampi(px - qx, FW - 1), clampi(py - qy, FH - 1)), b = LOOK(1, clampi(px + qx, FW - 1), clampi(py + qy, FH - 1)); e += absf(lum(a) - lum(b));
      }
      int less = e < best; best = less ? e : best; kx = less ? qx : kx; ky = less ? qy : ky;
    }
  }
  way_t r = {kx, ky}; return r;
}

typedef struct { rgb_t a[4], b[4]; float d[4], e; } fours_t;
/* four pixels and, if wide, four around them, on both sides of a way: how unlike, as cross5 counts it */
FN fours_t both(ARGS, int x, int y, int dx, int dy, int wide) {
  fours_t q; q.e = 0;
  for(int k = 0; k < 4; k++) {
    int i = x + (k & 1), j = y + (k >> 1); q.a[k] = LOOK(0, clampi(i - dx, FW - 1), clampi(j - dy, FH - 1)); q.b[k] = LOOK(1, clampi(i + dx, FW - 1), clampi(j + dy, FH - 1)); q.d[k] = far3(q.a[k], q.b[k]); q.e += q.d[k];
  }
  if(wide) {
    float e = 0; for(int k = 0; k < 4; k++) { int i = x + (k == 0 ? -2 : k == 1 ? 3 : k == 2), j = y + (k == 2 ? -2 : k == 3 ? 3 : k == 1); e += far3(LOOK(0, clampi(i - dx, FW - 1), clampi(j - dy, FH - 1)), LOOK(1, clampi(i + dx, FW - 1), clampi(j + dy, FH - 1))); }
    q.e = (q.e + e) * .5f;
  }
  q.e *= 1.25f; return q;
}
/* 5a: four pixels, x and y even */
FN void between4(ARGS, int x, int y, int wide, rgb_t *o) {
  fours_t s = both(PASS, x, y, 0, 0, wide), q = s; float best = s.e - .02f;
  if(best > 0) {
    int m = 1 << SIDE, u = x + 1 - m / 2, v = y + 1 - m / 2, cx = u >> SIDE, cy = v >> SIDE, fx = u & (m - 1), fy = v & (m - 1);
    way_t w00 = CELL(clampi(cx, CW - 1), clampi(cy, CH - 1)), w10 = CELL(clampi(cx + 1, CW - 1), clampi(cy, CH - 1)), w01 = CELL(clampi(cx, CW - 1), clampi(cy + 1, CH - 1)), w11 = CELL(clampi(cx + 1, CW - 1), clampi(cy + 1, CH - 1));
    int mx = (w00.x * (m - fx) + w10.x * fx) * (m - fy) + (w01.x * (m - fx) + w11.x * fx) * fy, my = (w00.y * (m - fx) + w10.y * fx) * (m - fy) + (w01.y * (m - fx) + w11.y * fx) * fy, r = m * m / 2;
    way_t near = fx < m / 2 ? (fy < m / 2 ? w00 : w01) : (fy < m / 2 ? w10 : w11), mid = {(mx + r) >> (2 * SIDE), (my + r) >> (2 * SIDE)}; int kx = mid.x, ky = mid.y;
    if(kx | ky) { fours_t p = both(PASS, x, y, kx, ky, wide); if(p.e < best) { best = p.e; q = p; } }
    if((near.x != kx || near.y != ky) && best > .1f) { fours_t p = both(PASS, x, y, near.x, near.y, wide); if(p.e < best) { best = p.e; q = p; } }
  }
  float t = (best - SURE) * (1 / (LOST - SURE)); t = t < 0 ? 0 : t > 1 ? 1 : t;
  for(int k = 0; k < 4; k++) {
    int still = s.d[k] < .02f && best > .04f; float n = still ? 0 : t; rgb_t a = still ? s.a[k] : q.a[k], b = still ? s.b[k] : q.b[k];      /* the edge of something that stands still */
    a.x = (a.x + b.x) * .5f; a.y = (a.y + b.y) * .5f; a.z = (a.z + b.z) * .5f;
    o[k].x = a.x + (s.b[k].x - a.x) * n; o[k].y = a.y + (s.b[k].y - a.y) * n; o[k].z = a.z + (s.b[k].z - a.z) * n;
  }
}
#endif
