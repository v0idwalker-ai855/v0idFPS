/* SPDX-License-Identifier: GPL-3.0-or-later
 * Unreal keeps every setting of the engine in one table, name and value, also
 * in finished games: a TMap<FString, IConsoleObject*>, that is, rows of
 *   char16 *name; int32 length, room; object *; int32 next, hash;
 * This finds the table in the running game (only data, no code), finds out
 * where its objects keep their value from settings whose usual values are
 * known, and holds a few of them. The value stands there twice: for the game's
 * thread and for the one that draws. */
#include <string.h>
#include "game.h"
#include "unreal.h"

#define CHUNK (256 * 1024)
#define START 3000                  /* ms that a game gets before it is looked through */
#define SLICE (48u << 20)
#define ROW 32
#define RUN 8                       /* rows in line that make a table worth a look */
#define SIDE 8192                   /* rows looked at on each side of them */
typedef struct { uint64_t name; int32_t len, room; uint64_t obj; int32_t next, hash; } row_t;
_Static_assert(sizeof(row_t) == ROW, "layout");

enum { TO, UP, DOWN, NOT_BETWEEN, SCALE };  /* TO x; at least x; at most x; x if 0 < value < y; the resolution asked for */
static const struct { const char *name; int group, isf; float lo, hi; int rule; float x, y; } want[UE_VARS] = {
  {"t.MaxFPS", UE_LIMIT, 1, 0, 1000, UP, 62, 0},              /* see target() */
  {"rhi.SyncInterval", UE_LIMIT, 0, 0, 4, DOWN, 1, 0},
  {"r.Tonemapper.Sharpen", GFX_SHARP, 1, -1, 10, UP, 1, 0},
  {"r.ScreenPercentage", GFX_RES, 1, 0, 400, SCALE, 0, 0},
  {"r.SecondaryScreenPercentage.GameViewport", GFX_MORE, 1, 0, 400, NOT_BETWEEN, 100, 100},
  {"r.DynamicRes.OperationMode", GFX_MORE, 0, 0, 2, TO, 0, 0},
  {"r.MaxAnisotropy", GFX_TEX, 0, 0, 16, TO, 16, 0},
  {"r.MipMapLODBias", GFX_TEX, 1, -15, 15, DOWN, -0.5f, 0},
  {"r.Streaming.MipBias", GFX_TEX, 1, -15, 15, DOWN, 0, 0},
  {"r.MotionBlurQuality", GFX_BLUR, 0, 0, 4, TO, 0, 0},
  {"r.SceneColorFringeQuality", GFX_BLUR, 0, 0, 1, TO, 0, 0},
};
static const struct { const char *name; int isf; float lo, hi; } known[] = {
  {"r.ScreenPercentage", 1, 10, 400}, {"r.ViewDistanceScale", 1, 0.05f, 20}, {"r.MaxAnisotropy", 0, 1, 16}, {"r.Shadow.MaxResolution", 0, 64, 16384},
  {"r.Shadow.MaxCSMResolution", 0, 64, 16384}, {"r.Upscale.Quality", 0, 1, 6}, {"r.Streaming.PoolSize", 0, 16, 20000}, {"r.LightMaxDrawDistanceScale", 1, 0.05f, 10}};
#define NKNOWN (int)(sizeof(known) / sizeof(*known))

static vma_t v[4096];
/* What memory the game has. The system goes through all of it to answer, and where that is some GB it may take longer than everything else here: asked
 * for once at the beginning and every few seconds, not at every step. A piece that is gone meanwhile cannot be read, and that is all */
static int nv_, v_pid; static uint64_t v_at;
static int memory_of(int pid, int again) {
  uint64_t now = plat_ms(); if(again || pid != v_pid || now - v_at > 4000) { nv_ = plat_vmas(pid, v, 4096); v_pid = pid; v_at = plat_ms(); }
  return nv_;
}
static uint8_t buf[CHUNK + ROW * RUN + 64];
static uint8_t tab[2 * SIDE * ROW];

static int is_ptr(uint64_t p) { return p >= 0x10000 && p < 0x800000000000ull && !(p & 7); }
static int is_row(const uint8_t *p) {
  row_t r; int32_t len, room; memcpy(&len, p + 8, 4);       /* the cheap part first */ memcpy(&room, p + 12, 4);
  if(len < 2 || len > 128 || room < len || room > len + 64) return 0;
  memcpy(&r, p, ROW);
  return is_ptr(r.name) && is_ptr(r.obj) && r.next >= -1 && r.next < 65536 && r.hash >= 0 && r.hash < 65536;
}

/* The name of a row, in plain letters. */
static int name_of(int pid, const uint8_t *p, char out[132]) {
  row_t r; uint16_t w[128]; memcpy(&r, p, ROW);
  if(r.len < 2 || r.len > 128) return 0;       /* the game may have changed it since */
  if(plat_read(pid, r.name, w, (size_t)r.len * 2) || w[r.len - 1]) return 0;
  for(int i = 0; i < r.len - 1; i++) { if(w[i] < 33 || w[i] > 126) return 0; out[i] = (char)w[i]; }
  out[r.len - 1] = 0;
  return 1;
}
static int same(const char *a, const char *b) {       /* the engine does not tell capitals apart */
  for(; *a && *b; a++, b++) if((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != (*b >= 'A' && *b <= 'Z' ? *b + 32 : *b)) return 0;
  return *a == *b;
}
static float value(uint32_t bits, int isf) { float f; if(!isf) return (float)(int32_t)bits; memcpy(&f, &bits, 4); return f; }
static uint32_t bits_of(float x, int isf) { uint32_t b; int32_t i = (int32_t)x; if(isf) memcpy(&b, &x, 4); else memcpy(&b, &i, 4); return b; }

void unreal_reset(unreal_t *u) { memset(u, 0, sizeof(*u)); }

/* Is this the table? Then everything that is needed is taken from it. */
static int take(unreal_t *u, int pid, uint64_t at, const vma_t *m) {
  uint64_t from = at - m->start > SIDE * ROW ? at - SIDE * ROW : m->start + (at - m->start) % ROW, obj[UE_VARS] = {0}, kobj[NKNOWN] = {0};
  size_t len = m->end - from > sizeof(tab) ? sizeof(tab) : (size_t)(m->end - from), mid = (size_t)(at - from); char n[132];
  int good = 0, rows = 0;
  if(plat_read(pid, from, tab, len)) { from = at; mid = 0; len = m->end - at > CHUNK ? CHUNK : (size_t)(m->end - at); if(plat_read(pid, at, tab, len)) return 0; }
  for(int i = 0; i < RUN; i++) good += name_of(pid, tab + mid + (size_t)i * ROW, n);
  if(good < RUN - 2) return 0;
  for(int dir = 0; dir < 2; dir++) {
    int gap = 0;
    for(long k = dir ? (long)mid - ROW : (long)mid; k >= 0 && k + ROW <= (long)len && gap < 8; k += dir ? -ROW : ROW) {
      if(!is_row(tab + k) || !name_of(pid, tab + k, n)) { gap++; continue; }
      gap = 0; rows++;
      uint64_t o; memcpy(&o, tab + k + 16, 8);
      for(int i = 0; i < UE_VARS; i++) if(same(n, want[i].name)) obj[i] = o;
      for(int i = 0; i < NKNOWN; i++) if(same(n, known[i].name)) kobj[i] = o;
    }
  }
  int nk = 0, best = 0, off = 0, tie = 0; for(int i = 0; i < NKNOWN; i++) nk += !!kobj[i];
  if(nk < 3) return 0;
  uint32_t w[NKNOWN][48];
  for(int i = 0; i < NKNOWN; i++) if(kobj[i] && plat_read(pid, kobj[i], w[i], sizeof(w[i]))) kobj[i] = 0;
  for(int o = 4; o < 47; o++) {
    int votes = 0;
    for(int i = 0; i < NKNOWN; i++) if(kobj[i]) { float a = value(w[i][o], known[i].isf); votes += w[i][o] == w[i][o + 1] && a >= known[i].lo && a <= known[i].hi; }
    if(votes > best) { best = votes; off = o * 4; tie = 0; } else tie |= votes == best;
  }
  plat_log("engine settings: table of %d at 0x%llx, values at +0x%x (%d of %d agree)", rows, (unsigned long long)at, off, best, nk);
  if(best < 3 || tie) return -1;
  u->off = off;
  for(int i = 0; i < UE_VARS; i++) {
    uint32_t x[2]; if(!obj[i] || plat_read(pid, obj[i] + (uint64_t)off, x, 8)) continue;
    float a = value(x[0], want[i].isf);
    if(x[0] != x[1] || !(a >= want[i].lo && a <= want[i].hi)) { plat_log("  %s: 0x%x 0x%x, not used", want[i].name, x[0], x[1]); continue; }
    u->v[i].at = obj[i] + (uint64_t)off; plat_log("  %s: %g", want[i].name, (double)a);
  }
  return 1;
}

/* What a setting should be, given what the game wants. */
static float target(int i, float a, int res, int on) {
  /* t.MaxFPS. 0 is not "no limit": read in the code of one game, the engine has two more, a fixed frame rate and the range it smooths to, and only what
   * stands here goes before them. So a number a little above what the TV takes, for the TV to lead */
  if(!i && on & UE_30) return 30;                  /* it does not hold 60, and pictures in between are wanted: they need an even 30 */
  if(!i && a < 125) return on & UE_120 ? 125 : a < 62 ? 62 : a;
  if(want[i].rule == SCALE) {                     /* 0 stands for "as the engine thinks", which is 100 */
    if(res == RES_720) return 72000.f / 1080;          /* not of what the game has: these games hand over pictures of 1080 lines on a PS4 and on a PS4 Pro, and more than 100 there is drawn bigger and made smaller again */
    float b = (a > 0 ? a : 100) * (float)res / 100;
    return res > 100 ? (b < 100 ? 100 : b > 200 ? 200 : b) : b < 40 ? 40 : b;
  }
  switch(want[i].rule) {
    case UP: return a < want[i].x ? want[i].x : a;
    case DOWN: return a > want[i].x ? want[i].x : a;
    case NOT_BETWEEN: return a > 0 && a < want[i].y ? want[i].x : a;
    default: return want[i].x;
  }
}

static void hold(unreal_t *u, int pid, int on) {
  int res = on >> RES_SHIFT;
  if(res && res != 100) on |= GFX_RES | (res > 100 ? GFX_MORE : 0);
  for(int i = 0; i < UE_VARS; i++) if(u->v[i].at) {
    uint32_t x[2], y[2]; int w = !!(on & want[i].group);
    if((!w && !u->v[i].on) || plat_read(pid, u->v[i].at, x, 8)) continue;
    if(!w) { x[0] = x[1] = u->v[i].was; plat_write_data(pid, u->v[i].at, x, 8); u->v[i].on = 0; plat_log("  %s back at %g", want[i].name, (double)value(u->v[i].was, want[i].isf)); continue; }
    uint32_t held = bits_of(target(i, value(u->v[i].was, want[i].isf), res, on), want[i].isf);
    if(u->v[i].on && x[0] == held && x[1] == held) continue;
    if(x[0] != x[1]) continue;                   /* on its way from one thread to the other */
    float a = value(x[0], want[i].isf); if(!(a >= want[i].lo && a <= want[i].hi)) { u->v[i].at = 0; continue; }     /* gone */
    if(!u->v[i].on || x[0] != u->v[i].put) u->v[i].was = x[0];       /* the game has set it since */
    y[0] = y[1] = bits_of(target(i, value(u->v[i].was, want[i].isf), res, on), want[i].isf);
    if(y[0] != x[0] && plat_write_data(pid, u->v[i].at, y, 8)) continue;
    if(!u->v[i].on || y[0] != u->v[i].put) plat_log("  %s: %g, now %g", want[i].name, (double)a, (double)value(y[0], want[i].isf));
    u->v[i].put = y[0]; u->v[i].on = 1;
  }
}

/* The short way to the one setting that matters most. The program makes each setting with a call that is given the place of a variable and the name:
 *   lea reg, [the variable] / lea rsi, [the name] / ...
 * and behind that variable, 8 bytes on, is where the value stands, twice. So it is found in the code of the game alone. Going through all of its memory
 * took half a minute on a console, and with other games consoles went off while that was done: now it is only for who wants more than the frame rate */
typedef struct { uint32_t var, name; } pair_t;
#define PAIRS (1 << 17)
#define QPIECE (1u << 20)
static pair_t pairs[PAIRS]; static int npairs; static uint32_t names[8]; static int nnames; static uint8_t qbuf[QPIECE + 64];
static const char QNAME[] = "t.MaxFPS";
static int lea_rip(const uint8_t *p) { return (p[0] & 0xfb) == 0x48 && p[1] == 0x8d && (p[2] & 0xc7) == 5; }
static uint64_t lea_to(const uint8_t *p, uint64_t at) { int32_t d; memcpy(&d, p + 3, 4); return at + 7 + (uint64_t)(int64_t)d; }
static int in_data(int n, uint64_t a) { for(int i = 0; i < n; i++) if(a >= v[i].start && a < v[i].end) return (v[i].prot & (P_R | P_W | P_X)) == (P_R | P_W); return 0; }
static int quick(unreal_t *u, int pid) {
  int n = memory_of(pid, 0); uint64_t since = plat_ms();
  if(!u->q) {
    u->q = 1; npairs = nnames = 0; u->base = u->end = u->qpos = plat_module(pid, "eboot.bin"); if(!u->base) { u->q = 2; return 2; }
    for(int i = 0; i < n; i++) if(v[i].end > u->base) { if(v[i].start > u->end + 0x1000000 || v[i].start >= u->base + (1ull << 30)) break; u->end = v[i].end; }
    uint64_t top = plat_top(pid, u->base); if(top > u->base && top < u->end) u->end = top;
  }
  for(int i = 0; i < n; i++) {
    if(v[i].end <= u->qpos || v[i].start >= u->end || v[i].end <= u->base || (v[i].prot & P_W) || !(v[i].prot & P_R)) continue;
    uint64_t a = v[i].start > u->qpos ? v[i].start : u->qpos; int code = !!(v[i].prot & P_X);
    if(code && a == v[i].start && !plat_code_open(pid, a)) { u->qpos = v[i].end; continue; }
    while(a < v[i].end) {
      size_t len = v[i].end - a > sizeof(qbuf) ? sizeof(qbuf) : (size_t)(v[i].end - a), stop = len > QPIECE ? QPIECE : len;
      if(!plat_read(pid, a, qbuf, len)) for(size_t k = 0; k < stop; k++) {
        if(qbuf[k] == 't' && k + 2 * sizeof(QNAME) <= len && nnames < 8 && !qbuf[k + 1]) { size_t c = 0; while(c < sizeof(QNAME) && qbuf[k + 2 * c] == (uint8_t)QNAME[c] && !qbuf[k + 2 * c + 1]) c++; if(c == sizeof(QNAME)) names[nnames++] = (uint32_t)(a + k - u->base); }
        if(!code || k + 32 > len || !lea_rip(qbuf + k) || (qbuf[k] & 4) || qbuf[k + 2] != 0x35) continue;      /* lea rsi */
        uint64_t name = lea_to(qbuf + k, a + k); if(name < u->base || name >= u->end) continue;
        for(int o = -14; o <= 14 && npairs < PAIRS; o++) {
          if((int64_t)k + o < 0 || (o > -7 && o < 7) || !lea_rip(qbuf + k + o)) continue;
          uint64_t var = lea_to(qbuf + k + o, a + k + (uint64_t)(int64_t)o); if(var > u->base && var < u->end && !(var & 7)) pairs[npairs++] = (pair_t){(uint32_t)(var - u->base), (uint32_t)(name - u->base)};
        }
      }
      a = v[i].end - a > QPIECE ? a + QPIECE : v[i].end; u->qpos = a;
      if(plat_ms() - since > 150) return 1;
    }
  }
  u->q = 2; uint64_t found = 0; int k = 0;
  for(int i = 0; i < npairs; i++) for(int j = 0; j < nnames; j++) if(pairs[i].name == names[j]) {
    uint64_t var = u->base + pairs[i].var, p; uint32_t x[2];
    if(!in_data(n, var) || plat_read(pid, var + 8, &p, 8) || !is_ptr(p) || !in_data(n, p) || plat_read(pid, p, x, 8)) continue;
    float f = value(x[0], 1); if(x[0] != x[1] || !(f >= 0 && f <= 1000) || (f > 0 && f < 1) || p == found) continue;
    found = p; k++;
  }
  if(k != 1) { plat_log("engine settings: %s is named %d times in the code, %d places for its value", QNAME, nnames, k); return 2; }
  uint32_t x; plat_read(pid, found, &x, 4); u->v[0].at = found; u->near_ = 1; u->state = UE_ON; u->next = 0;
  plat_log("engine settings: %s is %g, found by the code alone in %.1f s", QNAME, (double)value(x, 1), (double)(plat_ms() - u->began - START) / 1000); return 3;
}

#define BY_CODE (UE_LIMIT | UE_120 | UE_30)
int unreal_step(unreal_t *u, int pid, int on, uint64_t now) {
  int more = (on & ~(BY_CODE | (0xffff << RES_SHIFT))) || (on >> RES_SHIFT && on >> RES_SHIFT != 100);
  if(u->near_ && more && u->state == UE_ON) { unreal_t was = *u; memset(u, 0, sizeof(*u)); u->began = was.began; u->state = UE_LOOK; u->q = 2; if(was.v[0].on) { uint32_t x[2] = {was.v[0].was, was.v[0].was}; plat_write_data(pid, was.v[0].at, x, 8); } }          /* the long way finds that one as well, and is to see what the game had */
  if(u->state == UE_ON && on != u->want) u->next = 0;
  if(now < u->next) return u->state;
  if(u->state == UE_ON) { u->want = on; hold(u, pid, on); u->next = now + 500; return u->state; }
  if(u->state == UE_FAIL || !on) return u->state;
  if(!u->began) { u->began = now; u->state = UE_LOOK; u->next = now + START; return u->state; }        /* let it start */
  if(u->q < 2 && !more) { int r = quick(u, pid); if(r != 3) u->next = now + 5; return u->state; }
  if(!u->pos) { u->read = 0; plat_log("looking for the engine's settings"); }
  /* Some memory of a game is read very slowly, perhaps that of the graphics chip: 55 MB took 32 s on a console, and everything else waited.
   * The settings should not be in there: such a piece is found out by a small read at its beginning, and left out. Only if they are nowhere else it is read after all, in small pieces */
  static uint64_t slow[256]; static int nslow; if(!u->pos) nslow = 0;
  const size_t step = u->tries ? CHUNK / 8 : CHUNK;
  int n = memory_of(pid, !u->pos), i = 0; uint64_t left = SLICE, since = plat_ms();
  while(i < n && v[i].end <= u->pos) i++;
  for(; i < n && left; i++) {
    if((v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t a = v[i].start > u->pos ? v[i].start : u->pos;
    if(!u->tries && v[i].end - v[i].start >= CHUNK) {
      int k = 0; while(k < nslow && slow[k] != v[i].start) k++;
      if(k == nslow && a == v[i].start) { int bad = 0; for(int q = 0; q < 2; q++) { uint64_t at = plat_ms(); if(plat_read(pid, a, buf, 32768)) break; bad += plat_ms() - at >= 4; } if(bad == 2 && nslow < 256) slow[nslow++] = a; }
      if(k < nslow) { u->pos = v[i].end; if(plat_ms() - since > 20) { i++; left = 0; break; } continue; }
    }
    for(; a < v[i].end && left; a += step) {
      size_t len = v[i].end - a > step + ROW * RUN ? step + ROW * RUN : v[i].end - a;
      left -= left < step ? left : step; if(plat_ms() - since > 20) left = 0;          /* some memory is read very slowly, and everything else waits for this */
      uint64_t at = plat_ms(); int bad = len < ROW * RUN || plat_read(pid, a, buf, len); at = plat_ms() - at; if(at > u->longest) u->longest = (uint32_t)at;
      if(bad) continue;
      u->read += len;
      for(size_t k = 0; k + ROW * RUN <= len; k += 8) {
        int r = 0; while(r < RUN && is_row(buf + k + (size_t)r * ROW)) r++;
        if(r < RUN) continue;
        int got = take(u, pid, a + k, &v[i]);
        if(got > 0) { plat_log("engine settings found after %llu MB and %.1f s, the longest read took %u ms, %d pieces left out", (unsigned long long)u->read >> 20, (double)(plat_ms() - u->began - START) / 1000, u->longest, nslow); u->state = UE_ON; u->next = 0; return u->state; }
        k += ROW * RUN - 8;
      }
    }
    u->pos = a < v[i].end ? a : v[i].end;
  }
  if(i < n || !left) { u->next = now + 5; return u->state; }
  u->pos = 0; plat_log("engine settings not found in %llu MB, %d pieces of memory left out", (unsigned long long)u->read >> 20, nslow);
  if(now - u->began < 20000) { u->next = now + 2000; return u->state; }          /* it may not have made them yet */
  if(++u->tries >= 3) u->state = UE_FAIL;
  u->next = now + 15000;
  return u->state;
}
