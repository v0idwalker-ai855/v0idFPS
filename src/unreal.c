/* SPDX-License-Identifier: GPL-3.0-or-later
 * Unreal keeps every setting of the engine in one table, name and value, also
 * in finished games: a TMap<FString, IConsoleObject*>, that is, rows of
 *   char16 *name; int32 length, room; object *; int32 next, hash;
 * This finds the table in the running game (only data, no code), finds out
 * where its objects keep their value from settings whose usual values are
 * known, and holds a few of them. The value stands there twice: for the game's
 * thread and for the one that draws. */
#include <string.h>
#include "unreal.h"

#define CHUNK (256 * 1024)
#define SLICE (48u << 20)
#define ROW 32
#define RUN 8                       /* rows in line that make a table worth a look */
#define SIDE 8192                   /* rows looked at on each side of them */
typedef struct { uint64_t name; int32_t len, room; uint64_t obj; int32_t next, hash; } row_t;
_Static_assert(sizeof(row_t) == ROW, "layout");

enum { TO, UP, DOWN, NOT_BETWEEN, SCALE };  /* TO x; at least x; at most x; x if 0 < value < y; the resolution asked for */
static const struct { const char *name; int group, isf; float lo, hi; int rule; float x, y; } want[UE_VARS] = {
  {"t.MaxFPS", UE_LIMIT, 1, 0, 1000, NOT_BETWEEN, 0, 61},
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
static float target(int i, float a, int res, int full) {
  if(full && !i && a > 0 && a < 121) return 120;     /* t.MaxFPS */
  if(want[i].rule == SCALE) {                     /* 0 stands for "as the engine thinks", which is 100 */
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
    uint32_t held = bits_of(target(i, value(u->v[i].was, want[i].isf), res, on & UE_120), want[i].isf);
    if(u->v[i].on && x[0] == held && x[1] == held) continue;
    if(x[0] != x[1]) continue;                   /* on its way from one thread to the other */
    float a = value(x[0], want[i].isf); if(!(a >= want[i].lo && a <= want[i].hi)) { u->v[i].at = 0; continue; }     /* gone */
    if(!u->v[i].on || x[0] != u->v[i].put) u->v[i].was = x[0];       /* the game has set it since */
    y[0] = y[1] = bits_of(target(i, value(u->v[i].was, want[i].isf), res, on & UE_120), want[i].isf);
    if(y[0] != x[0] && plat_write_data(pid, u->v[i].at, y, 8)) continue;
    if(!u->v[i].on || y[0] != u->v[i].put) plat_log("  %s: %g, now %g", want[i].name, (double)a, (double)value(y[0], want[i].isf));
    u->v[i].put = y[0]; u->v[i].on = 1;
  }
}

int unreal_step(unreal_t *u, int pid, int on, uint64_t now) {
  if(u->state == UE_ON && on != u->want) u->next = 0;
  if(now < u->next) return u->state;
  if(u->state == UE_ON) { u->want = on; hold(u, pid, on); u->next = now + 500; return u->state; }
  if(u->state == UE_FAIL || !on) return u->state;
  if(!u->began) { u->began = now; u->state = UE_LOOK; u->next = now + 6000; return u->state; }        /* let it start */
  if(!u->pos) { u->read = 0; plat_log("looking for the engine's settings"); }
  int n = plat_vmas(pid, v, 4096), i = 0; uint64_t left = SLICE;
  while(i < n && v[i].end <= u->pos) i++;
  for(; i < n && left; i++) {
    if((v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t a = v[i].start > u->pos ? v[i].start : u->pos;
    for(; a < v[i].end && left; a += CHUNK) {
      size_t len = v[i].end - a > CHUNK + ROW * RUN ? CHUNK + ROW * RUN : v[i].end - a;
      left -= left < CHUNK ? left : CHUNK;
      if(len < ROW * RUN || plat_read(pid, a, buf, len)) continue;
      u->read += len;
      for(size_t k = 0; k + ROW * RUN <= len; k += 8) {
        int r = 0; while(r < RUN && is_row(buf + k + (size_t)r * ROW)) r++;
        if(r < RUN) continue;
        int got = take(u, pid, a + k, &v[i]);
        if(got > 0) { plat_log("engine settings found after %llu MB and %.1f s", (unsigned long long)u->read >> 20, (double)(plat_ms() - u->began - 6000) / 1000); u->state = UE_ON; u->next = 0; return u->state; }
        k += ROW * RUN - 8;
      }
    }
    u->pos = a < v[i].end ? a : v[i].end;
  }
  if(i < n || !left) { u->next = now + 5; return u->state; }
  u->pos = 0; plat_log("engine settings not found in %llu MB", (unsigned long long)u->read >> 20);
  if(++u->tries >= 3) u->state = UE_FAIL;
  u->next = now + 15000;
  return u->state;
}
