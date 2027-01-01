/* SPDX-License-Identifier: GPL-3.0-or-later
 * One engine, in many games of several years, has one object that leads the whole
 * game, and that object tells the engine's own tools the name of each of its
 * settings and where it is kept: the frames a second it has, the most it may
 * have, how long a picture took. The names are in the game as it is sold.
 *
 * Read in the code of one game and seen on a real console: for each picture it
 * waits until (time since the last one * frames a second it is built for) is as
 * much as (that / the most it may have), and what the game goes by is the time
 * that was really measured. So with a higher "most it may have" it shows more
 * pictures and keeps its speed by itself: 30 to 60 and to 120 in a running game.
 * Nothing in its code is changed, one number of four bytes in its memory is.
 *
 * Nothing here is an address of one game, nor a list of games or versions: where a
 * setting is, is read from the code that tells its name. The object is the one
 * that a variable of the game points to, that begins with a table of the game's
 * own, and that says 30 or 60 there and shows about as many. If it is not exactly
 * one, nothing is changed. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "named.h"
#define PIECE (1u << 20)
#define OVER 256
#define SLICE 12
#define FAR 0x1000
enum { MAXFPS, ACTUAL, NAMES };
static const char *const name[NAMES] = {"mMaxFps", "mActualFps"};
static vma_t v[4096]; static uint8_t b[PIECE + OVER];
static int who, nv, at, pass, n[NAMES], regs[NAMES], off[NAMES], said, tries; static uint64_t base_, end, pos, str[NAMES], obj, vt; static float own, set_to;

static int none(const char *tid, const char *why) { plat_log("%s: %s: nothing is changed", tid, why); return 2; }
static float f32(const uint8_t *p) { float f; memcpy(&f, p, 4); return f; }

/* Behind "lea reg, the name" the next lea that is neither of the code nor of the stack says where the setting is: [the object + so much] */
static int place_of(const uint8_t *p, size_t len) {
  for(size_t i = 0; i + 8 <= len; i++) {
    if((p[i] & 0xf8) != 0x48 || p[i + 1] != 0x8d) continue;
    int mod = p[i + 2] >> 6, rm = p[i + 2] & 7; if((mod != 1 && mod != 2) || rm == 4 || (rm == 5 && !(p[i] & 1))) continue;
    int32_t d; if(mod == 1) d = (int8_t)p[i + 3]; else memcpy(&d, p + i + 3, 4);
    return d >= 0x10 && d < FAR && !(d & 3) ? d : 0;
  }
  return 0;
}

static int data_of(uint64_t q) { int a = 0, z = nv; while(a < z) { int m = (a + z) / 2; if(v[m].end <= q) a = m + 1; else z = m; } return a < nv && q >= v[a].start && q + FAR <= v[a].end && (v[a].prot & (P_R | P_W | P_X)) == (P_R | P_W); }
/* 1 = it looks like that object. most: what it says now. Once it was found it may say what we have set as well */
static int fits(int pid, uint64_t q, uint64_t *w, float *most) {
  uint8_t o[FAR]; size_t len = (size_t)(off[MAXFPS] > off[ACTUAL] ? off[MAXFPS] : off[ACTUAL]) + 4;
  if(plat_read(pid, q, o, 8)) return 0;
  memcpy(w, o, 8); if(*w < base_ || *w >= end || (*w & 7) || plat_read(pid, q, o, len)) return 0;
  *most = f32(o + off[MAXFPS]); float is = f32(o + off[ACTUAL]);
  return (*most == 30 || *most == 60 || (obj == q && *most >= 15 && *most <= 1000)) && is >= 1 && is < 1000 && (obj == q || is < *most * 1.3f);
}
static int object(int pid) {
  int k = 0; uint64_t before = 0, found = 0, table = 0; float most = 0; obj = 0;
  for(int i = 0; i < nv; i++) { if(v[i].start < base_ || v[i].start >= end || (v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop; s += PIECE) { size_t len = stop - s > PIECE ? PIECE : stop - s; if(plat_read(pid, s, b, len)) continue;
      for(size_t o = 0; o + 8 <= len; o += 8) { uint64_t q, w; float m; memcpy(&q, b + o, 8); if(q < 0x10000 || q & 7 || q == before || q == found || !data_of(q)) continue;
        before = q; if(fits(pid, q, &w, &m)) { k++; found = q; table = w; most = m; } } } }
  if(k == 1) { obj = found; vt = table; own = most; }
  return k;
}

int named_look(int pid, uint64_t base, const char *tid, int step) {
  if(step == 4 && who == pid) {                         /* its names are known, its object was not there */
    nv = plat_vmas(pid, v, 4096); int k = object(pid);
    if(k != 1) { if(++tries < 40) return 4; plat_log("%s: %d objects with its settings", tid, k); return none(tid, "not one of them"); }
    plat_log("%s: its engine names its settings: the most frames a second are kept at +0x%x, %.0f now. The object is at 0x%llx, known after %d looks", tid, off[MAXFPS], (double)own, (unsigned long long)obj, tries + 1);
    return 3;
  }
  if(!step || who != pid) {
    who = pid; at = pass = said = tries = 0; pos = obj = 0; set_to = 0; memset(n, 0, sizeof(n)); memset(regs, 0, sizeof(regs)); memset(off, 0, sizeof(off)); base_ = end = base; nv = plat_vmas(pid, v, 4096); if(!base) return 2;
    for(int i = 0; i < nv; i++) if(v[i].end > base) { if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break; end = v[i].end; }
    { uint64_t top = plat_top(pid, base); if(top > base && top < end) end = top; }
    return 1;
  }
  for(int k = 0; k < SLICE && at < nv; ) {
    const vma_t *a = &v[at]; int code = !!(a->prot & P_X);
    if(a->start < base || a->start >= end || (pass ? !code : (a->prot & P_W) && code) || pos >= a->end || (!pos && code && !plat_code_open(pid, a->start))) { at++; pos = 0; continue; }
    if(!pos) pos = a->start;
    size_t len = a->end - pos > sizeof(b) ? sizeof(b) : (size_t)(a->end - pos), stop = len > PIECE ? PIECE : len; k++;
    if(!plat_read(pid, pos, b, len)) {
      if(!pass) { for(size_t i = 1; i < stop && i + 12 <= len; i++) if(b[i] == 'm' && !b[i - 1]) for(int f = 0; f < NAMES; f++) if(!memcmp(b + i, name[f], strlen(name[f]) + 1)) { n[f]++; str[f] = pos + i; } }
      else for(size_t i = 0; i < stop && i + 7 <= len; i++) {
        if((b[i] & 0xfb) != 0x48 || b[i + 1] != 0x8d || (b[i + 2] & 0xc7) != 5) continue;
        int32_t d; memcpy(&d, b + i + 3, 4); uint64_t to = pos + i + 7 + (uint64_t)(int64_t)d;
        for(int f = 0; f < NAMES; f++) if(to == str[f]) { size_t m = len - i - 7; int p = place_of(b + i + 7, m > 96 ? 96 : m); if(p && p != off[f]) { regs[f]++; off[f] = p; } }
      }
    }
    pos = a->end - pos > PIECE ? pos + PIECE : a->end;
  }
  if(at < nv) return 1;
  if(!pass) {
    if(!n[MAXFPS] || !n[ACTUAL]) return 2;              /* another engine: nothing to be said */
    if(n[MAXFPS] != 1 || n[ACTUAL] != 1) return none(tid, "the names of its settings are there more than once");
    pass = 1; at = 0; pos = 0; return 1;
  }
  if(regs[MAXFPS] != 1 || regs[ACTUAL] != 1 || off[MAXFPS] == off[ACTUAL]) { plat_log("%s: its engine names its settings, where they are is said %d and %d times", tid, regs[MAXFPS], regs[ACTUAL]); return none(tid, "not as expected"); }
  return 4;
}

int named_set(int pid, const char *tid, float fps) {
  uint64_t w; float is, to = fps > 0 ? fps : own; if(who != pid || !obj) return 0;
  if(!fits(pid, obj, &w, &is) || w != vt) { if(said++ < 3) plat_log("%s: the most frames a second of its engine: the object is gone", tid); return 0; }
  if(is == to) return 1;
  if(fps > 0 && is != own && is != set_to) own = is;       /* the game has chosen something else meanwhile: that is what it gets back */
  if(plat_write_data(pid, obj + (uint64_t)off[MAXFPS], &to, 4)) { obj = 0; return 0; }
  if(set_to != to) plat_log("%s: the most frames a second of its engine: %.1f, it had %.0f", tid, (double)to, (double)is);
  set_to = to; return 1;
}
