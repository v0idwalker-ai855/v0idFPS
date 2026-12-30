/* SPDX-License-Identifier: GPL-3.0-or-later
 * Games of the Frostbite engine (Need for Speed Rivals and others) keep 30 in
 * two settings of their own, GameTime.MaxSimFps and GameTime.ForceSimRate. On a
 * PC both at 60 make 60 pictures at the right speed, one alone does not. Nobody
 * has written down where they are in a console game, so this changes NOTHING: it
 * writes into the log what is needed to know that.
 *
 * What it looks for is how the engine describes its settings in PC games of 2013,
 * as FBTools by txt231 has it (Sdk/fb2013/FieldInfo.h; facts only, no code): for
 * each a row of 24 bytes, name *, uint16 flags, uint16 where in the object, 4
 * empty, type *. Whether console games have the same is what the log will tell. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "frostbite.h"
#define PIECE (1u << 20)
#define SLICE (64ull << 20)
#define MOST (3ull << 30)
enum { MAX, FORCE, CLASS, ENGINE, VAR, NAMES };
static const char *const names[NAMES] = {"MaxSimFps", "ForceSimRate", "GameTimeSettings", "Frostbite", "MaxVariableFps"};
static vma_t v[4096]; static uint8_t b[PIECE + 128];
static int who, nstr[NAMES], where[NAMES], rows[NAMES], found, nv; static uint64_t str[NAMES][8], end, next, done;

static int in_game(const vma_t *a, uint64_t base) { return a->start >= base && a->end <= end; }
static void hex(char *o, const uint8_t *p, int n) { for(int i = 0; i < n; i++) o += sprintf(o, i && !(i & 3) ? " %02x" : "%02x", p[i]); }

static int in_module(int pid, uint64_t base, const char *tid) {
  char m[256]; size_t w = 0; end = base;
  for(int i = 0; i < nv; i++) if(v[i].end > base) { if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break; end = v[i].end; }
  for(int turn = 0; turn < 2; turn++) for(int i = 0; i < nv; i++) {
    if(!in_game(&v[i], base) || !(v[i].prot & (P_R | P_X)) || ((v[i].prot & P_X) && (turn || !plat_code_open(pid, v[i].start)))) continue;
    for(uint64_t s = v[i].start; s < v[i].end; s += PIECE) {
      size_t len = v[i].end - s > PIECE + 32 ? PIECE + 32 : v[i].end - s; if(plat_read(pid, s, b, len)) continue;
      size_t stop = len > PIECE ? PIECE : len;
      if(!turn) {
       for(size_t k = 0; k < stop; k++) if(b[k] == 'M' || b[k] == 'F' || b[k] == 'G') for(int n = 0; n < NAMES; n++) {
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
          int like = !pad && at >= 8 && at < 0x400 && !(at & 3) && ty >= base && ty < end; char h[128]; hex(h, b + k, 32 <= (int)(len - k) ? 32 : 24);
          if(rows[n]++ < 4) plat_log("%s: Frostbite, %s is pointed at from +0x%llx: %s%s", tid, names[n], (unsigned long long)(s + k - base), h, like ? " (a row as expected)" : "");
          if(like) { if(where[n] && where[n] != at) where[n] = -1; else if(!where[n]) where[n] = at; }
        } }
    }
  }
  for(int n = 0; n < NAMES; n++) w += (size_t)snprintf(m + w, sizeof(m) - w, "%s %s %d times", n ? "," : "", names[n], nstr[n]);
  if(!nstr[MAX] && !nstr[FORCE] && !nstr[ENGINE]) { plat_log("%s: no sign of the Frostbite engine", tid); return 0; }
  plat_log("%s: Frostbite engine? Names in the game:%s", tid, m);
  if(where[MAX] <= 0 || where[FORCE] <= 0 || where[MAX] == where[FORCE]) { plat_log("%s: Frostbite, where the two settings are is not described as expected (%d, %d), nothing is changed", tid, where[MAX], where[FORCE]); return 0; }
  plat_log("%s: Frostbite, MaxSimFps at %d and ForceSimRate at %d of their object, looking for it", tid, where[MAX], where[FORCE]); return 1;
}

int frost_look(int pid, uint64_t base, const char *tid, int step) {
  if(!step || who != pid) {
    who = pid; memset(nstr, 0, sizeof(nstr)); memset(where, 0, sizeof(where)); memset(rows, 0, sizeof(rows)); found = 0; next = done = 0;
    nv = plat_vmas(pid, v, 4096); if(!base) return 2;
    return in_module(pid, base, tid) ? 1 : 2;
  }
  uint64_t did = 0; int a = where[MAX], c = where[FORCE], top = (a > c ? a : c) + 4;
  for(int i = 0; i < nv && did < SLICE; i++) {
    if(v[i].end <= next || (v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    for(uint64_t s = v[i].start > next ? v[i].start : next; s < v[i].end && did < SLICE; s += PIECE, did += PIECE) {
      static uint8_t d[PIECE + 0x400]; size_t len = v[i].end - s > sizeof(d) ? sizeof(d) : v[i].end - s; next = s + PIECE; if(plat_read(pid, s, d, len)) continue;
      for(size_t k = 0; k < PIECE && k + (size_t)top <= len; k += 8) {
        float x, y; memcpy(&x, d + k + a, 4); memcpy(&y, d + k + c, 4); if(x != 30.f || y != 30.f) continue;
        uint64_t q; memcpy(&q, d + k, 8); if(q < base || q >= end || q & 7) continue;       /* begins with its table of functions */
        if(found++ < 6) { char h[400]; hex(h, d + k, len - k < 128 ? (int)(len - k) : 128); plat_log("%s: Frostbite, both 30 at 0x%llx: %s", tid, (unsigned long long)(s + k), h); }
      }
    }
  }
  done += did;
  if(did >= SLICE && done < MOST) return 1;
  plat_log("%s: Frostbite, %d objects with both at 30 in %llu MB. Nothing was changed; please send this log", tid, found, (unsigned long long)done >> 20); return 2;
}
