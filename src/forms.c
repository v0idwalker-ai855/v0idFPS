/* SPDX-License-Identifier: GPL-3.0-or-later
 * A PS4 game that has 30 and does not get faster by any general way: how does it
 * hold itself back? The 60 FPS patches of illusion0001's PS4-PS5-Game-Patch (what
 * they change was looked at, nothing is taken from them) show a few forms again and again:
 * a wanted rate of 30.0 written into an object or a variable, the same as whole
 * numbers (30 / 1), or a step of 1/30 s. This finds the places that write such a
 * number and says so in the log. It changes NOTHING: what is safe to change has to
 * be learned from these logs first. */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "forms.h"
#define PIECE (1u << 20)
#define SLICE 4                     /* pieces in one go */
#define SAID 24
enum { F_RATE, F_STEP, F_WHOLE, FORMS };
static const char *const what[FORMS] = {"30.0 written", "1/30 written", "30 / 1 in whole numbers"};
static vma_t v[4096]; static uint8_t b[PIECE + 32];
static int who, nv, at, count[FORMS], said; static uint64_t pos, end, done, var[16]; static int nvar;

/* mov dword [..], number, which begins at p[k]: where does it begin itself? 0 = it is not one. rip: a variable of the game's own, *to = where from the end of it */
static int store(const uint8_t *p, size_t k, int *off, int *rip) {
  for(int back = 2; back <= 7; back++) {
    if(k < (size_t)back || p[k - (size_t)back] != 0xc7) continue;
    uint8_t m = p[k - (size_t)back + 1]; int mod = m >> 6, sib = (m & 7) == 4 && mod != 3, len = 2 + sib + (mod == 1 ? 1 : mod == 2 || (!mod && (m & 7) == 5) ? 4 : 0);
    if(m & 0x38 || mod == 3 || len != back) continue;
    *rip = !mod && (m & 7) == 5; *off = 0;
    if(mod == 1) *off = (int8_t)p[k - 1]; else if(mod == 2 || *rip) memcpy(off, p + k - 4, 4);
    return back;
  }
  return 0;
}

int forms_look(int pid, uint64_t base, const char *tid, int step) {
  static const uint8_t num[2][4] = {{0, 0, 0xf0, 0x41}, {0x89, 0x88, 0x08, 0x3d}}, whole[8] = {30, 0, 0, 0, 1, 0, 0, 0};
  if(!step || who != pid) {
    who = pid; at = said = nvar = 0; pos = done = 0; memset(count, 0, sizeof(count)); nv = plat_vmas(pid, v, 4096); end = base; if(!base) return 2;
    for(int i = 0; i < nv; i++) if(v[i].end > base) { if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break; end = v[i].end; }
    return 1;
  }
  for(int n = 0; n < SLICE && at < nv; ) {
    const vma_t *a = &v[at];
    if(a->start < base || a->end > end || !(a->prot & P_X) || pos >= a->end || (!pos && !plat_code_open(pid, a->start))) { at++; pos = 0; continue; }
    if(!pos) pos = a->start;
    size_t len = a->end - pos > sizeof(b) ? sizeof(b) : (size_t)(a->end - pos); n++;
    if(!plat_read(pid, pos, b, len)) for(size_t k = 7; k + 8 <= len; k++) {
      int f = -1, off = 0, rip = 0, back = 0;
      if(b[k] == 0 && !memcmp(b + k, num[0], 4)) f = F_RATE; else if(b[k] == 0x89 && !memcmp(b + k, num[1], 4)) f = F_STEP; else if(b[k] == 30 && !memcmp(b + k, whole, 8) && (b[k - 2] & 0xfe) == 0x48 && (b[k - 1] & 0xf8) == 0xb8) f = F_WHOLE;
      if(f < 0 || (f != F_WHOLE && !(back = store(b, k, &off, &rip)))) continue;
      if(k >= PIECE + 7) continue;                                /* found again at the start of the next one */
      if(f == F_RATE && rip && nvar < 16) { uint64_t to = pos + k + 4 + (uint64_t)(int64_t)off; float x; int q = 0; while(q < nvar && var[q] != to) q++; if(q == nvar && !(to & 3) && !plat_read(pid, to, &x, 4) && x == 30) var[nvar++] = to; }
      count[f]++; if(said++ >= SAID) continue;
      uint64_t here = pos + k - (uint64_t)back; char m[96] = "";
      if(f != F_WHOLE && rip) { uint64_t to = pos + k + 4 + (uint64_t)(int64_t)off; uint32_t now = 0; int r = plat_read(pid, to, &now, 4); snprintf(m, sizeof(m), ", a variable at base+0x%llx, there now: 0x%x%s", (unsigned long long)(to - base), now, r ? " (not readable)" : ""); }
      else if(f != F_WHOLE) snprintf(m, sizeof(m), ", into an object at +0x%x", (unsigned)off);
      plat_log("%s: %s at base+0x%llx%s", tid, what[f], (unsigned long long)(here - base), m);
    }
    done += len; pos = a->end - pos > PIECE ? pos + PIECE : a->end;
  }
  if(at < nv) return 1;
  plat_log("%s: forms of a limit in %llu MB of code: %d times %s, %d times %s, %d times %s. Nothing was changed; please send this log", tid, (unsigned long long)done >> 20, count[0], what[0], count[1], what[1], count[2], what[2]);
  return 2;
}

int forms_vars(int pid, uint64_t *out, int max) {
  int n = who == pid && nv && at >= nv ? (nvar < max ? nvar : max) : 0; memcpy(out, var, (size_t)n * sizeof(*out)); return n;
}
