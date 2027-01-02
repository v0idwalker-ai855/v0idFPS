/* SPDX-License-Identifier: GPL-3.0-or-later
 * One engine of PS4 games shows its pictures through an object that has five
 * modes. Two are for 30 in a row, one is for 60, and its games for the PS4 ask for
 * 30. Seen on a real console: with that object set to its 60 mode the game shows
 * 60, twice as fast at first, because three places next to it still say that a
 * picture takes 1/30 s. With 1/60 there the speed is right.
 *
 * Nothing here is an address of one game. The places are found by what the code
 * around them looks like, each of them has to be there exactly once, and the object
 * has to look as expected. If anything is missing nothing is changed. The numbers
 * are four bytes long before and after.
 *
 * One thing more, seen in the report of a crash: the blur of such a game takes fewer
 * samples of a picture that is shown for half as long, and the library that draws it
 * (YEBIS) ends the game when they are fewer than 3. In place of the few instructions
 * that end it, and only there, 3 is taken.
 * (That a fixed step has to go was known from Lance McDonald's 60 FPS patch.) */
#include <stdio.h>
#include <string.h>
#include "plat.h"
#include "sixty.h"
#define PIECE (1u << 20)
#define OVER 256
#define SLICE 12
#define STEP30 0x3d088889u
#define STEP60 0x3c888889u
#define ANY 0x100
enum { MODES, TASK, WORLD, COUNT, STEPS, GUARD = STEPS, FORMS };
#define N ANY, ANY, ANY, ANY
#define S30 0x89, 0x88, 0x08, 0x3d
static const uint16_t form[FORMS][48] = {
  /* mov dword [r12 + step], 1/60: only in the 60 mode */
  {0x41, 0xc7, 0x44, 0x24, ANY, 0x89, 0x88, 0x88, 0x3c, 0xeb, ANY, 0x41, 0xc7, 0x44, 0x24, ANY, 1, 0, 0, 0},
  /* the step that is handed to all of the game's tasks: an object with 1/30 in it, made on the stack */
  {0x48, 0x8d, 0x05, N, 0x48, 0x83, 0xc0, 0x10, 0x48, 0x89, 0x45, ANY, 0xc7, 0x45, ANY, S30, 0x48, 0x8d, 0x05, N, 0x48, 0x83, 0x38, 0, 0x75},
  /* the same for one step of its world */
  {0xc7, 0x45, ANY, S30, 0x49, 0x8b, 0x86, N, 0x48, 0x89, 0x45, ANY, 0x48, 0x8b, 0x07, 0xff, 0x50},
  /* a whole number * 1/30 / the step: how many of them */
  {0xc5, 0xfa, 0x2a, 0xc2, 0xc5, 0xfa, 0x59, 0x05, N, 0xc5, 0xfa, 0x5e, 0x43, 0x08},
  /* cmp r12d, 2 / jg on / what ends the game: two texts, a call */
  {0x41, 0x83, 0xfc, 2, 0x7f, 0x1d, 0x48, 0x8d, 0x3d, N, 0x48, 0x8d, 0x35, N, 0xc5, 0xfa, 0x11, 0x4d, ANY, 0xe8, N, 0xc5, 0xfa, 0x10, 0x4d, ANY}};
static const int size[FORMS] = {20, 34, 23, 17, 35}, numb[FORMS] = {5, 18, 3, 8, 6};          /* how long, and where in it the number is */
static vma_t v[4096]; static uint8_t b[PIECE + OVER];
static uint8_t ends[8]; static uint64_t raw[FORMS], slot; static int who, nv, at, n[FORMS], uses, pass, said, is_on, mode_at, mode_at2, step_at, wait_at, mode60; static uint64_t base_, end, pos, place[FORMS], obj, vt; static uint32_t mode_was, mode_was2;

static uint32_t step_now = STEP60;           /* what stands in the three places the game goes by: 1/60, or what a picture really takes (sixty_pace) */
/* Every mov dword [a place on the stack or in an object], 1/30: where a form above is missing these are told, so that the next version of it can be known */
static uint64_t alike[64]; static int nalike;
static int is_step(uint32_t x) { float f; memcpy(&f, &x, 4); return x == STEP30 || x == STEP60 || (f > .0079f && f < .036f); }
static int like(const uint8_t *p, int f) { for(int i = 0; i < size[f]; i++) if(form[f][i] != ANY && p[i] != form[f][i]) return 0; return 1; }
/* One step of its world in another version of the same game, where the instructions around it came out differently: it makes the same small object on the
 * stack, 1/30 and right behind it a pointer, and then calls a function of another object. Only where the usual form is missing, and only if there is exactly one */
static int loose(const uint8_t *p) {
  if(p[0] != 0xc7 || p[1] != 0x45 || memcmp(p + 3, "\x89\x88\x08\x3d", 4)) return 0;
  for(int i = 7; i < 24; i++) if((p[i] == 0x48 || p[i] == 0x4c) && p[i + 1] == 0x89 && (p[i + 2] & 0xc7) == 0x45 && p[i + 3] == (uint8_t)(p[2] + 8))
    for(int k = i + 4; k < i + 20; k++) if(p[k] == 0xff && ((p[k + 1] & 0xf8) == 0x50 || (p[k + 1] & 0xf8) == 0x90)) return 1;
  return 0;
}
static int none(const char *tid, const char *why) { plat_log("%s: %s: nothing is changed", tid, why); return 2; }

/* The switch over the modes, in front of the 60 one: mov edx, [r12 + mode] / cmp rdx, 4 / ja / lea rcx, table / movsxd rdx, [rcx + 4 rdx] / add / jmp.
 * Another version may use other registers, and have more in between: looked for piece by piece, from behind */
#define BACK 0x200
static int modes(int pid) {
  uint8_t c[BACK + 0x100]; uint64_t from = place[MODES] - BACK; int32_t d, e; if(plat_read(pid, from, c, sizeof(c))) return 0;
  step_at = c[BACK + 4];
  for(int k = BACK - 4; k > 64; k--) {                 /* movsxd r, [table + 4 r] */
    if((c[k] & 0xf8) != 0x48 || c[k + 1] != 0x63 || (c[k + 2] & 0xc7) != 4 || c[k + 3] >> 6 != 2) continue;
    int l = k - 7, m = 0, g = 0; while(l > k - 24 && ((c[l] & 0xfb) != 0x48 || c[l + 1] != 0x8d || (c[l + 2] & 0xc7) != 5)) l--;
    if(l == k - 24) continue;
    for(m = l - 3; m > l - 24 && (c[m] != 0x83 || (c[m + 1] & 0xf8) != 0xf8 || c[m + 2] != 4); m--) {}
    if(m == l - 24) continue;
    for(g = m - 5; g > m - 32 && ((c[g] & 0xfb) != 0x41 || c[g + 1] != 0x8b || (c[g + 2] & 0xc7) != 0x44 || c[g + 3] != 0x24); g--) {}
    if(g > m - 32) { mode_at = c[g + 4]; mode_at2 = 0; }
    else {                                             /* two of them, and a note which one counts: lea a, [r12 + second] / lea b, [r12 + first] / .. / cmove a, b / mov edx, [a] */
      int two[2], n2 = 0; for(g = m - 5; g > m - 48 && g > 0 && n2 < 2; g--) if(c[g] == 0x49 && c[g + 1] == 0x8d && (c[g + 2] & 0xc7) == 0x44 && c[g + 3] == 0x24) two[n2++] = c[g + 4];
      int cm = 0; for(g = m - 8; g < m; g++) cm |= c[g] == 0x0f && c[g + 1] == 0x44;
      if(n2 < 2 || !cm || two[0] == two[1]) continue;
      mode_at = two[0]; mode_at2 = two[1];
    }
    int best = -1; uint64_t near = 0; memcpy(&d, c + l + 3, 4); uint64_t table = from + (uint64_t)l + 7 + (uint64_t)(int64_t)d; int bad = 0;
    for(int i = 0; i < 5 && !bad; i++) { if(plat_read(pid, table + 4 * (uint64_t)i, &e, 4)) { bad = 1; break; } uint64_t to = table + (uint64_t)(int64_t)e; bad = to < from || to > from + sizeof(c); if(!bad && to <= place[MODES] && to > near) { near = to; best = i; } }
    if(bad || best < 0 || place[MODES] - near > 0x20) continue;
    mode60 = best;
    /* what the modes write last: how long to wait, and 30 */
    for(k = BACK; k + 8 < (int)sizeof(c) && (c[k] != 0x49 || c[k + 1] != 0x89 || (c[k + 2] & 0xc7) != 0x84 || c[k + 3] != 0x24); k++) {}
    if(k + 8 >= (int)sizeof(c)) return 0;
    memcpy(&wait_at, c + k + 4, 4); return mode_at >= 8 && step_at >= 8 && wait_at > 0x20 && wait_at < 0x1000;
  }
  return 0;
}
/* for the next version of it */
static void tell_modes(int pid, const char *tid) {
  uint8_t c[BACK + 0xd0]; char h[130]; if(plat_read(pid, place[MODES] - BACK, c, sizeof(c))) return;
  for(size_t i = 0; i < sizeof(c); i += 48) { int k = 0; for(size_t j = i; j < i + 48 && j < sizeof(c); j++) k += snprintf(h + k, sizeof(h) - (size_t)k, "%02x", c[j]); plat_log("%s: in front of its 60 mode, base+0x%llx: %s", tid, (unsigned long long)(place[MODES] - BACK + i - base_), h); }
}

static int data_of(uint64_t q) { int a = 0, z = nv; while(a < z) { int m = (a + z) / 2; if(v[m].end <= q) a = m + 1; else z = m; } return a < nv && q >= v[a].start && (v[a].prot & (P_R | P_W | P_X)) == (P_R | P_W); }
static int fits(int pid, uint64_t q, uint64_t *w, uint32_t *mode) {
  uint32_t s, t; return !plat_read(pid, q, w, 8) && *w >= base_ && *w < end && !(*w & 7) && !plat_read(pid, q + (uint64_t)mode_at, mode, 4) && *mode < 5 && !plat_read(pid, q + (uint64_t)step_at, &s, 4) && is_step(s)
    && !plat_read(pid, q + (uint64_t)wait_at + 4, &t, 4) && t == 30;
}
/* Which variable of the game points to an object like that? */
static int object(int pid) {
  int k = 0; uint64_t before = 0; obj = 0;
  for(int i = 0; i < nv; i++) { if(v[i].start < base_ || v[i].start >= end || (v[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    uint64_t stop = v[i].end < end ? v[i].end : end;
    for(uint64_t s = v[i].start; s < stop; s += PIECE) { size_t len = stop - s > PIECE ? PIECE : stop - s; if(plat_read(pid, s, b, len)) continue;
      for(size_t o = 0; o + 8 <= len; o += 8) { uint64_t q, w; uint32_t m; memcpy(&q, b + o, 8); if(q < 0x10000 || q & 7 || q == before || q == obj || (q >= base_ && q < end) || !data_of(q)) continue;
        before = q; if(fits(pid, q, &w, &m)) { k++; obj = q; vt = w; mode_was = m; slot = s + o; } } } }
  return k;
}

/* From where the forms are to where their numbers are. 0 = fine, or what is wrong */
static const char *numbers(int pid) {
  int32_t d; uint32_t x; memcpy(raw, place, sizeof(raw));
  if(!modes(pid)) return "its modes are not as expected";
  if(plat_read(pid, place[COUNT] + 8, &d, 4)) return "it cannot be read";
  for(int f = TASK; f < COUNT; f++) place[f] += (uint64_t)numb[f];
  place[COUNT] += 12 + (uint64_t)(int64_t)d; if(place[COUNT] < base_ || place[COUNT] >= end || plat_read(pid, place[COUNT], &x, 4) || (x != STEP30 && x != STEP60)) return "its number is not 1/30";
  if(n[GUARD]) {                                      /* only the one that says so itself */
    char m[160] = ""; if(n[GUARD] != 1 || plat_read(pid, place[GUARD] + 9, &d, 4)) return "what ends the game for a short blur is there more than once";
    if(plat_read(pid, place[GUARD] + 13 + (uint64_t)(int64_t)d, m, sizeof(m) - 1) || !strstr(m, "nBaseSamples >= 3")) n[GUARD] = 0;
    else { place[GUARD] += 6; if(plat_read(pid, place[GUARD], ends, 8)) return "it cannot be read"; }
  }
  return NULL;
}

void sixty_keep(sixty_t *h) { memset(h, 0, sizeof(*h)); h->slot = slot - base_; h->vt = vt - base_; for(int f = 0; f < FORMS; f++) h->at[f] = n[f] ? raw[f] - base_ : 0; }
/* At a later start, with what an earlier one has found: 0 = its object is not there yet, 1 = ready, 2 = it is not that game any more (an update): look again */
int sixty_early(int pid, uint64_t base, const char *tid, const sixty_t *h) {
  uint64_t q, w; uint32_t m; static uint64_t sure;
  if(who != pid || sure != base) {
    who = pid; sure = 0; base_ = end = base; nv = plat_vmas(pid, v, 4096); said = is_on = 0; obj = 0;
    for(int i = 0; i < nv; i++) if(v[i].end > base) { if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break; end = v[i].end; }
    for(int f = 0; f < FORMS; f++) {
      uint8_t c[64]; n[f] = !!h->at[f]; place[f] = base + h->at[f]; if(!n[f]) { if(f < STEPS) return who = 0, 2; continue; }
      if(!plat_code_open(pid, place[f]) || plat_read(pid, place[f], c, sizeof(c)) || !(like(c, f) || (f == WORLD && loose(c)))) return who = 0, 2;
    }
    if(numbers(pid)) return who = 0, 2;
    sure = base; slot = base + h->slot; vt = base + h->vt;
  }
  if(plat_read(pid, slot, &q, 8) || q < 0x10000 || q & 7 || !fits(pid, q, &w, &m) || w != vt) return 0;
  obj = q; mode_was = m; if((int)m == mode60) return 2;
  plat_log("%s: the 60 FPS mode of its engine, known from before", tid); return 1;
}

int sixty_look(int pid, uint64_t base, const char *tid, int step) {
  if(!step || who != pid) {
    who = pid; at = uses = pass = said = is_on = nalike = 0; pos = obj = 0; memset(n, 0, sizeof(n)); base_ = end = base; nv = plat_vmas(pid, v, 4096); if(!base) return 2;
    for(int i = 0; i < nv; i++) if(v[i].end > base) { if(v[i].start > end + 0x1000000 || v[i].start >= base + (1ull << 30)) break; end = v[i].end; }
    { uint64_t top = plat_top(pid, base); if(top > base && top < end) end = top; }
    return 1;
  }
  for(int k = 0; k < SLICE && at < nv; ) {
    const vma_t *a = &v[at];
    if(a->start < base || a->start >= end || !(a->prot & P_X) || pos >= a->end || (!pos && !plat_code_open(pid, a->start))) { at++; pos = 0; continue; }
    if(!pos) pos = a->start;
    size_t len = a->end - pos > sizeof(b) ? sizeof(b) : (size_t)(a->end - pos), stop = len > PIECE ? PIECE : len; k++;
    if(!plat_read(pid, pos, b, len)) for(size_t i = 0; i < stop && i + 40 <= len; i++) {
      if(pass) { int32_t d; if(!i || (b[i - 1] & 0xc7) != 5) continue;          /* [rip + d] */
        memcpy(&d, b + i, 4); uses += pos + i + 4 + (uint64_t)(int64_t)d == place[COUNT]; continue; }        /* who else reads that 1/30? */
      if(b[i] == 0xc7 && i + 8 <= len && ((b[i + 1] & 0xf8) == 0x40 ? !memcmp(b + i + 3, "\x89\x88\x08\x3d", 4) : b[i + 1] == 0x85 && i + 10 <= len && !memcmp(b + i + 6, "\x89\x88\x08\x3d", 4)) && nalike < 64) alike[nalike++] = pos + i;
      if(b[i] == 0x41 || b[i] == 0x48 || b[i] == 0xc7 || b[i] == 0xc5) for(int f = 0; f < FORMS; f++) if(like(b + i, f)) { n[f]++; place[f] = pos + i; }
    }
    pos = a->end - pos > PIECE ? pos + PIECE : a->end;
  }
  if(at < nv) return 1;
  if(!pass) {
    if(!n[MODES]) return 2;                             /* another engine: nothing to be said */
    plat_log("%s: an engine with a 60 FPS mode of its own? Its modes %d times, steps of 1/30 %d, %d and %d times", tid, n[MODES], n[TASK], n[WORLD], n[COUNT]);
    if(!n[WORLD] && n[TASK] == 1 && n[COUNT] == 1) {
      for(int i = 0; i < nalike; i++) { uint8_t c[48]; if(!plat_read(pid, alike[i], c, sizeof(c)) && loose(c)) { n[WORLD]++; place[WORLD] = alike[i]; } }
      plat_log("%s: the step of its world looks different in this version: %d like it", tid, n[WORLD]);
    }
    for(int f = 0; f < STEPS; f++) if(n[f] != 1) {
      for(int i = 0; i < nalike; i++) {
        uint8_t c[44]; char h[100]; int k = 0; if(plat_read(pid, alike[i] - 12, c, sizeof(c))) continue;
        for(size_t j = 0; j < sizeof(c); j++) k += snprintf(h + k, sizeof(h) - (size_t)k, "%02x", c[j]);
        plat_log("%s: a step of 1/30 at base+0x%llx: %s", tid, (unsigned long long)(alike[i] - base), h);
      }
      return none(tid, "not all of it is there once");
    }
    const char *why = numbers(pid); if(why) { tell_modes(pid, tid); return none(tid, why); }
    if(n[GUARD]) plat_log("%s: its blur would end it at 60: that is taken care of", tid);
    pass = 1; at = 0; pos = 0; return 1;
  }
  if(uses != 1) return none(tid, "others use its 1/30 as well");
  int k = object(pid); if(k != 1) { plat_log("%s: %d objects with its modes", tid, k); return none(tid, "not one of them"); }
  plat_log("%s: its engine has a 60 FPS mode, number %d, it is in %u. The object is at 0x%llx, the steps at +0x%llx, +0x%llx and +0x%llx", tid, mode60, mode_was, (unsigned long long)obj, (unsigned long long)(place[TASK] - base), (unsigned long long)(place[WORLD] - base), (unsigned long long)(place[COUNT] - base));
  return (int)mode_was == mode60 ? none(tid, "it is in that mode already") : 3;
}

/* 1 = three samples in place of the end */
static const uint8_t three[8] = {0x41, 0xbc, 3, 0, 0, 0, 0xeb, 0x15};         /* mov r12d, 3 / jmp on */
static int guard(int pid, int on) {
  uint8_t x[8]; const uint8_t *to = on ? three : ends; if(!n[GUARD]) return 1;
  if(plat_read(pid, place[GUARD], x, 8) || (memcmp(x, three, 8) && memcmp(x, ends, 8))) return 0;
  return !memcmp(x, to, 8) || !plat_write_code(pid, place[GUARD], to, 8);
}

static int number(int pid, uint64_t a, uint32_t to) {
  uint32_t x; if(plat_read(pid, a, &x, 4) || !is_step(x)) return 0;
  if(x == to) return 1;
  int r = plat_write_code(pid, a, &to, 4); if(r) r = plat_write_data(pid, a, &to, 4); return !r;
}
int sixty_set(int pid, const char *tid, int on) {
  uint64_t w; uint32_t m, to = on ? (uint32_t)mode60 : mode_was; if(who != pid || !obj) return 0;
  if(!fits(pid, obj, &w, &m) || w != vt) { if(said++ < 3) plat_log("%s: its 60 FPS mode: the object is gone", tid); return 0; }
  if(is_on == on && m == to) return 1;
  if(is_on == on && m != to && on) mode_was = m;       /* the game has chosen another one meanwhile */
  uint32_t m2 = 9; if(mode_at2 && (plat_read(pid, obj + (uint64_t)mode_at2, &m2, 4) || m2 > 4)) m2 = 9;
  if(on && !is_on) mode_was2 = m2;
  /* the steps first: too slow for a moment is better than too fast */
  int ok = !on || guard(pid, 1); for(int f = TASK; f < STEPS && on; f++) ok &= number(pid, place[f], STEP60);
  if(!ok) { for(int f = TASK; f < STEPS; f++) number(pid, place[f], STEP30); guard(pid, 0); obj = 0; plat_log("%s: its steps cannot be changed: put back", tid); return 0; }
  int r = plat_write_data(pid, obj + (uint64_t)mode_at, &to, 4);
  if(m2 < 5 && mode_was2 < 5) { uint32_t v2 = on && !r ? to : mode_was2; plat_write_data(pid, obj + (uint64_t)mode_at2, &v2, 4); }       /* whichever of the two it goes by */
  if(!on || r) for(int f = TASK; f < STEPS; f++) number(pid, place[f], STEP30);
  if(!on || r) guard(pid, 0);
  if(r) { obj = 0; return 0; }
  if(!on) number(pid, place[MODES] + 5, STEP60);      /* as it was built */
  step_now = STEP60; is_on = on; plat_log("%s: %s", tid, on ? "its engine's own 60 FPS mode is on" : "its engine is back in the mode it had"); return 1;
}
/* That mode takes one step of a fixed length for each picture. Above 60 the game would go too fast by that, below it goes in slow motion. So what the
 * game goes by is given what a picture takes as measured: near 60 and near 120 exactly that, for a steady step is smoother than a measured one.
 * The step in the object itself is another thing, read in its code and seen on a console: its limiter waits until a picture has taken that long.
 * Given the measured one as well it holds the game at what it just had, so the frame rate could fall but never rise (54, and 40). It is set to a
 * little less than one refresh at 120 Hz, and waits for nothing. */
#define STEP125 0x3c03126fu
void sixty_pace(int pid, const char *tid, float fps) {
  static uint64_t told; uint32_t to; float was, now; int ok = 1;
  if(who != pid || !obj || !is_on) return;
  if(fps <= 0) {                                       /* no 120 Hz any more: as sixty_set left it */
    if(!number(pid, place[MODES] + 5, STEP60)) ok = 0;
    for(int f = TASK; f < STEPS; f++) ok &= number(pid, place[f], STEP60);
    step_now = STEP60; plat_log("%s: its steps are 1/60 again%s", tid, ok ? "" : ", but not all of them"); return;
  }
  if(fps < 25) return;            /* it loads, or nothing is shown */
  if(fps > 57 && fps < 63) fps = 60; else if(fps > 114) fps = 119.88f; else if(fps < 30) fps = 30;
  ok &= number(pid, place[MODES] + 5, STEP125);
  now = 1 / fps; memcpy(&was, &step_now, 4);
  if(ok && now > was * .985f && now < was * 1.015f && !(fps == 60 && step_now != STEP60)) return;
  if(fps == 60) to = STEP60; else memcpy(&to, &now, 4);
  for(int f = TASK; f < STEPS; f++) ok &= number(pid, place[f], to);
  if(!ok) { number(pid, place[MODES] + 5, STEP60); for(int f = TASK; f < STEPS; f++) number(pid, place[f], STEP60); step_now = STEP60; plat_log("%s: its steps cannot follow its pictures: 1/60 again", tid); obj = 0; return; }
  step_now = to; if(plat_ms() - told > 5000) { told = plat_ms(); plat_log("%s: its steps are for %.0f pictures a second now", tid, fps); }
}
