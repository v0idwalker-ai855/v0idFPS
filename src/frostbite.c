/* SPDX-License-Identifier: GPL-3.0-or-later
 * Games of the Frostbite engine keep 30 in
 * two settings of their own, GameTime.MaxSimFps and GameTime.ForceSimRate. On a
 * PC both at 60 make 60 pictures at the right speed, one alone does not. The
 * engine sets them to 30 again when a level is loaded, so they have to be held.
 *
 * What it looks for is how the engine describes its settings in PC games of 2013,
 * as FBTools by txt231 has it (Sdk/fb2013/FieldInfo.h; facts only, no code): for
 * each a row of 24 bytes, name *, uint16 flags, uint16 where in the object, 4
 * empty, type *. Only data is changed, never code.
 *
 * There is more than one object like that in a game. Seen in a real one: the first
 * is only what was loaded from a file, and changing it does nothing. The one that
 * the engine goes by is the one that a variable of the game itself points to. So
 * that variable is looked for, not the object, and it is at the same place in every
 * start of a game.
 *
 * MaxSimFps is read at every picture. How long a step of the game is comes from
 * three other places that keep a number of their own: its clocks (made once, from
 * ForceSimRate), and one time for the player's side and one for the world, both made
 * again for every level with a rate that the settings have no say in. All of them
 * have to agree, or the game runs twice as fast. So where such a time is made it is
 * given 60 (one place in the code, found by what it looks like), and in a running
 * game all that are there are looked for and changed together.
 * VariableSimTickTimeEnable is left alone: with it a level never finished loading. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "frostbite.h"
#define PIECE (1u << 20)
enum { MAX, FORCE, CLASS, ENGINE, VAR, TICK, NAMES };
static const char *const names[NAMES] = {"MaxSimFps", "ForceSimRate", "GameTimeSettings", "Frostbite", "MaxVariableFps", "VariableSimTickTimeEnable"};
static vma_t v[4096]; static uint8_t b[PIECE + 128];
static int hidden, who, nstr[NAMES], where[NAMES], rows[NAMES], nv; static uint64_t str[NAMES][8], end;

static uint64_t row_at;                    /* where MaxSimFps is described */
static uint64_t type[NAMES];               /* what kind of number it is */
static int in_game(const vma_t *a, uint64_t base) { return a->start >= base && a->start < end; }
static void hex(char *o, const uint8_t *p, int n) { for(int i = 0; i < n; i++) o += sprintf(o, i && !(i & 3) ? " %02x" : "%02x", p[i]); }

static int in_module(int pid, uint64_t base, const char *tid) {
  char m[256]; size_t w = 0; end = base; hidden = 0;
  for(int i = 0; i < nv; i++) if(v[i].end > base) { if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break; end = v[i].end; }
  { uint64_t top = plat_top(pid, base); if(top > base && top < end) end = top; }       /* not its heap, which may begin right there */
  for(int turn = 0; turn < 2; turn++) for(int i = 0; i < nv; i++) {
    if(!in_game(&v[i], base) || !(v[i].prot & (P_R | P_X))) continue;
    if(v[i].prot & P_X) { if(turn) continue; if(!plat_code_open(pid, v[i].start)) { hidden = 1; continue; } }
    uint64_t stop_at = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop_at; s += PIECE) {
      size_t len = stop_at - s > PIECE + 32 ? PIECE + 32 : stop_at - s; if(plat_read(pid, s, b, len)) continue;
      size_t stop = len > PIECE ? PIECE : len;
      if(!turn) {
       for(size_t k = 0; k < stop; k++) if(b[k] == 'M' || b[k] == 'F' || b[k] == 'G' || b[k] == 'V') for(int n = 0; n < NAMES; n++) {
        size_t l = strlen(names[n]); if(k + l >= len || memcmp(b + k, names[n], l)) continue;
        if(n != ENGINE && (b[k + l] || (k && b[k - 1] && b[k - 1] != '.'))) continue;
        if(nstr[n] < 8) str[n][nstr[n]] = s + k;
        nstr[n]++;
       }
       continue;
      }
      for(size_t k = 0; k < stop && k + 24 <= len; k += 8) {
        uint64_t q; memcpy(&q, b + k, 8); if(q < base || q >= end) continue;
        for(int n = 0; n < NAMES; n++) for(int j = 0; j < nstr[n] && j < 8; j++) if(q == str[n][j]) {
          uint16_t fl, at; uint32_t pad; uint64_t ty; memcpy(&fl, b + k + 8, 2); memcpy(&at, b + k + 10, 2); memcpy(&pad, b + k + 12, 4); memcpy(&ty, b + k + 16, 8);
          int like = !pad && at >= 8 && at < 0x400 && (n == TICK || !(at & 3)) && ty >= base && ty < end; char h[128]; hex(h, b + k, 32 <= (int)(len - k) ? 32 : 24);
          if(rows[n]++ < 4) plat_log("%s: Frostbite, %s is pointed at from +0x%llx: %s%s", tid, names[n], (unsigned long long)(s + k - base), h, like ? " (a row as expected)" : "");
          if(like) { type[n] = ty; if(n == MAX) row_at = s + k; if(where[n] && where[n] != at) where[n] = -1; else if(!where[n]) where[n] = at; }
        } }
    }
  }
  for(int n = 0; n < NAMES; n++) w += (size_t)snprintf(m + w, sizeof(m) - w, "%s %s %d times", n ? "," : "", names[n], nstr[n]);
  if(!nstr[MAX] && !nstr[FORCE] && !nstr[ENGINE]) { plat_log("%s: %s", tid, hidden ? "its texts are with its code, which cannot be read: whether it is a Frostbite game is not known" : "no sign of the Frostbite engine"); return 0; }
  plat_log("%s: Frostbite engine? Names in the game:%s", tid, m);
  if(where[MAX] <= 0 || where[FORCE] <= 0 || where[MAX] == where[FORCE]) { plat_log("%s: Frostbite, where the two settings are is not described as expected (%d, %d), nothing is changed", tid, where[MAX], where[FORCE]); return 0; }
  plat_log("%s: Frostbite, MaxSimFps at %d and ForceSimRate at %d of their object", tid, where[MAX], where[FORCE]); return 1;
}

static uint64_t obj, vt, slots[SLOTS]; static int held, named, ns, n_clock, n_time; static uint64_t clock_at[8], time_at[8], maker; static uint32_t was[SLOTS]; static uint8_t made[8];
/* ForceSimRate is a whole number in the one console game seen so far, and MaxSimFps is not */
static uint32_t rate_of(int whole, int n) { uint32_t u = (uint32_t)n; float x = (float)n; if(!whole) memcpy(&u, &x, 4); return u; }
static int whole(void) { return type[FORCE] != type[MAX]; }
static int ours(int w, uint32_t y) { for(int n = 60; n <= 120; n += 10) if(y == rate_of(w, n)) return n; return 0; }          /* what we set: 60 to 120, in tens */
static int a_rate(uint32_t h) { return h == 30 || (h >= 60 && h <= 120 && h % 10 == 0); }
static int rate_like(uint32_t y) { return y == rate_of(whole(), 30) || ours(whole(), y) || !y || y == rate_of(whole(), -1); }      /* 0 and below: not forced to any */

/* 1 = its names say so, 2 = no, 3 = they cannot be read */
int frost_is(int pid, uint64_t base, const char *tid) {
  who = pid; memset(nstr, 0, sizeof(nstr)); memset(where, 0, sizeof(where)); memset(rows, 0, sizeof(rows)); memset(type, 0, sizeof(type)); obj = row_at = 0; ns = held = 0;
  nv = plat_vmas(pid, v, 4096); if(!base) return 2;
  named = in_module(pid, base, tid);
  return nstr[MAX] || nstr[FORCE] || nstr[ENGINE] ? 1 : hidden ? 3 : 2;
}

static int heap(uint64_t q, uint64_t base) {       /* memory of the game that is not part of it */
  static int last; if(q & 7 || (q >= base && q < end)) return 0;
  if(last < nv && q >= v[last].start && q < v[last].end) return (v[last].prot & (P_R | P_W | P_X)) == (P_R | P_W);
  int a = 0, z = nv; while(a < z) { int m = (a + z) / 2; if(v[m].end <= q) a = m + 1; else z = m; }
  if(a >= nv || q < v[a].start) return 0;
  last = a; return (v[a].prot & (P_R | P_W | P_X)) == (P_R | P_W);
}

static const uint8_t fast[8] = {0x31, 0xc0, 0x89, 0x07, 0xb0, 60, 0x66, 0x90};       /* xor eax, eax / mov [rdi], eax / mov al, 60 or 120 */
static int is_fast(const uint8_t *x) { return !memcmp(x, fast, 5) && x[5] >= 60 && x[5] <= 120 && !memcmp(x + 6, fast + 6, 2); }
/* Where the game makes a time of its own: mov [rdi], 0 / mov eax, esi (its rate) / as a float / 1.0 / kept / divided. 1 = there once, and it can be changed */
static int make(int pid, uint64_t base) {
  static const uint8_t a[] = {0xc7, 0x07, 0, 0, 0, 0, 0x89, 0xf0, 0xc4, 0xe1, 0xfa, 0x2a, 0xc0, 0xc5, 0xfa, 0x10, 0x0d}, z[] = {0x89, 0x47, 0x04, 0xc5, 0xf2, 0x5e, 0xc0}; int n = 0;
  maker = 0;
  for(int i = 0; i < nv; i++) { if(!in_game(&v[i], base) || !(v[i].prot & P_X) || !plat_code_open(pid, v[i].start)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop; s += PIECE) { size_t len = stop - s > PIECE + 32 ? PIECE + 32 : stop - s; if(plat_read(pid, s, b, len)) continue;
      for(size_t k = 0; k < PIECE && k + 28 <= len; k++) if(((b[k] == a[0] && !memcmp(b + k, a, 8)) || (b[k] == fast[0] && is_fast(b + k))) && !memcmp(b + k + 8, a + 8, 9) && !memcmp(b + k + 21, z, 7)) { n++; maker = s + k; } } }
  if(n != 1) maker = 0;
  memcpy(made, a, 8); return n == 1;
}
static int make_at(int pid, int hz) {
  uint8_t x[8], f[8]; memcpy(f, fast, 8); f[5] = (uint8_t)hz; const uint8_t *to = hz >= 60 ? f : made;
  if(!maker || plat_read(pid, maker, x, 8) || (!is_fast(x) && memcmp(x, made, 8))) return 0;
  return !memcmp(x, to, 8) || !plat_write_code(pid, maker, to, 8);
}

/* After frost_is: which variables of the game point to its settings? Seen in a real game: the ones it goes by, and one with what they are at first, of the
 * same kind (the same table of functions). Both are taken, the second does no harm. 0 = none, or different kinds, 1 = kept in h, 2 = kept, and at 60 already */
int frost_find(int pid, uint64_t base, const char *tid, frost_t *h) {
  static int said; static struct { uint64_t slot, q, vt; int forced, sixty; } c[16]; int k = 0, forced = 0, kinds = 0;
  if(who != pid) return 0;
  nv = plat_vmas(pid, v, 4096); int strict = !named; obj = 0; ns = 0; for(int n = 0; n < SLOTS; n++) was[n] = rate_of(whole(), 30);
  if(!make(pid, base)) { if(said != pid) { said = pid; plat_log("%s: Frostbite, where it makes its times is not as expected, or cannot be read: nothing is changed", tid); } return -1; }
  if(strict) {              /* no names to go by: only an object that has all of what the settings of a real game have, at the same places */
    if(!hidden) return 0;
    where[MAX] = 0x28; where[FORCE] = 0x2c; where[VAR] = 0x30; where[TICK] = 0x4e; type[MAX] = 1; type[FORCE] = 2;
  }
  int a = where[MAX], cc = where[FORCE]; size_t top = (size_t)(a > cc ? a : cc) + 4; if(strict) top = 0x50;
  uint64_t before = 0; int looked = 0;
  for(int i = 0; i < nv; i++) {
    if(!in_game(&v[i], base) || (v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop; s += PIECE) {
      static uint8_t d[PIECE]; size_t len = stop - s > PIECE ? PIECE : stop - s; if(plat_read(pid, s, d, len)) continue;
      for(size_t o = 0; o + 8 <= len && looked < 400000; o += 8) {
        uint64_t q, w; uint8_t p[0x408]; uint32_t x, y; memcpy(&q, d + o, 8); if(q < 0x10000 || q == before || !heap(q, base)) continue;
        before = q; looked++; if(plat_read(pid, q, p, top)) continue;
        memcpy(&w, p, 8); memcpy(&x, p + a, 4); memcpy(&y, p + cc, 4);
        if(w < base || w >= end || w & 7 || (x != rate_of(0, 30) && !ours(0, x)) || !rate_like(y)) continue;       /* begins with its table of functions */
        if(strict) { uint32_t z[5]; memcpy(z, p + 0x34, 20); if(y != 30 || z[0] != 0x41200000 || z[1] != 0xbf800000 || z[2] != 0xffffffff || z[4] != 0x3f800000) continue; }
        int same = 0; for(int n = 0; n < k; n++) same |= c[n].q == q;
        if(same || k == 16) continue;
        c[k].slot = s + o; c[k].q = q; c[k].vt = w; c[k].forced = y == rate_of(whole(), 30) || ours(whole(), y); c[k].sixty = ours(0, x) && ours(whole(), y); forced += c[k].forced; k++;
      }
    }
  }
  /* those that force a rate are the ones, if there are any; without, there has to be a single one */
  int sixty = 1, used = 0; memset(h, 0, sizeof(*h));
  for(int n = 0; n < k; n++) if(!forced || c[n].forced) { if(!used) h->vt = c[n].vt; else kinds += c[n].vt != h->vt; if(used < SLOTS) h->slot[used] = c[n].slot - base; used++; sixty &= c[n].sixty; }
  if(said != pid || used) for(int n = 0; n < k && n < 6 && said != pid; n++) { char m[300]; uint8_t p[96]; if(plat_read(pid, c[n].q, p, 96)) continue; hex(m, p, 96); plat_log("%s: Frostbite, the game's variable at +0x%llx points to settings at 0x%llx: %s", tid, (unsigned long long)(c[n].slot - base), (unsigned long long)c[n].q, m); }
  if(!used || kinds || used > SLOTS || (!forced && used > 1)) { if(said != pid && k) { said = pid; plat_log("%s: Frostbite, %d settings that the game may go by, %d of another kind. Nothing was changed; please send this log", tid, used, kinds); } memset(h, 0, sizeof(*h)); return 0; }
  said = pid; vt = h->vt; for(ns = 0; ns < used; ns++) { slots[ns] = base + h->slot[ns]; } h->n = used; h->vt -= base; obj = c[k - 1].q;
  h->maker = maker - base; h->max = a; h->force = cc; h->whole = whole(); h->var = where[VAR] > 0 ? where[VAR] : -1; h->tick = where[TICK] > 0 ? where[TICK] : -1;
  return 1 + sixty;
}

/* The one that a variable points to now, 0 = none yet */
static uint64_t there(int pid, int i, uint32_t *x, uint32_t *y) {
  uint64_t q, w; if(plat_read(pid, slots[i], &q, 8) || q < 0x10000 || q & 7 || plat_read(pid, q, &w, 8) || w != vt) return 0;
  return plat_read(pid, q + (uint64_t)where[MAX], x, 4) || plat_read(pid, q + (uint64_t)where[FORCE], y, 4) ? 0 : q;
}

/* At a start, with what an earlier one has shown: 0 = not there yet, 1 = there, 2 = there and at 60 already */
int frost_early(int pid, uint64_t base, const frost_t *h) {
  uint32_t x, y; int n = 0, sixty = 0; if(!base || !h->vt || h->n < 1 || h->n > SLOTS) return 0;
  who = pid; named = 0; row_at = 0; type[MAX] = 1; type[FORCE] = h->whole ? 2 : 1; where[MAX] = h->max; where[FORCE] = h->force; where[VAR] = h->var; where[TICK] = h->tick;
  vt = base + h->vt; ns = h->n; for(int i = 0; i < ns; i++) slots[i] = base + h->slot[i];
  static const uint8_t first[8] = {0xc7, 0x07, 0, 0, 0, 0, 0x89, 0xf0}; memcpy(made, first, 8); maker = base + h->maker; n_clock = n_time = 0; for(int i = 0; i < SLOTS; i++) was[i] = rate_of(whole(), 30);
  held = 0; for(int i = 0; i < ns; i++) { uint64_t q = there(pid, i, &x, &y); if(!q || (x != rate_of(0, 30) && !ours(0, x)) || !rate_like(y)) continue;       /* not filled in yet */
    obj = q; n++; sixty += ours(0, x) && ours(whole(), y); }
  return !n ? 0 : sixty == n ? 2 : 1;
}

uint64_t frost_hint[2];
static int is_clock(const uint8_t *p) {      /* p: its rate. In front of it the settings and how it counts, behind it how long the last picture took and how fast time goes */
  uint32_t how, hz; double took, fast; memcpy(&how, p - 16, 4); memcpy(&hz, p, 4); memcpy(&took, p + 0x20, 8); memcpy(&fast, p + 0x30, 8);
  return how <= 4 && a_rate(hz) && took >= 0 && took < 10 && fast >= 0 && fast <= 4;
}
static int is_time(const uint8_t *p) {       /* p: its start. Steps so far, its rate, steps now, 0, 0 or 1, 1 / its rate, a rest, .. */
  uint32_t x[11]; float step, rest; memcpy(x, p, 44); if(!a_rate(x[1]) || x[2] > 8 || x[3] || x[4] > 1 || x[10] & 0xff || x[0] > 1u << 28) return 0;
  memcpy(&step, x + 5, 4); memcpy(&rest, x + 6, 4); float want = 1.f / (float)x[1]; return step > want * .999f && step < want * 1.001f && rest >= 0 && rest < 2;
}
static void look_in(uint64_t s, size_t len, const uint64_t *all) {
  for(size_t o = 0; o < PIECE && o + 72 <= len; o += 8) {
    uint32_t h; memcpy(&h, b + o + 4, 4);
    if(a_rate(h) && n_time < 8 && is_time(b + o)) { int k = 0; while(k < n_time && time_at[k] != s + o) k++; if(k == n_time) time_at[n_time++] = s + o; }
    if(o >= 8) { uint64_t q; memcpy(&q, b + o, 8); if(q > 0x10000 && (q == all[0] || q == all[1] || q == all[2] || q == all[3]) && n_clock < 8 && is_clock(b + o + 8)) { int k = 0; while(k < n_clock && clock_at[k] != s + o + 8) k++; if(k == n_clock) clock_at[n_clock++] = s + o + 8; } }
  }
}
static void found(const char *tid, int near_) {
  plat_log("%s: Frostbite, %d clocks and %d times of the running game%s", tid, n_clock, n_time, near_ ? ", near where they were or its settings" : "");
  for(int c = 0; c < n_clock + n_time && c < 6; c++) plat_log("%s: Frostbite, %s at 0x%llx", tid, c < n_clock ? "a clock" : "a time", (unsigned long long)(c < n_clock ? clock_at[c] : time_at[c - n_clock]));
  if(n_clock && n_time) { frost_hint[0] = clock_at[0]; frost_hint[1] = time_at[0]; if(frost_hint[1] && frost_hint[1] < frost_hint[0]) { uint64_t x = frost_hint[0]; frost_hint[0] = frost_hint[1]; frost_hint[1] = x; } }
}
/* In a running game: its clocks and its times, in all of its memory. Again until it is not 1 */
int frost_scan(int pid, const char *tid, int first) {
  static int i, hint; static uint64_t from, all[SLOTS]; int k = 0; if(who != pid || !ns) return 2;
  if(first) { nv = plat_vmas(pid, v, 4096); i = 0; from = 0; hint = 0; n_clock = n_time = 0; uint32_t x, y; for(int c = 0; c < SLOTS; c++) all[c] = c < ns ? there(pid, c, &x, &y) : 0; }
  /* all of its memory takes half a minute. Mostly it gets the same places at each start, so the surroundings of where they were come first, and then those of its settings,
   * which come from the same heap */
  if(!hint) {
    static uint64_t did[6]; int nd = 0; hint = 1;
    for(int w = 0; w < 2 + SLOTS && (!n_clock || (w < 2 && !n_time)); w++) {
      uint64_t at = (w < 2 ? frost_hint[w] : all[w - 2]) & ~0xfffffull; int wide = w < 2 ? 32 : 128, near_ = 0; if(!at) continue;
      for(int k = 0; k < nd; k++) near_ |= (at > did[k] ? at - did[k] : did[k] - at) < (uint64_t)wide * PIECE / 2;
      if(near_) continue;
      did[nd++] = at;
      for(int k = -wide; k < wide; k++) { uint64_t s = at + (uint64_t)((int64_t)k * (int64_t)PIECE); if(!plat_read(pid, s, b, PIECE)) look_in(s, PIECE, all); }
    }
    if(n_clock) { found(tid, 1); return n_time ? 3 : 4; }          /* 4: what there is can be changed, and the rest is looked for everywhere */
  }
  for(; i < nv; i++, from = 0) {
    if((v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    for(uint64_t s = from ? from : v[i].start; s < v[i].end; s += PIECE) {
      if(k++ >= 96) { from = s; return 1; }
      size_t len = v[i].end - s > sizeof(b) ? sizeof(b) : v[i].end - s; if(plat_read(pid, s, b, len)) continue;
      look_in(s, len, all);
    }
  }
  found(tid, 0); return n_clock ? 3 : 2;
}
static void rates(int pid, int hz) {         /* those that are still what they were when they were found */
  uint32_t h = (uint32_t)hz; float step = 1.f / (float)hz; uint8_t p[72];
  for(int c = 0; c < n_time; c++) if(!plat_read(pid, time_at[c], p, 44) && is_time(p)) { plat_write_data(pid, time_at[c] + 4, &h, 4); plat_write_data(pid, time_at[c] + 20, &step, 4); }
  for(int c = 0; c < n_clock; c++) if(!plat_read(pid, clock_at[c] - 16, p, 72) && is_clock(p + 16)) plat_write_data(pid, clock_at[c], &h, 4);
}
/* How often its clock has counted: starts again with every level. 0 = not known */
uint32_t frost_count(int pid) { uint32_t n; return who == pid && n_clock && !plat_read(pid, clock_at[0] + 4, &n, 4) ? n : 0; }

/* How long ago a figure has to have been moved before it is moved again: six times, for six distances, each a multiple of the first, .02 s. At 30 pictures a second
 * that is never longer than a picture, so those nearby are moved in every one. At 60 it is, and then whoever sits in a car is moved in every other picture while
 * the car is moved in each. So they get shorter as the pictures do, and half of that: whoever drives is further from the eye than the first distance, and the next two
 * times have to be shorter than a picture as well. Seen on a console: with the first alone the driver still trembled a little. The object is known by those numbers alone, and only they are changed. */
#define FIGS 6
static uint64_t fig_at[8]; static int fig_n, fig_pid, fig_hz; static float fig_was;
static int fig_like(const float *f) {
  if(!(f[0] > .0015f && f[0] < .05f)) return 0;
  for(int i = 1; i < FIGS; i++) if(!(f[i] > f[0] * (float)(i + 1) * .99f && f[i] < f[0] * (float)(i + 1) * 1.01f)) return 0;
  for(int i = FIGS; i < 2 * FIGS; i++) if(!(f[i] >= .5f && f[i] < 2000) || (i > FIGS && f[i] <= f[i - 1])) return 0;
  return 1;
}
static void figures(int pid, const char *tid, int hz) {
  float f[2 * FIGS], to = hz < 60 ? fig_was : fig_was * 15.f / (float)hz; int did = 0; if(!fig_n || fig_pid != pid) return;
  for(int c = 0; c < fig_n; c++) {
    if(plat_read(pid, fig_at[c], f, sizeof(f)) || !fig_like(f) || (f[0] > to * .999f && f[0] < to * 1.001f)) continue;
    for(int i = 0; i < FIGS; i++) f[i] = to * (float)(i + 1);
    did += !plat_write_data(pid, fig_at[c], f, FIGS * 4);
  }
  if(did && fig_hz != hz) { fig_hz = hz; plat_log("%s: Frostbite, those nearby are moved again after %.2f ms (%d of %d)", tid, (double)to * 1000, did, fig_n); }
}
/* A variable of the game points to one with what such settings are at first. The ones that the engine goes by were loaded later and lie where all of its settings do: of the
 * same kind, so with the same table of functions */
static int copies(int pid, uint64_t first, uint64_t table, uint64_t *at, int max) {
  uint64_t did[SLOTS + 1]; int nd = 0, n = 0; uint32_t x, y;
  for(int w = 0; w <= ns && w < SLOTS + 1; w++) {
    uint64_t mid = (w < ns ? there(pid, w, &x, &y) : first) & ~0xfffffull; int near_ = 0; if(!mid) continue;
    for(int k = 0; k < nd; k++) near_ |= (mid > did[k] ? mid - did[k] : did[k] - mid) < 32ull * PIECE;
    if(near_) continue;
    did[nd++] = mid;
    for(int k = -64; k < 64; k++) { uint64_t s = mid + (uint64_t)((int64_t)k * (int64_t)PIECE); if(plat_read(pid, s, b, PIECE)) continue;
      for(size_t o = 0; o < PIECE; o += 8) { uint64_t q; memcpy(&q, b + o, 8); if(q != table) continue;
        int same = 0; for(int i = 0; i < n; i++) same |= at[i] == s + o;
        if(!same && n < max) at[n++] = s + o; } }
  }
  return n;
}
/* 1 = known */
int frost_figures(int pid, uint64_t base, const char *tid, int hz) {
  static uint8_t d[PIECE]; uint64_t before = 0, t0 = plat_ms(), first = 0, table = 0, all[32]; int looked = 0, off = 0, was_n = fig_pid == pid ? fig_n : 0; if(who != pid || !base) return 1;
  if(fig_pid != pid) fig_hz = 0;
  fig_pid = pid; fig_n = 0; nv = plat_vmas(pid, v, 4096); uint64_t top = plat_top(pid, base); if(top > base) end = top; else if(end <= base) return 1;
  for(int i = 0; i < nv && !first; i++) {
    if(!in_game(&v[i], base) || (v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop && !first; s += PIECE) { size_t len = stop - s > PIECE ? PIECE : stop - s; if(plat_read(pid, s, d, len)) continue;
      for(size_t o = 0; o + 8 <= len && looked < 60000 && !first; o += 8) {
        uint64_t q, t; uint8_t p[0xa0]; memcpy(&q, d + o, 8); if(q < 0x10000 || q == before || !heap(q, base)) continue;
        before = q; looked++; if(plat_read(pid, q, p, sizeof(p))) continue;
        memcpy(&t, p, 8); if(t < base || t >= end || t & 7) continue;
        for(int k = 0x10; k + 8 * FIGS <= (int)sizeof(p); k += 4) { float f[2 * FIGS]; memcpy(f, p + k, sizeof(f)); if(!fig_like(f)) continue;
          first = q; table = t; off = k; fig_was = f[0]; for(int n = 60; n <= 120; n += 10) if(f[0] * (float)n / 15.f > .01999f && f[0] * (float)n / 15.f < .02001f) fig_was = .02f;          /* an earlier copy of this program */
          break; }
      } } }
  if(!first) { if(!was_n) plat_log("%s: Frostbite, how often its figures are moved was not found, %d ms", tid, (int)(plat_ms() - t0)); return 0; }
  fig_at[fig_n++] = first + (uint64_t)off; int n = copies(pid, first, table, all, 32);
  for(int i = 0; i < n && fig_n < 8; i++) { float f[2 * FIGS]; if(all[i] != first && !plat_read(pid, all[i] + (uint64_t)off, f, sizeof(f)) && fig_like(f)) fig_at[fig_n++] = all[i] + (uint64_t)off; }
  if(fig_n != was_n) { fig_hz = 0; plat_log("%s: Frostbite, how often its figures are moved: %d places, %d ms", tid, fig_n, (int)(plat_ms() - t0)); for(int i = 0; i < fig_n; i++) plat_log("%s: Frostbite, one at 0x%llx", tid, (unsigned long long)fig_at[i]); }
  figures(pid, tid, hz); return 1;
}
/* What kind of thing an object is, by name: the first functions of its table include one that only says where its kind is described, and that begins with the name */
static uint64_t kind_at;                   /* where that is described */
static int kind_of(int pid, uint64_t base, uint64_t table, char nm[64]) {
  uint64_t f[4]; if(plat_read(pid, table, f, sizeof(f))) return 0;
  for(int i = 0; i < 4; i++) {
    uint8_t k[24]; uint64_t a, n; if(f[i] < base || f[i] >= end || plat_read(pid, f[i], k, sizeof(k))) continue;
    for(int o = 0; o < 12; o++) if(k[o] == 0x48 && (k[o + 1] == 0x8d || k[o + 1] == 0x8b) && k[o + 2] == 0x05) {
      int32_t d; memcpy(&d, k + o + 3, 4); a = f[i] + (uint64_t)o + 7 + (uint64_t)(int64_t)d; if(a < base || a >= end) break;
      if(k[o + 1] == 0x8b && plat_read(pid, a, &a, 8)) break;
      for(int deep = 0; deep < 2; deep++) { if(plat_read(pid, a, &n, 8) || n < base || n >= end) break; memset(nm, 0, 64); if(plat_read(pid, n, nm, 63)) break;
        int l = 0; while(l < 63 && ((nm[l] >= 'A' && nm[l] <= 'Z') || (nm[l] >= 'a' && nm[l] <= 'z') || (nm[l] >= '0' && nm[l] <= '9') || nm[l] == '_')) l++;
        if(l > 3 && !nm[l] && nm[0] >= 'A' && nm[0] <= 'Z') { kind_at = a; return 1; }
        a = n; }
      break;
    }
  }
  return 0;
}
static int row_like(int pid, uint64_t base, uint64_t a, char nm[64], uint16_t *off) {
  uint8_t e[24]; uint64_t n, ty; uint32_t pad; if(plat_read(pid, a, e, 24)) return 0;
  memcpy(&n, e, 8); memcpy(off, e + 10, 2); memcpy(&pad, e + 12, 4); memcpy(&ty, e + 16, 8); if(n < base || n >= end || pad || ty < base || ty >= end || *off < 8 || *off >= 0x800) return 0;
  memset(nm, 0, 64); if(plat_read(pid, n, nm, 63)) return 0;
  int l = 0; while(l < 63 && ((nm[l] >= 'A' && nm[l] <= 'Z') || (nm[l] >= 'a' && nm[l] <= 'z') || (nm[l] >= '0' && nm[l] <= '9') || nm[l] == '_')) l++;
  return l > 1 && !nm[l];
}
/* Something the engine can be told by name, whatever the game and wherever it has it: which object of its settings, and which part of it. Here whether a step of its
 * animations may take as long as the picture does. It is off, as at 30 that is the same. With more pictures whoever drives was drawn beside the seat now and then. Seen on a
 * console: with it on that is over */
static uint64_t tick_at[8]; static int tick_n, tick_pid, tick_off; static const char TICK_KIND[] = "AntSettings", TICK_NAME[] = "AllowVariableTickLength";
static void ticks(int pid, const char *tid, int on) {
  int did = 0; if(tick_pid != pid) return;
  for(int i = 0; i < tick_n; i++) { uint8_t x, to = (uint8_t)on; if(!plat_read(pid, tick_at[i] + (uint64_t)tick_off, &x, 1) && x == !on) did += !plat_write_data(pid, tick_at[i] + (uint64_t)tick_off, &to, 1); }
  if(did) plat_log("%s: Frostbite, %s is %s now in %d of %d", tid, TICK_NAME, on ? "on" : "off", did, tick_n);
}
/* 1 = known */
int frost_ticks(int pid, uint64_t base, const char *tid) {
  static uint8_t d[PIECE]; static uint64_t seen[4096]; int ks = 0, looked = 0, off = 0, was_n = tick_pid == pid ? tick_n : 0; uint64_t before = 0, first = 0, table = 0, all[16], t0 = plat_ms(); char nm[64]; if(who != pid || !base) return 1;
  tick_pid = pid; tick_n = 0; nv = plat_vmas(pid, v, 4096); uint64_t top = plat_top(pid, base); if(top > base) end = top; else if(end <= base) return 1;
  for(int i = 0; i < nv && !first; i++) {
    if(!in_game(&v[i], base) || (v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop && !first; s += PIECE) { size_t len = stop - s > PIECE ? PIECE : stop - s; if(plat_read(pid, s, d, len)) continue;
      for(size_t o = 0; o + 8 <= len && looked < 60000 && !first; o += 8) {
        uint64_t q, t; int k = 0; memcpy(&q, d + o, 8); if(q < 0x10000 || q == before || !heap(q, base)) continue;
        before = q; looked++; if(plat_read(pid, q, &t, 8) || t < base || t >= end || t & 7) continue;
        while(k < ks && seen[k] != t) k++;
        if(k < ks) continue;
        if(ks < 4096) seen[ks++] = t;
        if(!kind_of(pid, base, t, nm) || strcmp(nm, TICK_KIND)) continue;
        uint64_t w[16], a = 0; uint16_t at; if(plat_read(pid, kind_at, w, sizeof(w))) continue;
        for(int n = 1; n < 16 && !a; n++) if(w[n] >= base && w[n] < end && !(w[n] & 7) && row_like(pid, base, w[n], nm, &at)) a = w[n];
        for(int n = 0; a && n < 120 && row_like(pid, base, a, nm, &at); a += 24, n++) if(!strcmp(nm, TICK_NAME)) { first = q; table = t; off = at; break; }
      } } }
  if(!first) { if(!was_n) plat_log("%s: Frostbite, no %s, %d ms", tid, TICK_NAME, (int)(plat_ms() - t0)); return 0; }
  tick_off = off; int n = copies(pid, first, table, all, 15); all[n++] = first;
  for(int i = 0; i < n && tick_n < 8; i++) { uint8_t x; int same = 0; for(int c = 0; c < tick_n; c++) same |= tick_at[c] == all[i]; if(!same && !plat_read(pid, all[i] + (uint64_t)off, &x, 1) && x < 2) tick_at[tick_n++] = all[i]; }
  if(tick_n != was_n) plat_log("%s: Frostbite, %s at +0x%x in %d places, %d ms", tid, TICK_NAME, off, tick_n, (int)(plat_ms() - t0));
  ticks(pid, tid, 1); return 1;
}


/* All of them at 60, 70, .. 120, or back at 30. The engine writes its settings again now and then. 0 = they are gone, 1 = fine, 2 = not all of them are there yet */
int frost_free;            /* only for the builds that look into games: nothing is held */
int frost_hold(int pid, const char *tid, int hz, int all) {
  int did = 0, n = 0; if(who != pid || !ns) return 0;
  if(frost_free) return 1;
  figures(pid, tid, hz); ticks(pid, tid, hz >= 60);
  const uint32_t f30 = rate_of(0, 30), fup = rate_of(0, hz), f200 = rate_of(0, 200), rup = rate_of(whole(), hz);
  if(hz >= 60 && !make_at(pid, hz)) { plat_log("%s: Frostbite, where it makes its times cannot be changed", tid); return 0; }
  if(all && hz >= 60) rates(pid, hz);
  for(int i = 0; i < ns; i++) {
    uint32_t x, y, z; uint64_t q = there(pid, i, &x, &y); if(!q) continue;
    n++; uint64_t am = q + (uint64_t)where[MAX], af = q + (uint64_t)where[FORCE], av = q + (uint64_t)where[VAR]; int var = where[VAR] > 0 && !plat_read(pid, av, &z, 4);
    if(x != f30 && !ours(0, x)) continue;                                              /* not filled in yet, or something else is wanted */
    if(hz >= 60) {
      if(ours(0, x) > hz) { did += !plat_write_data(pid, am, &fup, 4); x = fup; }        /* down: the other way round */
      if(y != rup && rate_like(y)) { if(!ours(whole(), y)) was[i] = y; did += !plat_write_data(pid, af, &rup, 4); }         /* first: with only the other one the game would be too fast */
      if(var && z == f30) did += !plat_write_data(pid, av, &f200, 4);
      if(x != fup) did += !plat_write_data(pid, am, &fup, 4);
    } else {
      if(x != f30) did += !plat_write_data(pid, am, &f30, 4);
      if(var && z == f200) did += !plat_write_data(pid, av, &f30, 4);
      if(ours(whole(), y)) { uint32_t w = rate_like(was[i]) && !ours(whole(), was[i]) ? was[i] : rate_of(whole(), 30); did += !plat_write_data(pid, af, &w, 4); }
    }
  }
  if(hz < 60) { make_at(pid, 30); if(all) rates(pid, hz); }
  if(!n) { if(held) plat_log("%s: Frostbite, its settings are gone", tid); held = 0; return 0; }
  if(did) { if(held != hz + n) plat_log("%s: Frostbite, its own limit is %d now (%d of %d)", tid, hz, n, ns); else plat_log("%s: Frostbite, the game had set its limit again, %d", tid, hz); }
  held = hz + n; return n == ns ? 1 : 2;
}

/* For the log, once: all the settings of this object by name */
void frost_tell(int pid, uint64_t base, const char *tid) {
  uint8_t o[256]; if(!obj || !row_at || plat_read(pid, obj, o, sizeof(o))) return;
  uint64_t a = row_at; uint8_t e[24]; uint64_t q; char m[480], nm[64]; size_t w = 0; m[0] = 0;
  for(int back = 0; back < 40 && !plat_read(pid, a - 24, e, 24); back++) { memcpy(&q, e, 8); if(q < base || q >= end || plat_read(pid, q, nm, 1) || nm[0] < 'A' || nm[0] > 'Z') break; a -= 24; }
  for(int i = 0; i < 60 && !plat_read(pid, a, e, 24); i++, a += 24) {
    uint16_t off; uint32_t x; memcpy(&q, e, 8); memcpy(&off, e + 10, 2); memset(nm, 0, sizeof(nm)); if(q < base || q >= end || plat_read(pid, q, nm, sizeof(nm) - 1) || nm[0] < 'A' || nm[0] > 'Z' || off > sizeof(o) - 4) break;
    memcpy(&x, o + off, 4); int k = snprintf(m + w, sizeof(m) - w, " %.40s +0x%x=%x", nm, off, x); w += (size_t)(k < 0 ? 0 : k);
    if(w > 380) { plat_log("%s: Frostbite:%s", tid, m); w = 0; m[0] = 0; }
    if(!strcmp(nm, "GameTimeSettings")) break;
  }
  if(w) plat_log("%s: Frostbite:%s", tid, m);
}
