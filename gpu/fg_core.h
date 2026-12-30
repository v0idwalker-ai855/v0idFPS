/* SPDX-License-Identifier: GPL-3.0-or-later
 * A picture between two pictures, made from nothing but these two.
 *   G  how the world moves: smooth, one way for each 16 x 16 block, found on
 *      small pictures first, then closer and closer
 *   F  what moves in another way or stands still on top: an arm, a line of text.
 *      Looked for from the newer picture: whatever G does not explain there is
 *      searched in the old one, then put where it is half way. So nothing that is
 *      in both pictures can be missing in ours
 * The same lines run on the graphics chip (fg.c) and in the test (tests/fg.c).
 * Needs: TEX(which,x,y) a colour, smooth between pixels (+.5 is the middle of
 * one); GET, GET3, PUT, PUT2, TOP the memory in words, SAD and ALIGN for four
 * brightnesses in a word; SMALL before a loop that must stay
 * one; MIDDLE of three numbers; ROOT; PART = one through it; TIMES for
 * whole numbers under 2^23. Ways are half of the way from the old picture to the
 * newer one, in 1/16 of a pixel. */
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
#define AT_CUT (AT_F + 4 * NB)

/* 1: a block of the small pictures, brightness as the eye sees it: dark places have more steps */
FN void shrink(ARGS, int bx, int by) {
  SMALL for(int w = 0; w < 2; w++) {
    int e[4] = {0, 0, 0, 0};
    for(int j = 0; j < 4; j++) {
      unsigned row = 0;
      for(int i = 0; i < 4; i++) {
        float x = (float)(bx * 16 + i * 4), y = (float)(by * 16 + j * 4);
        rgb_t a = TEX(w, x + 1, y + 1), b = TEX(w, x + 3, y + 1), c = TEX(w, x + 1, y + 3), d = TEX(w, x + 3, y + 3);
        a.x += b.x + c.x + d.x; a.y += b.y + c.y + d.y; a.z += b.z + c.z + d.z;
        int v = (int)(ROOT(lum(a)) * 127.4f + .5f); row |= (unsigned)v << (i * 8); e[(j & 2) | i >> 1] += v;
      }
      PUT(AT_Q(w) + (by * 4 + j) * BW + bx, row);
    }
    for(int j = 0; j < 2; j++) PUT2((AT_E(w) + (by * 2 + j) * EP) * 2 + bx, (unsigned)((e[j * 2] + 2) >> 2 | (e[j * 2 + 1] + 2) >> 2 << 8));
  }
  for(int j = 0; j < 2; j++) for(int i = 0; i < 2; i++) PUT(AT_F + (by * 2 + j) * BW * 2 + bx * 2 + i, 0);
}

/* 2: roughly, in steps of 8 pixels, from a block of the newer picture: once for all around it (the world), once for itself */
#define RX 10
#define RY 6
FN void coarse(ARGS, int bx, int by) {
  unsigned best = ~0u, nbest = ~0u, k, nk, bl[8], br[8], bm[8];
  int x0 = bx * 2 - 3, y0 = by * 2 - 3, hi = AT_E(1) + EN - 8;
  for(int j = 0; j < 8; j++) {
    int o = clampi(AT_E(1) + clampi(y0 + j, BH * 2 - 1) * EP + (x0 >> 2), hi); tri_t t = GET3(o); unsigned s = (unsigned)x0 & 3;
    bl[j] = ALIGN(t.b, t.a, s); br[j] = ALIGN(t.c, t.b, s); bm[j] = ALIGN(br[j], bl[j], 2);
  }
  SMALL for(int dy = -RY; dy <= RY; dy++) {
    unsigned all[2 * RX + 1], in[2 * RX + 1];
    for(int i = 0; i < 2 * RX + 1; i++) all[i] = in[i] = 0;
    SMALL for(int j = 1; j < 7; j++) {
      int x = x0 - RX, o = clampi(clampi(y0 + j - dy, BH * 2 - 1) * EP + (x >> 2), EN - 8); unsigned s = (unsigned)x & 3, al[2 * RX + 5], r[7];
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
  PUT(AT_COARSE + by * BW + bx, (k % (2 * RX + 1)) | k / (2 * RX + 1) << 8 | (nk % (2 * RX + 1)) << 16 | nk / (2 * RX + 1) << 24);
}
/* steps of 8 pixels, 0 = the world, 1 = itself */
FN int rough_x(unsigned w, int n) { return RX - (int)(w >> (n * 16) & 255); }
FN int rough_y(unsigned w, int n) { return (int)(w >> (n * 16 + 8) & 255) - RY; }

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

/* 3: a block of the newer picture, in steps of 4 pixels: what it is itself */
FN void own(ARGS, int bx, int by) {
  int x = bx * 4 - 2, y = by * 4 - 2, kx = 0, ky = 0, ox = 0, oy = 0; unsigned best = ~0u;
  SMALL for(int k = 0; k < 16; k++) {
    int dx, dy; unsigned more = 0;
    if(k < 7) { unsigned c = GET(AT_COARSE + nb_at(PASS, bx, by, k == 1 ? -1 : k == 2, k == 3 ? -1 : k == 4)); int n = k < 5; dx = k == 6 ? 0 : rough_x(c, n) * 2; dy = k == 6 ? 0 : rough_y(c, n) * 2; more = k == 6 ? 0 : 30; }
    else { if(k == 7) { ox = kx; oy = ky; } dx = ox + (k - 7) % 3 - 1; dy = oy + (k - 7) / 3 - 1; }
    unsigned e = unlike(PASS, x - dx, y - dy, x, y) + more; int less = e < best; best = less ? e : best; kx = less ? dx : kx; ky = less ? dy : ky;
  }
  PUT(AT_B + by * BW + bx, way(kx * 32, ky * 32, 0));
}

/* 4: a block of the picture in between, in steps of 4 pixels: how the world moves there. Of the ways around it
 * the one that fits best and that the others share */
FN void world(ARGS, int bx, int by) {
  int x = bx * 4 - 2, y = by * 4 - 2, nx[9], ny[9], kx = 0, ky = 0, ox = 0, oy = 0; unsigned best = ~0u;
  for(int k = 0; k < 9; k++) { unsigned c = GET(AT_COARSE + nb_at(PASS, bx, by, (k % 3 - 1) * 2, (k / 3 - 1) * 2)); nx[k] = rough_x(c, 0) * 2; ny[k] = rough_y(c, 0) * 2; }
  unsigned was = GET(AT_G(1) + by * BW + bx); int wx = clampi(((way_x(was) + 16) >> 5) + 20, 40) - 20, wy = clampi(((way_y(was) + 16) >> 5) + 14, 28) - 14;
  SMALL for(int k = 0; k < 20; k++) {
    int dx = k < 10 ? wx : 0, dy = k < 10 ? wy : 0; unsigned e = 0;
    if(k < 11) {
      for(int i = 0; i < 9; i++) { dx = k == i ? nx[i] : dx; dy = k == i ? ny[i] : dy; }
      for(int i = 0; i < 9; i++) { int f = absi(dx - nx[i]) + absi(dy - ny[i]); e += (unsigned)(f > 6 ? 6 : f); }
      e *= 8;
    } else { if(k == 11) { ox = kx; oy = ky; best = ~0u; } dx = ox + (k - 11) % 3 - 1; dy = oy + (k - 11) / 3 - 1; e = k == 15 ? 0 : 20; }
    e += unlike(PASS, x - (dx >> 1), y - (dy >> 1), x + dx - (dx >> 1), y + dy - (dy >> 1)); int less = e < best; best = less ? e : best; kx = less ? dx : kx; ky = less ? dy : ky;
  }
  PUT(AT_G(0) + by * BW + bx, way(kx * 32, ky * 32, 0));
}

/* 5: the same on the real pictures, to 1/4 of a pixel, and how sure that is */
#define CAP .06f
typedef struct { float e, s, q; } fit_t;     /* how unlike; the sum of the brightnesses and of their squares */
FN fit_t fit(ARGS, float x, float y, int hx, int hy) {
  fit_t r = {0, 0, 0}; float dx = (float)hx * (1 / 16.f), dy = (float)hy * (1 / 16.f);
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) {
    float px = x - 9 + (float)i * 6, py = y - 9 + (float)j * 6, b = lum(TEX(1, px + dx, py + dy)), d = absf(lum(TEX(0, px - dx, py - dy)) - b);
    r.e += d < CAP ? d : CAP; r.s += b; r.q += b * b;
  }
  return r;
}
FN void closer(ARGS, int bx, int by) {
  float x = (float)(bx * 16 + 8), y = (float)(by * 16 + 8), best = 1e9f, real = 0, rough = 0; int hx = 0, hy = 0, ox = 0, oy = 0, nx[9], ny[9];
  for(int k = 0; k < 9; k++) { unsigned w = GET(AT_G(0) + nb_at(PASS, bx, by, k % 3 - 1, k / 3 - 1)); nx[k] = way_x(w); ny[k] = way_y(w); }
  SMALL for(int k = 0; k < 21; k += k < 7 ? 2 : 1) {
    int dx = 0, dy = 0; float more = 0;
    if(k < 9) {
      int f = 0; for(int i = 0; i < 9; i++) { dx = k == i ? nx[i] : dx; dy = k == i ? ny[i] : dy; }
      for(int i = 0; i < 9; i++) { int d = absi(dx - nx[i]) + absi(dy - ny[i]); f += d > 96 ? 96 : d; }
      more = (float)f * .0004f;
    } else { int i = (k - 9) & 3, s = 16 >> ((k - 9) >> 2); if(k == 9) best = real; if(!i) { ox = hx; oy = hy; } dx = ox + (i == 0 ? -s : i == 1 ? s : 0); dy = oy + (i == 2 ? -s : i == 3 ? s : 0); }
    fit_t r = fit(PASS, x, y, dx, dy); float e = r.e + more, v = r.q * 16 - r.s * r.s; int less = e < best; best = less ? e : best; real = less ? r.e : real; rough = less ? v : rough; hx = less ? dx : hx; hy = less ? dy : hy;
  }
  /* what is left must be little for how much there is to see, and three around it must go the same way. Quick to doubt, slow to trust again: that must not change to and fro */
  int same = 0; for(int i = 0; i < 9; i++) same += absi(hx - nx[i]) + absi(hy - ny[i]) < 48;
  int sure = (int)(unit((float)(same - 2) * .34f) * unit(2.5f - 5 * best * PART(ROOT(rough > 0 ? rough : 0) + .5f)) * 255), was = (int)(GET(AT_G(1) + by * BW + bx) >> 24) + 90; sure = sure < was ? sure : was > 255 ? 255 : was;
  PUT(AT_G(1) + by * BW + bx, way(hx, hy, sure));
}

/* 6: what the world does not explain in a cell of the newer picture. If it is found in the old one it is put half way */
FN float lone(ARGS, const float *b, float *d, float x, float y, float dx, float dy) {
  float e = 0, m = 0;
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) { int k = j * 4 + i; d[k] = absf(lum(TEX(0, x + (float)(i * 2 + 1) - dx, y + (float)(j * 2 + 1) - dy)) - b[k]); e += d[k]; m = d[k] > m ? d[k] : m; }
  return e * (1 / 16.f) + m * .25f;
}
FN void apart(ARGS, int cx, int cy) {
  float x = (float)(cx * 8), y = (float)(cy * 8), b[16], d[16], was[16]; int bx = cx >> 1, by = cy >> 1;
  unsigned g = GET(AT_G(1) + by * BW + bx); g = GET(AT_G(1) + clampi((cy * 8 + 4 - (way_y(g) >> 4)) >> 4, BH - 1) * BW + clampi((cx * 8 + 4 - (way_x(g) >> 4)) >> 4, BW - 1));
  int most = 16; unsigned own = g;            /* where two worlds meet: what the other one does not explain */
  for(int k = 0; k < 8; k++) { int d = k & 4 ? 3 : 1; unsigned o = GET(AT_G(1) + nb_at(PASS, bx, by, k & 2 ? 0 : k & 1 ? d : -d, k & 2 ? k & 1 ? d : -d : 0)); int f = absi(way_x(o) - way_x(own)) + absi(way_y(o) - way_y(own)), more = f > most; most = more ? f : most; g = more ? o : g; }
  for(int j = 0; j < 4; j++) for(int i = 0; i < 4; i++) b[j * 4 + i] = lum(TEX(1, x + (float)(i * 2 + 1), y + (float)(j * 2 + 1)));
  int gx = way_x(g), gy = way_y(g), hx = gx, hy = gy, ox = 0, oy = 0; float rest = 0, best = 1e9f;
  SMALL for(int k = -1; k < 15; k++) {                       /* as the world, standing still, as the blocks around it, and closer from there */
    int dx = gx, dy = gy;
    if(k == 0) dx = dy = 0; else if(k == 6) { dx = way_x(own); dy = way_y(own); } else if(k > 0 && k < 6) { unsigned w = GET(AT_B + nb_at(PASS, bx, by, k == 1 ? -1 : k == 2, k == 3 ? -1 : k == 4)); dx = way_x(w); dy = way_y(w); }
    else if(k > 6) { int i = (k - 7) & 3, s = 16 >> ((k - 7) >> 2); if(k == 7 && !(hx | hy)) break; if(!i) { ox = hx; oy = hy; } dx = ox + (i == 0 ? -s : i == 1 ? s : 0); dy = oy + (i == 2 ? -s : i == 3 ? s : 0); }
    float e = lone(PASS, b, d, x, y, (float)dx * .125f, (float)dy * .125f); if(k < 0) { rest = e; if(rest < .03f) return; for(int i = 0; i < 16; i++) was[i] = d[i]; continue; }
    if(!k) {                                   /* half of what the world does not explain stands still: a thin line or a letter on top of it */
      int off = 0, still = 0; for(int i = 0; i < 16; i++) { int o = was[i] > .08f; off += o; still += o & (d[i] < .02f); }
      if(still > 1 && still * 2 >= off) { hx = hy = 0; best = e < rest * .5f ? e : rest * .5f; break; }
    }
    e += k > 0 && k < 7 ? .012f : 0; int less = e < best; best = less ? e : best; hx = less ? dx : hx; hy = less ? dy : hy;
  }
  if(best > rest * .6f || absi(hx - gx) + absi(hy - gy) < 6) return;
  /* there, and where the world would be taken from below it in either picture. What stands still is in front of
   * all and comes first, then those places of it, then the same for what goes its own way, last what only goes
   * with one of two worlds */
  int gain = clampi((int)((rest - best) * 200), 63), plain = (hx | hy) && absi(hx - way_x(own)) + absi(hy - way_y(own)) < 32;
  SMALL for(int k = 0; k < (plain ? 1 : 3); k++) {
    int px = cx * 8 - ((k == 1 ? gx : k == 2 ? 2 * hx - gx : hx) >> 4), py = cy * 8 - ((k == 1 ? gy : k == 2 ? 2 * hy - gy : hy) >> 4); unsigned v = (unsigned)(plain ? 1 + (gain >> 2) : (k ? 32 : 96) + (hx | hy ? 0 : k ? 64 : 96) + gain) << 24 | way(hx, hy, 0);
    SMALL for(int j = (py - 2) >> 3; j <= (py + 9) >> 3; j++) SMALL for(int i = (px - 2) >> 3; i <= (px + 9) >> 3; i++)
      if(i >= 0 && j >= 0 && i < BW * 2 && j < BH * 2) TOP(AT_F + j * BW * 2 + i, v);
  }
}

/* 7: how sure, calmed: a lone block goes with those around it. The result is what the last step reads */
FN void calm(ARGS, int bx, int by) {
  int all = 0; unsigned w = GET(AT_G(1) + by * BW + bx);
  for(int k = 0; k < 9; k++) all += (int)(GET(AT_G(1) + nb_at(PASS, bx, by, k % 3 - 1, k / 3 - 1)) >> 24) * (k == 4 ? 2 : 1);
  PUT(AT_G(0) + by * BW + bx, (w & 0xffffff) | (unsigned)clampi(all * 3 / 10 - 250, 255) << 24);
}

/* 8: is this another scene, or a fade? Then nothing in between makes sense. 8 x 8 looks: hardly a way that is sure,
 * or all of it got brighter or darker */
#define LOST 54
FN int another(ARGS) {
  int bad = 0, m = 0;
  SMALL for(int k = 0; k < 64; k++) {
    int bx = ((k & 7) * 2 + 1) * BW / 16, by = ((k >> 3) * 2 + 1) * BH / 16; unsigned a = 0, b = 0;
    for(int j = 0; j < 4; j++) { int o = (by * 4 + j) * BW + bx; a = SAD(GET(AT_Q(0) + o), 0, a); b = SAD(GET(AT_Q(1) + o), 0, b); }
    bad += GET(AT_G(1) + by * BW + bx) >> 24 < 128; m += (int)a - (int)b;
  }
  return bad >= LOST || absi(m) > 64 * 16 * 24;
}

/* 9: a pixel */
FN rgb_t mixed(rgb_t a, rgb_t b, float t) { rgb_t o = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; return o; }
FN rgb_t middle3(rgb_t a, rgb_t b, rgb_t c) { rgb_t o = {MIDDLE(a.x, b.x, c.x), MIDDLE(a.y, b.y, c.y), MIDDLE(a.z, b.z, c.z)}; return o; }
/* cx, cy: its 8 x 8 cell, the same for all that are made at a time */
FN rgb_t between(ARGS, int px, int py, int cx, int cy) {
  int bx = (cx - 1) >> 1, by = (cy - 1) >> 1; int u = (px - 8 - bx * 16) * 2 + 1, v = (py - 8 - by * 16) * 2 + 1, uv = TIMES(u, v); float x = (float)px + .5f, y = (float)py + .5f;
  unsigned w[4]; for(int k = 0; k < 4; k++) w[k] = GETS(AT_G(0) + nb_at(PASS, bx, by, k & 1, k >> 1)); unsigned f = GETS(AT_F + cy * BW * 2 + cx);
  /* not sure of anything here, or all of it stands still: the newer picture, and nothing to work out */
  int all = 0, zero = f == 0; for(int k = 0; k < 4; k++) { all |= (int)(w[k] >> 24); zero &= !(w[k] & 0xffffff); }
  if(!all || zero) return TEX(1, x, y);
/* from the four around it, in 1/32 each way; what is the same for all 64 is worked out once */
#define FOUR(q) (float)(q(w[0]) * 1024 + TIMES((q(w[1]) - q(w[0])) * 32, u) + TIMES((q(w[2]) - q(w[0])) * 32, v) + TIMES(q(w[3]) - q(w[2]) - q(w[1]) + q(w[0]), uv))
#define SURE(w) (int)(w >> 24)
  unsigned n = w[(~cx & 1) + (~cy & 1) * 2]; for(int k = 0; k < 4; k++) w[k] = absi(way_x(w[k]) - way_x(n)) + absi(way_y(w[k]) - way_y(n)) > 40 ? n : w[k];          /* two worlds: not something between them */
  float gx = FOUR(way_x) * (1 / 16384.f), gy = FOUR(way_y) * (1 / 16384.f), sure = FOUR(SURE) * (1 / 261120.f);
  rgb_t a = TEX(0, x - gx, y - gy), b = TEX(1, x + gx, y + gy), o = mixed(a, b, .5f), now = o; float e = unit(far_(a, b) * 8 - 1);
  if(e > 0 || sure < .999f) now = TEX(1, x, y);
  float fx = (float)way_x(f) * (1 / 16.f), fy = (float)way_y(f) * (1 / 16.f);
  if(e > 0) {                                /* one of the two has something in front of it here: what stands still, or F. Then it is the other one */
    float a1 = far_(a, TEX(1, x - gx, y - gy)), b1 = far_(b, TEX(0, x + gx, y + gy));
    if(f & 0xffffff) { float a2 = far_(a, TEX(1, x - gx + 2 * fx, y - gy + 2 * fy)), b2 = far_(b, TEX(0, x + gx - 2 * fx, y + gy - 2 * fy)); a2 += .04f; b2 += .04f; a1 = a2 < a1 ? a2 : a1; b1 = b2 < b1 ? b2 : b1; }
    float t = (b1 - a1) * 2 * PART(a1 + b1 + .02f); rgb_t m = middle3(a, b, now);
    m = mixed(m, t > 0 ? b : a, unit(absf(t) - .8f)); o = mixed(o, m, e);
  }
  if(f) {
    rgb_t c = TEX(0, x - fx, y - fy), d = TEX(1, x + fx, y + fy);
    float n0 = far_(c, TEX(1, x - fx + 2 * gx, y - fy + 2 * gy)), n1 = far_(d, TEX(0, x + fx - 2 * gx, y + fy - 2 * gy)), n = n0 < n1 ? n0 : n1, q = far_(c, d), is = unit((n - q) * 16 - .5f);
    if(!(f & 0xffffff)) { float still = unit(2 - q * 32); is = is > still ? is : still; }
    o = mixed(o, mixed(c, d, .5f), is);
  }
  if(sure < .999f) o = mixed(now, o, sure);
  return o;
}
