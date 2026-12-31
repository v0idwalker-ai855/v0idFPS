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
static int rate_like(uint32_t y) { return y == rate_of(whole(), 30) || y == rate_of(whole(), 60) || !y || y == rate_of(whole(), -1); }      /* 0 and below: not forced to any */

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

/* Where the game makes a time of its own: mov [rdi], 0 / mov eax, esi (its rate) / as a float / 1.0 / kept / divided. 1 = there once, and it can be changed */
static int make(int pid, uint64_t base) {
  static const uint8_t a[] = {0xc7, 0x07, 0, 0, 0, 0, 0x89, 0xf0, 0xc4, 0xe1, 0xfa, 0x2a, 0xc0, 0xc5, 0xfa, 0x10, 0x0d}, z[] = {0x89, 0x47, 0x04, 0xc5, 0xf2, 0x5e, 0xc0}; int n = 0;
  static const uint8_t sixty[8] = {0x31, 0xc0, 0x89, 0x07, 0xb0, 60, 0x66, 0x90};       /* xor eax, eax / mov [rdi], eax / mov al, 60 */
  maker = 0;
  for(int i = 0; i < nv; i++) { if(!in_game(&v[i], base) || !(v[i].prot & P_X) || !plat_code_open(pid, v[i].start)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop; s += PIECE) { size_t len = stop - s > PIECE + 32 ? PIECE + 32 : stop - s; if(plat_read(pid, s, b, len)) continue;
      for(size_t k = 0; k < PIECE && k + 28 <= len; k++) if(((b[k] == a[0] && !memcmp(b + k, a, 8)) || (b[k] == sixty[0] && !memcmp(b + k, sixty, 8))) && !memcmp(b + k + 8, a + 8, 9) && !memcmp(b + k + 21, z, 7)) { n++; maker = s + k; } } }
  if(n != 1) maker = 0;
  memcpy(made, a, 8); return n == 1;
}
static int make_at(int pid, int hz) {
  static const uint8_t sixty[8] = {0x31, 0xc0, 0x89, 0x07, 0xb0, 60, 0x66, 0x90}; uint8_t x[8]; const uint8_t *to = hz == 60 ? sixty : made;
  if(!maker || plat_read(pid, maker, x, 8) || (memcmp(x, sixty, 8) && memcmp(x, made, 8))) return 0;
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
        if(w < base || w >= end || w & 7 || (x != rate_of(0, 30) && x != rate_of(0, 60)) || !rate_like(y)) continue;       /* begins with its table of functions */
        if(strict) { uint32_t z[5]; memcpy(z, p + 0x34, 20); if(y != 30 || z[0] != 0x41200000 || z[1] != 0xbf800000 || z[2] != 0xffffffff || z[4] != 0x3f800000) continue; }
        int same = 0; for(int n = 0; n < k; n++) same |= c[n].q == q;
        if(same || k == 16) continue;
        c[k].slot = s + o; c[k].q = q; c[k].vt = w; c[k].forced = y == rate_of(whole(), 30) || y == rate_of(whole(), 60); c[k].sixty = x == rate_of(0, 60) && y == rate_of(whole(), 60); forced += c[k].forced; k++;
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
  held = 0; for(int i = 0; i < ns; i++) { uint64_t q = there(pid, i, &x, &y); if(!q || (x != rate_of(0, 30) && x != rate_of(0, 60)) || !rate_like(y)) continue;       /* not filled in yet */
    obj = q; n++; sixty += x == rate_of(0, 60) && y == rate_of(whole(), 60); }
  return !n ? 0 : sixty == n ? 2 : 1;
}

static int is_clock(const uint8_t *p) {      /* p: its rate. In front of it the settings and how it counts, behind it how long the last picture took and how fast time goes */
  uint32_t how, hz; double took, fast; memcpy(&how, p - 16, 4); memcpy(&hz, p, 4); memcpy(&took, p + 0x20, 8); memcpy(&fast, p + 0x30, 8);
  return how <= 4 && (hz == 30 || hz == 60) && took >= 0 && took < 10 && fast >= 0 && fast <= 4;
}
static int is_time(const uint8_t *p) {       /* p: its start. Steps so far, its rate, steps now, 0, 0 or 1, 1 / its rate, a rest, .. */
  uint32_t x[11]; float step, rest; memcpy(x, p, 44); if((x[1] != 30 && x[1] != 60) || x[2] > 8 || x[3] || x[4] > 1 || x[10] & 0xff || x[0] > 1u << 28) return 0;
  memcpy(&step, x + 5, 4); memcpy(&rest, x + 6, 4); float want = 1.f / (float)x[1]; return step > want * .999f && step < want * 1.001f && rest >= 0 && rest < 2;
}
/* In a running game: its clocks and its times, in all of its memory. Again until it is not 1 */
int frost_scan(int pid, const char *tid, int first) {
  static int i; static uint64_t from, all[SLOTS]; int k = 0; if(who != pid || !ns) return 2;
  if(first) { nv = plat_vmas(pid, v, 4096); i = 0; from = 0; n_clock = n_time = 0; uint32_t x, y; for(int c = 0; c < SLOTS; c++) all[c] = c < ns ? there(pid, c, &x, &y) : 0; }
  for(; i < nv; i++, from = 0) {
    if((v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    for(uint64_t s = from ? from : v[i].start; s < v[i].end; s += PIECE) {
      if(k++ >= 96) { from = s; return 1; }
      size_t len = v[i].end - s > sizeof(b) ? sizeof(b) : v[i].end - s; if(plat_read(pid, s, b, len)) continue;
      for(size_t o = 0; o < PIECE && o + 72 <= len; o += 8) {
        uint32_t h; memcpy(&h, b + o + 4, 4);
        if((h == 30 || h == 60) && n_time < 8 && is_time(b + o)) time_at[n_time++] = s + o;
        if(o >= 8) { uint64_t q; memcpy(&q, b + o, 8); if(q > 0x10000 && (q == all[0] || q == all[1] || q == all[2] || q == all[3]) && n_clock < 8 && is_clock(b + o + 8)) clock_at[n_clock++] = s + o + 8; }
      }
    }
  }
  plat_log("%s: Frostbite, %d clocks and %d times of the running game", tid, n_clock, n_time); return n_clock ? 3 : 2;
}
static void rates(int pid, int hz) {         /* those that are still what they were when they were found */
  uint32_t h = (uint32_t)hz; float step = 1.f / (float)hz; uint8_t p[72];
  for(int c = 0; c < n_time; c++) if(!plat_read(pid, time_at[c], p, 44) && is_time(p)) { plat_write_data(pid, time_at[c] + 4, &h, 4); plat_write_data(pid, time_at[c] + 20, &step, 4); }
  for(int c = 0; c < n_clock; c++) if(!plat_read(pid, clock_at[c] - 16, p, 72) && is_clock(p + 16)) plat_write_data(pid, clock_at[c], &h, 4);
}
/* How often its clock has counted: starts again with every level. 0 = not known */
uint32_t frost_count(int pid) { uint32_t n; return who == pid && n_clock && !plat_read(pid, clock_at[0] + 4, &n, 4) ? n : 0; }

/* All of them at 60 or back at 30. The engine writes its settings again now and then. 0 = they are gone, 1 = fine, 2 = not all of them are there yet */
int frost_free;            /* only for the builds that look into games: nothing is held */
int frost_hold(int pid, const char *tid, int hz, int all) {
  int did = 0, n = 0; if(who != pid || !ns) return 0;
  if(frost_free) return 1;
  const uint32_t f30 = rate_of(0, 30), f60 = rate_of(0, 60), f200 = rate_of(0, 200), r60 = rate_of(whole(), 60);
  if(hz == 60 && !make_at(pid, 60)) { plat_log("%s: Frostbite, where it makes its times cannot be changed", tid); return 0; }
  if(all && hz == 60) rates(pid, hz);
  for(int i = 0; i < ns; i++) {
    uint32_t x, y, z; uint64_t q = there(pid, i, &x, &y); if(!q) continue;
    n++; uint64_t am = q + (uint64_t)where[MAX], af = q + (uint64_t)where[FORCE], av = q + (uint64_t)where[VAR]; int var = where[VAR] > 0 && !plat_read(pid, av, &z, 4);
    if(x != f30 && x != f60) continue;                                              /* not filled in yet, or something else is wanted */
    if(hz == 60) {
      if(y != r60 && rate_like(y)) { was[i] = y; did += !plat_write_data(pid, af, &r60, 4); }         /* first: with only the other one the game would be too fast */
      if(var && z == f30) did += !plat_write_data(pid, av, &f200, 4);
      if(x == f30) did += !plat_write_data(pid, am, &f60, 4);
    } else {
      if(x == f60) did += !plat_write_data(pid, am, &f30, 4);
      if(var && z == f200) did += !plat_write_data(pid, av, &f30, 4);
      if(y == r60) { uint32_t w = rate_like(was[i]) && was[i] != r60 ? was[i] : rate_of(whole(), 30); did += !plat_write_data(pid, af, &w, 4); }
    }
  }
  if(hz != 60) { make_at(pid, 30); if(all) rates(pid, hz); }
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
