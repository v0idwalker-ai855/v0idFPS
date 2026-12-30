/* SPDX-License-Identifier: GPL-3.0-or-later
 * Finds games as they start and lifts their frame rate limit.
 *
 * One patch for all games, whatever the title:
 * 1. The game's own request for 30 pictures a second, sceVideoOutSetFlipRate,
 *    is answered with "every refresh". Only the game's import table changes;
 *    the system library is shared by all processes and is never written to.
 * 2. In Unity games the clock that moves bodies follows, see unity.c.
 * 3. If asked for, and only if the TV accepts it, the output goes to 120 Hz. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "lang.h"
#include "unity.h"
#include "clock.h"
#include "unreal.h"
#include "gpu_bin.h"
#include "../gpu/blob.h"

#define MAX_TRACK 16
#define MAX_VMA 4096
#define MAX_SLOT 16
#define CHUNK (256 * 1024)
#define SPAN (1ull << 30)
#define FIND_MS 20000            /* how long the game may take to load */
#define CRASH_MS 12000
#define VO_LIB "libSceVideoOut.sprx"
#define VO_MODE_120 15

typedef struct {
  int pid; char tid[10];
  uint64_t born, next, changed;
  uint64_t base, fn_rate, fn_open, cave;
  uint64_t rate_at[MAX_SLOT], open_at[MAX_SLOT];
  int nrate, nopen, rate_done, hz_done, seen, cave_ok, lifted;
  uint64_t note, tick_at, tick_fn, tick_since, retry; int tick_kind, ticking, old;
  uint64_t tick_end; uint32_t end_count; int ask_rate;     /* rate to ask for, plus one */
  uint64_t pad_at, pad_fn, now_at, now_home;           /* the import pointed at tick now, and what goes back there */
  uint64_t missing, home, count_at; uint32_t count; int counting, find_done, ncall, nowcall;
  struct { uint64_t fn; uint32_t a, b, c, d; const char *what; } call[8]; int gfx_done, slow;
  uint64_t fn_neo, neo_at[MAX_SLOT]; int nneo, base_mode;        /* PS4 games: told that they run on a normal PS4 */
  int rz, rz_w, rz_h, rz_now, rz_got; uint64_t rz_at;            /* Unity: resolution of the game when it was met, and what was asked for */
  uint64_t rec, reg_at, reg_fn, block, tmp; int sharp, neo; uint64_t sharp_at; uint32_t sharp_seen;
  uint64_t brake_at[8], brake_fn[8], loose_at; int loose, own_limit, asked;
  int eng, deep, hunt, hunts, bare, bare_try, checked, own_tries, asks, told;   /* bare: never asks for a rate, so there is no import to change */
  uint64_t again, fs_fn, fs_buf, fs_count, fs_when, fs_next;      /* fs: pictures as the video output counts them */
  struct { uint64_t at, fn; int kind; } cand[8]; int ncand, cur, dead, fs, by_pad, forced;          /* functions called at every picture; dead: looks at a count of 0 */
} track_t;

static track_t tr[MAX_TRACK];
int g_temp = -1, g_hot;
static int allowed(const game_t *g) { return game_on(g) && !g_hot; }
static unity_t un;                      /* one game at a time is in front */
static int un_pid;
static clock_st ck; static int ck_pid;
static unreal_t ue;
static int ue_pid;
static vma_t vmas[MAX_VMA];
static uint8_t buf[CHUNK + 512];
/* where the import table of a game was last time, relative to its base */
static struct { char tid[10]; uint64_t rate[MAX_SLOT], open[MAX_SLOT], neo[MAX_SLOT]; int nrate, nopen, nneo, engine; } known[32];
static int nknown;

/* The segments of the module loaded at base. */
static int module_vmas(int pid, uint64_t base, vma_t *out, int max) {
  static vma_t all[MAX_VMA];
  int n = plat_vmas(pid, all, MAX_VMA), k = 0;
  uint64_t end = base;
  for(int i = 0; i < n && k < max; i++) {
    if(all[i].end <= base) continue;
    if(all[i].start > end + 0x1000000 || all[i].start >= base + SPAN) break;
    out[k++] = all[i];
    end = all[i].end;
  }
  return k;
}

static int within(const uint8_t *b, size_t n, const char *s, size_t L) {
  const uint8_t *e = b + n;
  while((size_t)(e - b) >= L && (b = memchr(b, s[0], (size_t)(e - b) - L + 1))) { if(!memcmp(b, s, L)) return 1; b++; }
  return 0;
}

static int has(const uint8_t *b, size_t n, const char *s, int wide) {
  char w[64]; size_t L = strlen(s);
  if(!wide) return within(b, n, s, L);
  for(size_t i = 0; i < L && i < 32; i++) { w[2 * i] = s[i]; w[2 * i + 1] = 0; }
  return within(b, n, w, 2 * L);
}

static int engine_modules(int pid) {
  static const char *const u[] = {"Il2CppUserAssemblies.prx", "Il2cppUserAssemblies.prx", "libil2cpp.prx",
    "mono-ps4.prx", "libmonobdwgc-2.0.prx", "UnityPlayer.prx"};
  for(size_t i = 0; i < sizeof(u) / sizeof(*u); i++) if(plat_module(pid, u[i])) return ENG_UNITY;
  return ENG_UNKNOWN;
}

static int engine_text(const uint8_t *b, size_t n) {
  static const char *const e[] = {"+UE4+", "+UE5+", "UnrealEngine"};
  for(size_t i = 0; i < sizeof(e) / sizeof(*e); i++) if(has(b, n, e[i], 0) || has(b, n, e[i], 1)) return ENG_UNREAL;
  if(has(b, n, "UnityEngine", 0)) return ENG_UNITY;
  return ENG_UNKNOWN;
}

/* A cave of ours that an earlier copy of this program had no time to take out:
 * the place stands for the function. */
static int is_ours(int pid, uint64_t v) {
  uint8_t c[12]; int n = 0;
  if(v < 0x10000 || v >= 0x800000000000ull) return 0;
  while(n < MAX_VMA && vmas[n].end && !(v >= vmas[n].start && v < vmas[n].end)) n++;
  if(n >= MAX_VMA || !(vmas[n].prot & P_X) || (vmas[n].end - v != 320 && vmas[n].end - v != 272)) return 0;
  return !plat_read(pid, v, c, 12) && c[0] == 0x48 && c[1] == 0xb8 && c[10] == 0x89 && c[11] == 0x38;
}

/* All the places remembered from last time, or none: one that is missing would
 * leave the game its limit. */
static int remembered(track_t *t, game_t *g) {
  for(int i = 0; i < nknown; i++) if(!strcmp(known[i].tid, t->tid) && known[i].nrate) {
    int ok = 1; uint64_t v;
    for(int k = 0; k < known[i].nrate && ok; k++) ok = !plat_read(t->pid, t->base + known[i].rate[k], &v, 8) && v == t->fn_rate;
    for(int k = 0; k < known[i].nopen && ok; k++) ok = !plat_read(t->pid, t->base + known[i].open[k], &v, 8) && v == t->fn_open;
    if(!ok) return 0;
    for(int k = 0; k < known[i].nrate; k++) t->rate_at[k] = t->base + known[i].rate[k];
    for(int k = 0; k < known[i].nopen; k++) t->open_at[k] = t->base + known[i].open[k];
    for(int k = 0; k < known[i].nneo; k++) if(!plat_read(t->pid, t->base + known[i].neo[k], &v, 8) && v == t->fn_neo) t->neo_at[t->nneo++] = t->base + known[i].neo[k];
    t->nrate = known[i].nrate; t->nopen = known[i].nopen; t->eng = g->engine = known[i].engine;
    return 1;
  }
  return 0;
}

/* Every place of the import table that holds the two functions. deep = another
 * look for the first of them only, everywhere: it may come with a module that
 * is loaded later. */
static int find_slots(track_t *t, game_t *g, int deep) {
  if(!deep && remembered(t, g)) return 1;
  memset(vmas, 0, sizeof(vmas));
  int n = module_vmas(t->pid, t->base, vmas, MAX_VMA), eng = engine_modules(t->pid);
  uint64_t budget = 384ull << 20;
  if(!eng) eng = t->eng;
  for(int i = 0; i < n && budget; i++) {
    if(!(vmas[i].prot & P_R) || (vmas[i].prot & P_X)) continue;
    for(uint64_t a = vmas[i].start; a < vmas[i].end && budget; a += CHUNK) {
      size_t len = CHUNK + 64;
      if(len > vmas[i].end - a) len = vmas[i].end - a;
      budget -= budget < CHUNK ? budget : CHUNK;
      if(plat_read(t->pid, a, buf, len)) continue;
      if(!eng) eng = engine_text(buf, len);
      if(len > CHUNK) len = CHUNK;
      for(size_t k = 0; k + 8 <= len; k += 8) {
        uint64_t v; memcpy(&v, buf + k, 8);
        if(((v == t->fn_rate && t->fn_rate) || is_ours(t->pid, v)) && t->nrate < MAX_SLOT) t->rate_at[t->nrate++] = a + k;
        else if(!deep && v == t->fn_open && t->fn_open && t->nopen < MAX_SLOT) t->open_at[t->nopen++] = a + k;
        else if(!deep && v == t->fn_neo && t->fn_neo && t->nneo < MAX_SLOT) t->neo_at[t->nneo++] = a + k;
      }
    }
    if((t->nrate || (t->nopen && !deep)) && eng) break;      /* all there: do not read the game's whole memory */
  }
  if(!t->nrate) {               /* some engines keep it in a module of their own */
    static vma_t all[MAX_VMA];
    int m = plat_vmas(t->pid, all, MAX_VMA);
    budget = 128ull << 20;
    for(int i = 0; i < m && budget; i++) {
      uint64_t sz = all[i].end - all[i].start;
      if(!(all[i].prot & P_R) || (all[i].prot & P_X) || sz > (8u << 20) || sz > budget) continue;
      if(all[i].start >= t->base && all[i].start < t->base + SPAN && n && all[i].start < vmas[n - 1].end) continue;
      budget -= sz;
      for(uint64_t a = all[i].start; a < all[i].end; a += CHUNK) {
        size_t len = all[i].end - a > CHUNK ? CHUNK : all[i].end - a;
        if(plat_read(t->pid, a, buf, len)) continue;
        for(size_t k = 0; k + 8 <= len; k += 8) {
          uint64_t v; memcpy(&v, buf + k, 8);
          if(v == t->fn_rate && t->fn_rate && t->nrate < MAX_SLOT) t->rate_at[t->nrate++] = a + k;
        }
      }
    }
  }
  t->eng = eng;
  return deep ? t->nrate > 0 : t->nrate || t->nopen;
}

/* Which engine it is. This can take a while, so the limit goes first. */
static void find_engine(track_t *t, game_t *g) {
  int eng = t->eng ? t->eng : g->engine;          /* known from an earlier time */
  uint64_t budget = 512ull << 20;
  int n = eng ? 0 : module_vmas(t->pid, t->base, vmas, MAX_VMA);
  /* PS4 games keep their texts next to their code, at the end of it */
  for(int i = 0; i < n && !eng; i++) {
    if((vmas[i].prot & (P_R | P_X)) != (P_R | P_X)) continue;       /* PS5 games keep them apart, read above */
    for(uint64_t a = vmas[i].end; a > vmas[i].start && !eng && budget;) {
      size_t len = a - vmas[i].start > CHUNK ? CHUNK : a - vmas[i].start;
      a -= len;
      size_t with = vmas[i].end - a - len < 64 ? len : len + 64;
      budget -= budget < CHUNK ? budget : CHUNK;
      if(!plat_read(t->pid, a, buf, with)) eng = engine_text(buf, with);
    }
  }
  t->eng = eng;
  if(eng != g->engine || !g->met) { g->engine = eng; g->met = 1; config_save(); }
}

static void remember(track_t *t) {
  int k = 0; while(k < nknown && strcmp(known[k].tid, t->tid)) k++;
  if(k == nknown) k = nknown < 32 ? nknown++ : 0;
  memset(&known[k], 0, sizeof(known[k])); memcpy(known[k].tid, t->tid, 10);
  for(int i = 0; i < t->nrate; i++) known[k].rate[i] = t->rate_at[i] - t->base;
  for(int i = 0; i < t->nopen; i++) known[k].open[i] = t->open_at[i] - t->base;
  for(int i = 0; i < t->nneo; i++) known[k].neo[i] = t->neo_at[i] - t->base;
  known[k].nneo = t->nneo; known[k].nrate = t->nrate; known[k].nopen = t->nopen; known[k].engine = t->eng;
}

static uint8_t *mov_rax(uint8_t *p, uint64_t v) { *p++ = 0x48; *p++ = 0xb8; memcpy(p, &v, 8); return p + 8; }

/* What the game calls instead of the system's functions, and 32 bytes of its
 * own memory where it leaves word:
 *   note +0 handle, +4 the rate it asked for, +8 it did ask, +12 answer of tick,
 *        +16 pictures so far
 *   +0    rate(handle, n) -> leaves word; the system's, with n = 0
 *   +48   the same, with its own n: for while it is turned off
 *   +96   open(...)       -> the system's, then 120 Hz if the output can
 *   +192  tick, see make_tick
 *   +288  count, one more picture; then what the game wanted */
#define CAVE_LEN 320
#define COUNT 288
#define TICK_LEN 96
#define NOTE 32
#define PASS 48
#define OPEN 96
#define TICK 192
#define UNSET 0x7fffffff
#define BASE 84                  /* in the room behind PASS: "no, this is a normal PS4", and counts at note +24 who asked */
void make_cave(uint8_t c[CAVE_LEN], uint64_t rate, uint64_t open, uint64_t supported, uint64_t configure, uint64_t note) {
  uint8_t *p, *js, *jle;
  memset(c, 0xcc, CAVE_LEN);
  for(int k = 0; k < 2; k++) {
    p = c + (k ? PASS : 0);
    static const uint8_t word[] = {0x89, 0x38, 0x89, 0x70, 0x04, 0xc7, 0x40, 0x08, 1, 0, 0, 0};      /* mov [rax],edi; [rax+4],esi; [rax+8],1 */
    if(note) { p = mov_rax(p, note); memcpy(p, word, sizeof(word)); p += sizeof(word); }
    if(!k) { *p++ = 0x31; *p++ = 0xf6; }           /* xor esi,esi */
    p = mov_rax(p, rate); *p++ = 0xff; *p++ = 0xe0; /* jmp rax */
  }
  p = c + OPEN;
  static const uint8_t in[] = {0x53, 0x48, 0x83, 0xec, 0x10}, args[] = {0x89, 0xdf, 0xbe, VO_MODE_120, 0, 0, 0, 0x31, 0xd2, 0x31, 0xc9, 0x45, 0x31, 0xc0},
    out[] = {0x89, 0xd8, 0x48, 0x83, 0xc4, 0x10, 0x5b, 0xc3};
  memcpy(p, in, sizeof(in)); p += sizeof(in);
  p = mov_rax(p, open); *p++ = 0xff; *p++ = 0xd0; /* call rax */
  *p++ = 0x89; *p++ = 0xc3; *p++ = 0x85; *p++ = 0xc0; *p++ = 0x78; js = p++;     /* mov ebx,eax; test; js */
  memcpy(p, args, sizeof(args)); p += sizeof(args);
  p = mov_rax(p, supported); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x85; *p++ = 0xc0; *p++ = 0x7e; jle = p++;
  memcpy(p, args, sizeof(args)); p += sizeof(args);
  p = mov_rax(p, configure); *p++ = 0xff; *p++ = 0xd0;
  *js = (uint8_t)(p - js - 1); *jle = (uint8_t)(p - jle - 1);
  memcpy(p, out, sizeof(out));
}

/* Something the game calls at every picture. Which register holds the handle
 * of the video output then: 2 = the sixth, 1 = the first, 0 = none, the one it
 * left word of is used; 3 = the same, and not once in each picture. */
static const struct { const char *lib, *sym; int kind; } ticks[] = {
  {"libSceGnmDriver.sprx", "sceGnmSubmitAndFlipCommandBuffers", 2}, {"libSceGnmDriverForNeoMode.sprx", "sceGnmSubmitAndFlipCommandBuffers", 2},
  {"libSceGnmDriver.sprx", "sceGnmSubmitAndFlipCommandBuffersForWorkload", 0}, {"libSceGnmDriverForNeoMode.sprx", "sceGnmSubmitAndFlipCommandBuffersForWorkload", 0},
  {VO_LIB, "sceVideoOutSubmitFlip", 1}, {"libSceGnmDriver.sprx", "sceGnmSubmitDone", 0}, {"libSceGnmDriverForNeoMode.sprx", "sceGnmSubmitDone", 0},
  {"libSceAgc.sprx", "sceAgcSuspendPoint", 3}, {"libSceAgcDriver.sprx", "sceAgcSuspendPoint", 3},
  {"libScePad.sprx", "scePadReadState", 3}, {"libScePad.sprx", "scePadRead", 3}};
#define FIRST_PAD (NTICK - 2)
/* With what games of any engine hold themselves back. What the hook does:
 * 0, 1 = a sleep of 4 to 35 ms gets 17.5 ms shorter, a picture and a bit so as
 * not to come just too late for the next, but never less than 1 ms: others who
 * sleep like that only look around must not run hot. 2 = only every second
 * wait for the TV is a real one. */
static const struct { const char *lib, *sym; int kind; } brakes[] = {
  {"libkernel.sprx", "sceKernelUsleep", 0}, {"libkernel.sprx", "usleep", 0}, {"libkernel.sprx", "sceKernelNanosleep", 1}, {"libkernel.sprx", "nanosleep", 1}, {VO_LIB, "sceVideoOutWaitVblank", 2}};
#define NBRAKE (int)(sizeof(brakes) / sizeof(*brakes))
/* Other ways to wait for the TV. Nothing is done with them: the log says which a
 * game has, so that a report from its owner tells what holds it back. */
static const struct { const char *lib, *sym; } hints[] = {{VO_LIB, "sceVideoOutAddVblankEvent"}, {VO_LIB, "sceVideoOutAddFlipEvent"}, {VO_LIB, "sceVideoOutGetVblankStatus"},
  {VO_LIB, "sceVideoOutGetFlipStatus"}, {"libkernel.sprx", "sceKernelWaitEqueue"}, {"libkernel.sprx", "scePthreadCondTimedwait"},
  {VO_LIB, "sceVideoOutGetResolutionStatus"}, {VO_LIB, "sceVideoOutIsOutputSupported"}, {"libkernel.sprx", "sceKernelIsNeoMode"}, {"libkernel.sprx", "sceKernelIsTrinityMode"}};
#define NHINT (int)(sizeof(hints) / sizeof(*hints))
#define BRAKE_LEN 96
#define NTICK (int)(sizeof(ticks) / sizeof(*ticks))

/* Asks the system for a rate, leaves its answer, and goes on to what the game
 * wanted, with all it was given. */
static size_t make_tick(uint8_t *c, int kind, uint32_t handle, uint32_t n, uint64_t rate, uint64_t note, uint64_t real) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08}, sixth[] = {0x44, 0x89, 0xcf},
    out[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
  uint8_t *p = c;
  memcpy(p, in, sizeof(in)); p += sizeof(in);
  if(kind == 2) { memcpy(p, sixth, 3); p += 3; } else if(kind != 1) { *p++ = 0xbf; memcpy(p, &handle, 4); p += 4; }
  *p++ = 0xbe; memcpy(p, &n, 4); p += 4;
  p = mov_rax(p, rate); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x48; *p++ = 0xb9; memcpy(p, &note, 8); p += 8;        /* mov rcx,note; mov [rcx+12],eax */
  *p++ = 0x89; *p++ = 0x41; *p++ = 0x0c;
  memcpy(p, out, sizeof(out)); p += sizeof(out);
  p = mov_rax(p, real); *p++ = 0xff; *p++ = 0xe0;
  return (size_t)(p - c);
}

/* The same for any function of the game: two whole numbers, the first also as
 * the bits of a float. */
static size_t make_call(uint8_t *c, uint64_t fn, uint32_t a, uint32_t b, uint32_t c3, uint32_t c4, uint64_t note, uint64_t real) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08}, xmm[] = {0xc5, 0xf9, 0x6e, 0xc7},
    done[] = {0x89, 0x41, 0x0c}, out[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
  uint8_t *p = c;
  memcpy(p, in, sizeof(in)); p += sizeof(in);
  *p++ = 0xbf; memcpy(p, &a, 4); p += 4; memcpy(p, xmm, 4); p += 4; *p++ = 0xbe; memcpy(p, &b, 4); p += 4;
  *p++ = 0xba; memcpy(p, &c3, 4); p += 4; *p++ = 0xb9; memcpy(p, &c4, 4); p += 4;
  p = mov_rax(p, fn); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x48; *p++ = 0xb9; memcpy(p, &note, 8); p += 8; memcpy(p, done, sizeof(done)); p += sizeof(done);
  memcpy(p, out, sizeof(out)); p += sizeof(out);
  p = mov_rax(p, real); *p++ = 0xff; *p++ = 0xe0;
  return (size_t)(p - c);
}

/* 32 bytes nobody uses: the very end of the game's own data, filled up to a
 * whole page with zeros. Never beyond it, where memory may still be handed out. */
static uint64_t place_note(int pid, uint64_t base, int n, int own) {
  uint8_t z[64]; uint32_t w, older = 2;
  int i = 0; while(i < n && (vmas[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) i++;
  for(int first = i; i < n && (i == first || vmas[i].start == vmas[i - 1].end); i++) {
    if(i + 1 < n && vmas[i + 1].start == vmas[i].end && (vmas[i + 1].prot & (P_R | P_W | P_X)) == (P_R | P_W)) continue;      /* it goes on */
    if(!plat_in_module(pid, base, vmas[i].end - 0x4000 + 1)) continue;       /* the game's heap, not its data */
    if((vmas[i].prot & (P_R | P_W | P_X)) != (P_R | P_W) || plat_read(pid, vmas[i].end - sizeof(z), z, sizeof(z))) continue;
    int k = 0; while(k < 64 && !z[k]) k++;
    if(k == 64) return vmas[i].end - NOTE;
    memcpy(&w, z + 40, 4);
    if(own && k >= 32 && (w == 1 || w == 2) && !plat_write_data(pid, vmas[i].end - NOTE + 8, &older, 4)) return vmas[i].end - NOTE;      /* word left for an earlier copy of this program */
  }
  return 0;
}

/* Unused room at the end of the game's code. Code that cannot be read (games
 * from the store or a disc) is never written to. */
static int place_cave(track_t *t) {
  uint8_t c[CAVE_LEN], old[512];
  if(t->cave) return t->cave_ok;
  uint64_t sup = plat_symbol(t->pid, VO_LIB, "sceVideoOutIsOutputSupported");
  uint64_t cfg = plat_symbol(t->pid, VO_LIB, "sceVideoOutConfigureOutput");
  int n = module_vmas(t->pid, t->base, vmas, MAX_VMA);
  for(int i = 0; i < n; i++) {
    if(!(vmas[i].prot & P_X) || vmas[i].end - vmas[i].start < 0x4000) continue;
    if(!plat_code_open(t->pid, vmas[i].start)) return 0;
    uint64_t at = vmas[i].end - sizeof(old);
    if(plat_read(t->pid, at, old, sizeof(old))) continue;
    size_t k = 1, own = sizeof(old) - CAVE_LEN; int mine = 0;
    while(k < sizeof(old) && old[k] == old[0]) k++;
    /* or what an earlier copy of this program left there and took out of use */
    if(k >= 32 && k < sizeof(old) && old[own] == 0x48 && old[own + 1] == 0xb8 && old[own + CAVE_LEN - 1] == 0xcc) { k = sizeof(old); mine = 1; }
    if(k < sizeof(old) || (old[0] != 0 && old[0] != 0xcc)) continue;
    /* without the two 120 Hz functions, "open" is not hooked */
    uint64_t note = place_note(t->pid, t->base, n, mine);
    if(!note) plat_log("%s: no room for a note, switches work from the next start", t->tid);
    make_cave(c, t->fn_rate, t->fn_open, sup, cfg, note);
    at += sizeof(old) - CAVE_LEN;
    if(note) {
      static const uint8_t no[] = {0xff, 0x05, 0, 0, 0, 0, 0x31, 0xc0, 0xc3}; int64_t far = (int64_t)(note + 24) - (int64_t)(at + BASE + 6);
      if(far == (int32_t)far) { int32_t d = (int32_t)far; uint32_t zero = 0; memcpy(c + BASE, no, sizeof(no)); memcpy(c + BASE + 2, &d, 4); plat_write_data(t->pid, note + 24, &zero, 4); t->base_mode = -1; }
    }
    if(plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, old, sizeof(c)) || memcmp(old, c, sizeof(c))) continue;
    t->cave = at; t->note = note;
    return t->cave_ok = sup && cfg ? 2 : 1;
  }
  return 0;
}

static int point(track_t *t, uint64_t *at, int n, uint64_t to) {
  int done = 0;
  for(int i = 0; i < n; i++) {
    uint64_t v = 0;
    if(!plat_write_data(t->pid, at[i], &to, 8) && !plat_read(t->pid, at[i], &v, 8) && v == to) done++;
  }
  return done;
}

static const char *eng_name(int e) { return e == ENG_UNREAL ? "Unreal" : e == ENG_UNITY ? "Unity" : "of its own"; }

/* Where the import table has one of the functions above. */
static int find_tick(track_t *t) {
  uint64_t fn[NTICK], at[NTICK] = {0}, hint[NHINT]; int has_hint = 0; char m[480]; size_t w = 0;
  for(int i = 0; i < NBRAKE; i++) t->brake_fn[i] = plat_symbol(t->pid, brakes[i].lib, brakes[i].sym);
  if(t->tick_at) return 1;
  for(int i = 0; i < NTICK; i++) fn[i] = plat_symbol(t->pid, ticks[i].lib, ticks[i].sym);
  for(int i = 0; i < NHINT; i++) hint[i] = plat_symbol(t->pid, hints[i].lib, hints[i].sym);
  int n = module_vmas(t->pid, t->base, vmas, MAX_VMA); uint64_t budget = 256ull << 20;
  for(int i = 0; i < n && budget; i++) {
    if((vmas[i].prot & (P_R | P_X)) != P_R) continue;
    for(uint64_t a = vmas[i].start; a < vmas[i].end && budget; a += CHUNK) {
      size_t len = vmas[i].end - a > CHUNK ? CHUNK : vmas[i].end - a;
      budget -= budget < CHUNK ? budget : CHUNK;
      if(plat_read(t->pid, a, buf, len)) continue;
      for(size_t k = 0; k + 8 <= len; k += 8) {
        uint64_t v; memcpy(&v, buf + k, 8);
        if(!v) continue;
        for(int q = 0; q < NTICK; q++) if(v == fn[q] && !at[q]) at[q] = a + k;
        for(int q = 0; q < NBRAKE; q++) if(v == t->brake_fn[q] && !t->brake_at[q]) t->brake_at[q] = a + k;
        for(int q = 0; q < NHINT; q++) if(v == hint[q]) has_hint |= 1 << q;
      }
    }
    if((at[0] || at[1]) && (at[FIRST_PAD] || at[FIRST_PAD + 1])) break;
  }
  for(int i = FIRST_PAD; i < NTICK && !t->pad_at; i++) if(at[i]) { t->pad_at = at[i]; t->pad_fn = fn[i]; }
  if(!t->told) {
    t->told = 1; m[0] = 0;
    for(int i = 0; i < NTICK; i++) if(at[i] && w < sizeof(m)) w += (size_t)snprintf(m + w, sizeof(m) - w, " %s", ticks[i].sym);
    for(int i = 0; i < NBRAKE; i++) if(t->brake_at[i] && w < sizeof(m)) w += (size_t)snprintf(m + w, sizeof(m) - w, " %s", brakes[i].sym);
    for(int i = 0; i < NHINT; i++) if(has_hint >> i & 1 && w < sizeof(m)) w += (size_t)snprintf(m + w, sizeof(m) - w, " %s", hints[i].sym);
    plat_log("%s: uses%s", t->tid, w ? m : " none of the functions known here");
  }
  t->ncand = 0;
  for(int i = 0; i < FIRST_PAD && t->ncand < 8; i++) if(at[i] && ticks[i].kind != 3) {
    int k = 0; while(k < t->ncand && t->cand[k].at != at[i]) k++;
    if(k == t->ncand) { t->cand[k].at = at[i]; t->cand[k].fn = fn[i]; t->cand[k].kind = ticks[i].kind; t->ncand++; }
  }
  for(int i = 0; i < NTICK; i++) if(at[i]) {
    t->tick_at = at[i]; t->tick_fn = t->home = fn[i]; t->tick_kind = ticks[i].kind;
    plat_log("%s: %s is called at every picture", t->tid, ticks[i].sym);
    return 1;
  }
  return 0;
}

/* From now on the game counts its pictures. */
static void start_count(track_t *t) {
  uint8_t c[CAVE_LEN - COUNT], back[CAVE_LEN - COUNT], *p; static const uint8_t inc[] = {0xf0, 0xff, 0x00}; uint32_t zero = 0;
  t->find_done = 1;
  if(!t->cave || !t->note || !find_tick(t) || t->tick_kind == 3) return;
  memset(c, 0xcc, sizeof(c));
  p = mov_rax(c, t->note + 16); memcpy(p, inc, 3); p += 3; p = mov_rax(p, t->tick_fn); *p++ = 0xff; *p++ = 0xe0;
  if(plat_write_data(t->pid, t->note + 16, &zero, 4) || plat_write_code(t->pid, t->cave + COUNT, c, sizeof(c)) || plat_read(t->pid, t->cave + COUNT, back, sizeof(c)) || memcmp(c, back, sizeof(c))) return;
  if(point(t, &t->tick_at, 1, t->cave + COUNT)) { t->home = t->cave + COUNT; t->counting = 1; t->count_at = 0; }
}

/* The game has several functions for its pictures and does not call this one. */
static void next_tick(track_t *t) {
  if(t->ticking || t->sharp || t->ncand < 2) return;
  point(t, &t->tick_at, 1, t->tick_fn);
  t->cur = (t->cur + 1) % t->ncand; t->counting = 0;
  t->tick_at = t->cand[t->cur].at; t->tick_fn = t->home = t->cand[t->cur].fn; t->tick_kind = t->cand[t->cur].kind;
  start_count(t);
}

static void say_fps(track_t *t, game_t *g, int f) {
  int was = g->fps;
  g->fps = f;
  if(f > was + 5 || f < was - 5) plat_log("%s: %d pictures a second", t->tid, f);
  /* still half of what the TV shows, with nothing in its way: a limit inside */
  t->slow = f >= 20 && f <= 36 ? t->slow + 1 : 0;
}

static uint64_t place_rec(track_t *t, size_t size);
#define STATUS 128
static size_t make_status(uint8_t *c, uint64_t fn, uint32_t handle, uint64_t out, uint64_t note, uint64_t real) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08},
    done[] = {0x89, 0x41, 0x0c}, back[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
  uint8_t *p = c;
  memcpy(p, in, sizeof(in)); p += sizeof(in);
  *p++ = 0xbf; memcpy(p, &handle, 4); p += 4; *p++ = 0x48; *p++ = 0xbe; memcpy(p, &out, 8); p += 8;
  p = mov_rax(p, fn); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x48; *p++ = 0xb9; memcpy(p, &note, 8); p += 8; memcpy(p, done, sizeof(done)); p += sizeof(done);
  memcpy(p, back, sizeof(back)); p += sizeof(back);
  p = mov_rax(p, real); *p++ = 0xff; *p++ = 0xe0;
  return (size_t)(p - c);
}

/* Games made for the PS5 hand their pictures over inside their command lists:
 * there is no function to count. The video output knows how many it has shown,
 * and the game asks it for us where it reads the pad. */
static void use_status(track_t *t) {
  uint32_t word[4];
  if(t->fs || t->sharp || !t->cave || !t->note || !t->pad_at || t->ticking || plat_read(t->pid, t->note, word, 16) || !word[2]) return;
  t->fs = -1; t->fs_fn = plat_symbol(t->pid, VO_LIB, "sceVideoOutGetFlipStatus");
  if(!t->fs_fn || !(t->fs_buf = place_rec(t, STATUS))) { plat_log("%s: its pictures cannot be counted", t->tid); return; }
  if(t->counting) { point(t, &t->tick_at, 1, t->tick_fn); t->home = t->tick_fn; t->counting = 0; }
  t->fs = 1; plat_log("%s: the video output counts its pictures", t->tid);
}

static void read_count(track_t *t, game_t *g, uint64_t now) {
  uint32_t n;
  if(!t->counting || (t->count_at && now - t->count_at < 2000) || plat_read(t->pid, t->note + 16, &n, 4)) return;
  if(t->count_at) {
    say_fps(t, g, (int)((double)(n - t->count) * 1000 / (double)(now - t->count_at) + .5));
    if(n) t->dead = 0; else if(++t->dead >= 3) { t->dead = 0; if(t->ncand > 1 && t->cur + 1 < t->ncand) next_tick(t); else use_status(t); return; }
  }
  t->count = n; t->count_at = now;
}

static size_t make_brake(uint8_t *c, int kind, uint64_t real, uint64_t note) {
  static const uint8_t us[] = {0x8d, 0x87, 0x60, 0xf0, 0xff, 0xff, 0x3d, 0x18, 0x79, 0, 0, 0x77, 0x10,      /* 4000 <= edi <= 35000 ? */
      0x81, 0xef, 0x5c, 0x44, 0, 0, 0xb8, 0xe8, 3, 0, 0, 0x39, 0xc7, 0x0f, 0x4c, 0xf8},                       /* edi = max(edi - 17500, 1000) */
    ns[] = {0x48, 0x83, 0x3f, 0, 0x75, 0, 0x48, 0x8b, 0x47, 0x08, 0x48, 0x2d, 0x00, 0x09, 0x3d, 0, 0x48, 0x3d, 0xc0, 0x05, 0xd9, 0x01, 0x77, 0,
      0x48, 0x83, 0xec, 0x18, 0x48, 0xc7, 0x04, 0x24, 0, 0, 0, 0, 0x48, 0x2d, 0x60, 0xfe, 0xcd, 0, 0xb9, 0x40, 0x42, 0x0f, 0,
      0x48, 0x39, 0xc8, 0x48, 0x0f, 0x4c, 0xc1, 0x48, 0x89, 0x44, 0x24, 0x08, 0x48, 0x89, 0xe7},               /* the same in a time of its own on the stack */
    ns2[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x18, 0xc3}, vb[] = {0xb9, 1, 0, 0, 0, 0xf0, 0x0f, 0xc1, 0x08, 0xf6, 0xc1, 0x01, 0x74, 0x03, 0x31, 0xc0, 0xc3};
  uint8_t *p = c;
  if(kind == 0) { memcpy(p, us, sizeof(us)); p += sizeof(us); }
  if(kind == 1) { memcpy(p, ns, sizeof(ns)); p += sizeof(ns); p = mov_rax(p, real); memcpy(p, ns2, sizeof(ns2)); p += sizeof(ns2); c[5] = (uint8_t)(p - c - 6); c[23] = (uint8_t)(p - c - 24); }
  if(kind == 2) { p = mov_rax(p, note + 20); memcpy(p, vb, sizeof(vb)); p += sizeof(vb); }
  p = mov_rax(p, real); *p++ = 0xff; *p++ = 0xe0;
  return (size_t)(p - c);
}

static void tighten(track_t *t) {
  for(int i = 0; i < NBRAKE; i++) if(t->loose >> i & 1) point(t, &t->brake_at[i], 1, t->brake_fn[i]);
  t->loose = 0;
}

/* A game that stays at 30 with nothing of the system in its way holds itself
 * back. Its ways to wait get shorter, and if that changes nothing within some
 * seconds everything is put back. */
static void loosen(track_t *t) {
  uint8_t c[1024 - 512], back[sizeof(c)]; uint64_t at = t->cave + CAVE_LEN - 1024; size_t k = 1;
  if(!t->cave || !t->note || plat_read(t->pid, at, c, sizeof(c))) return;
  while(k < sizeof(c) && c[k] == c[0]) k++;
  if(((c[0] && c[0] != 0xcc) || k < sizeof(c)) && memcmp(c + sizeof(c) - 4, "v0id", 4)) { plat_log("%s: holds itself back, no room for a way around it", t->tid); return; }
  memset(c, 0xcc, sizeof(c)); memcpy(c + sizeof(c) - 4, "v0id", 4);
  int which = 0;
  for(int i = 0; i < NBRAKE; i++) if(t->brake_at[i]) { make_brake(c + 16 + i * BRAKE_LEN, brakes[i].kind, t->brake_fn[i], t->note); which |= 1 << i; }
  if(!which || plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, back, sizeof(c)) || memcmp(c, back, sizeof(c))) return;
  for(int i = 0; i < NBRAKE; i++) if(which >> i & 1 && point(t, &t->brake_at[i], 1, at + 16 + (uint64_t)i * BRAKE_LEN)) { t->loose |= 1 << i; plat_log("%s: holds itself back, %s made shorter", t->tid, brakes[i].sym); }
}

/* Lets the game make one call for us the next time it calls the function
 * imported at "at". */
static int free_now(track_t *t) {
  uint32_t n;
  if(t->ticking || plat_ms() - t->tick_end < 100) return 0;      /* the last one may still be on its way out of there */
  return !t->tick_end || !t->counting || plat_read(t->pid, t->note + 16, &n, 4) || n - t->end_count >= 2;
}
static int begin(track_t *t, uint64_t at, uint64_t home, const uint8_t *c, size_t len) {
  uint8_t back[TICK_LEN]; uint32_t unset = UNSET;
  if(len > TICK_LEN || plat_write_data(t->pid, t->note + 12, &unset, 4) || plat_write_code(t->pid, t->cave + TICK, c, len) || plat_read(t->pid, t->cave + TICK, back, len) || memcmp(c, back, len)) return 0;
  t->now_at = at; t->now_home = home; t->tick_since = plat_ms();
  return t->ticking = point(t, &t->now_at, 1, t->cave + TICK);
}
static void end(track_t *t) {
  if(t->ticking) {
    point(t, &t->now_at, 1, t->now_home); t->tick_end = plat_ms();
    if(t->counting) plat_read(t->pid, t->note + 16, &t->end_count, 4);
  }
  t->ticking = t->nowcall = 0;
}

/* Has the running game ask the system for this rate, once, at its next picture. */
static int can_force(track_t *t) {
  uint32_t word[4];
  if(!t->note || !t->cave || plat_read(t->pid, t->note, word, 16) || !find_tick(t)) return 0;
  return t->tick_kind == 1 || t->tick_kind == 2 || word[2];            /* or its handle is not known */
}
static int force(track_t *t, uint32_t n) {
  uint8_t c[TICK_LEN]; uint32_t word[4];
  if(!can_force(t) || plat_read(t->pid, t->note, word, 16)) return 0;
  t->forced = (int)n + 1;
  if(t->by_pad && word[2] && t->pad_at) {
    uint64_t real = t->pad_at == t->tick_at ? t->home : t->pad_fn;
    return begin(t, t->pad_at, real, c, make_tick(c, 3, word[0], n, t->fn_rate, t->note, real));
  }
  return begin(t, t->tick_at, t->home, c, make_tick(c, t->tick_kind, word[0], n, t->fn_rate, t->note, t->home));
}

/* Functions of the engine wait here for the thread that reads the pad, which
 * is the one the game itself runs on. */
static int ask_engine4(track_t *t, const char *name, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
  uint64_t fn = t->ncall < 8 ? unity_function(t->pid, t->base, name) : 0;
  if(!fn) { plat_log("%s: %s was not found", t->tid, name); return 0; }
  t->call[t->ncall].c = c; t->call[t->ncall].d = d;
  t->call[t->ncall].fn = fn; t->call[t->ncall].a = a; t->call[t->ncall].b = b; t->call[t->ncall++].what = name;
  return 1;
}
static void ask_engine(track_t *t, const char *name, uint32_t a, uint32_t b) { ask_engine4(t, name, a, b, 0, 0); }
static void next_call(track_t *t) {
  uint8_t c[TICK_LEN];
  if(!t->ncall || t->ask_rate || !free_now(t) || !t->note || !t->cave) return;
  find_tick(t);
  if(!t->pad_at) { plat_log("%s: no look at the pad to go by", t->tid); t->ncall = 0; return; }
  if(begin(t, t->pad_at, t->pad_at == t->tick_at ? t->home : t->pad_fn, c, make_call(c, t->call[0].fn, t->call[0].a, t->call[0].b, t->call[0].c, t->call[0].d, t->note, t->pad_at == t->tick_at ? t->home : t->pad_fn))) t->nowcall = 1;
  else t->ncall = 0;
}

static const char WIDTH[] = "UnityEngine.Screen::get_width", HEIGHT[] = "UnityEngine.Screen::get_height";
static void sharp_answer(track_t *t, uint32_t r);

static void ask_status(track_t *t, uint64_t now) {
  uint8_t c[TICK_LEN]; uint32_t word[4];
  if(t->fs != 1 || now < t->fs_next || t->ncall || t->ask_rate || !free_now(t) || plat_read(t->pid, t->note, word, 16)) return;
  uint64_t real = t->pad_at == t->tick_at ? t->home : t->pad_fn;
  if(begin(t, t->pad_at, real, c, make_status(c, t->fs_fn, word[0], t->fs_buf, t->note, real))) t->nowcall = 3;
  t->fs_next = now + 2000;
}
static void status_answer(track_t *t, game_t *g, uint32_t r) {
  uint64_t n, now = plat_ms();
  if(r || plat_read(t->pid, t->fs_buf, &n, 8)) { t->fs = -1; plat_log("%s: the video output does not say (0x%x)", t->tid, r); return; }
  /* after a pause behind this app the time does not count */
  if(t->fs_when && n >= t->fs_count && now - t->fs_when < 4000) say_fps(t, g, (int)((double)(n - t->fs_count) * 1000 / (double)(now - t->fs_when) + .5));
  t->fs_count = n; t->fs_when = now;
}

static void after_force(track_t *t, game_t *g) {
  uint32_t r = UNSET;
  if(plat_read(t->pid, t->note + 12, &r, 4) || r == UNSET) {      /* it may be suspended behind this app: no hurry */
    if(plat_ms() - t->tick_since < 3000) return;
    /* or it never calls that function: the other way, by turns, until one of them answers */
    if(t->nowcall == 3) { end(t); t->fs_next = plat_ms() + 1000; t->fs_when = 0; }
    else if(!t->nowcall && t->forced && t->pad_at && t->pad_at != t->tick_at) { end(t); t->by_pad ^= 1; t->ask_rate = t->forced; }
    return;
  }
  if(t->nowcall == 2) { end(t); sharp_answer(t, r); return; }
  if(t->nowcall == 3) { end(t); status_answer(t, g, r); return; }
  if(t->nowcall) {
    plat_log("%s: %s(0x%x, %u) done", t->tid, t->call[0].what, t->call[0].a, t->call[0].b);
    if(t->call[0].what == WIDTH) { if(t->rz == 1) t->rz_w = (int)r; else t->rz_got = (int)r; }
    if(t->call[0].what == HEIGHT) { if(t->rz == 1) { t->rz_h = (int)r; t->rz = 2; } else if(t->rz == 4) t->rz = 5; }
    memmove(t->call, t->call + 1, sizeof(t->call) - sizeof(t->call[0])); t->ncall--; end(t); return;
  }
  end(t); g->live = r ? 2 : 1;
  plat_log("%s: rate asked for in the running game, answer 0x%x, %llu ms", t->tid, r, (unsigned long long)(plat_ms() - t->tick_since));
}

/* The switch was moved while the game runs. */
static void turn(track_t *t, game_t *g, int on, uint64_t now) {
  uint32_t word[4] = {0};
  if(t->note) plat_read(t->pid, t->note, word, 16);
  uint64_t to = t->cave ? t->cave + (on ? 0 : PASS) : on ? plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode") : t->fn_rate;
  int n = to ? point(t, t->rate_at, t->nrate, to) : 0;
  /* off again needs to know what the game had asked for */
  int live = n && (on || word[2]) && can_force(t);
  t->ask_rate = live ? (int)(on ? 0 : word[1]) + 1 : 0;
  t->changed = 0;
  if(n) t->lifted = on; else t->retry = now + 1000;
  g->state = !n ? ST_FAIL : on ? ST_LIFTED : ST_OFF;
  g->live = live ? 3 : 2;
  if(!n) return;
  plat_log("%s: turned %s in the running game%s", t->tid, on ? "on" : "off", live ? "" : ", for what it asks from now on");
}

static void smooth(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 0);
  if(!g || g->engine != ENG_UNITY) return;
  int want = g->smooth != 2 && t->lifted;
  if(want && un_pid != t->pid) { unity_reset(&un); un_pid = t->pid; }
  if(un_pid != t->pid) return;
  if(!want) { unity_off(&un, t->pid); un_pid = 0; g->sm_state = g->sm_hz = 0; return; }
  int was = g->sm_hz;
  g->sm_state = unity_step(&un, t->pid, now);
  g->sm_hz = g->sm_state == UN_ON ? (int)(un.hz + .5f) : 0;       /* only what was measured is said */
  if(!t->counting && t->fs != 1) g->fps = g->sm_hz && un.pic > 0 ? (int)(1 / un.pic + .5f) : 0;
  if(!was && g->sm_hz) plat_say("%s: %s %d/s", g->name, say()->movement, g->sm_hz);
}

static void own_limit(track_t *t, game_t *g, uint64_t now) {
  if(!t->counting && t->fs != 1) return;
  if(!t->lifted) {
    if(t->bare && allowed(g)) return;         /* only being measured so far */
    if(t->loose) tighten(t);
    if(t->asked) { t->asked = 0; t->ncall = t->nowcall ? 1 : 0; ask_engine(t, "UnityEngine.Application::set_targetFrameRate", 30, 0); }
    t->own_limit = t->slow = t->own_tries = t->asks = 0; t->loose_at = 0; g->own_limit = 0; return;
  }
  if(!t->own_limit && t->slow >= 4) {
    if(g->engine == ENG_UNITY && un_pid == t->pid && un.state == UN_ON && (!t->loose_at || (now - t->loose_at > 20000 && t->asks < 8))) {      /* the engine's own way first; a new scene may set it again */
      t->asks++; t->loose_at = t->changed = now; t->slow = 0; t->asked = 1;
      ask_engine(t, "UnityEngine.Application::set_targetFrameRate", 60, 0); ask_engine(t, "UnityEngine.QualitySettings::set_vSyncCount", 1, 0); return;
    }
    t->own_tries++; loosen(t); t->own_limit = 1; t->loose_at = now; t->slow = 0; if(t->loose) t->changed = now;
  } else if(t->own_limit == 1 && now - t->loose_at > 9000) {
    if(t->slow >= 3) { tighten(t); t->own_limit = 2; plat_log("%s: no faster for it, put back", t->tid); } else t->own_limit = 3;
  } else if(t->own_limit == 2 && t->slow == 0 && g->fps > 40) t->own_limit = 0;       /* it was only this part of the game */
  else if(t->own_limit == 2 && t->slow >= 4 && t->own_tries < 3 && now - t->loose_at > (t->own_tries == 1 ? 60000 : 180000)) t->own_limit = 0;       /* a film or a heavy place may have been in the way */
  g->own_limit = t->own_limit == 2;
}

/* --- Sharpening for PS4 games of any engine -------------------------------
 * The finished picture is made sharper on the graphics chip, between the game's
 * last command list and its way to the TV (gpu/blob.c, gpu/sharp.ll). For that
 * the game must be caught at its start, when it tells the system about its
 * pictures (gpu/reg.c), and it must lend some memory. Only for games whose
 * owner switched it on; nothing of this happens in others. */
enum { SH_NONE, SH_LISTEN, SH_NEO, SH_ROOM, SH_MEM, SH_EXEC, SH_WAIT, SH_ON, SH_FAIL, SH_LATE };
#define VIDEO (CAVE_LEN - 1536)          /* 512 bytes of code, before those of the brakes */
#define VCALL 256
#define SETTLED 25000            /* by then a game has taken the memory it needs */

static void sharp_fail(track_t *t, const char *why) { uint32_t off = 0; if(t->block) plat_write_data(t->pid, t->block + 4, &off, 4); t->sharp = SH_FAIL; plat_log("%s: sharpening not possible: %s", t->tid, why); }

/* Room for what is written down: zeros at the end of the game's data, in front
 * of the note. */
static uint64_t place_rec(track_t *t, size_t size) {
  uint8_t z[384]; size_t n = ((size + 15) & ~(size_t)15) + 32;           /* no more than needed, as close to the end as can be: the game's own data may begin right before */
  if(!t->note || n > sizeof(z) || plat_read(t->pid, t->note - n, z, n)) return 0;
  for(size_t i = 0; i < n; i++) if(z[i]) return 0;
  return t->note - n + 32;
}

static void sharp_listen(track_t *t) {
  uint8_t c[512], back[512]; uint64_t at = t->cave + VIDEO, fn = plat_symbol(t->pid, VO_LIB, "sceVideoOutRegisterBuffers");
  _Static_assert(sizeof(gpu_reg) <= VCALL && sizeof(rec_t) <= 384 - 48, "size");
  if(!t->cave || !fn) { sharp_fail(t, "no room or no such function"); return; }
  if(plat_read(t->pid, at, c, sizeof(c))) { sharp_fail(t, "code not readable"); return; }
  for(size_t i = 1; i < sizeof(c); i++) if(c[i] != c[0] || (c[0] && c[0] != 0xcc)) { sharp_fail(t, "no room at the end of the code"); return; }
  if(!(t->rec = place_rec(t, sizeof(rec_t)))) { sharp_fail(t, "no room at the end of the data"); return; }
  int n = module_vmas(t->pid, t->base, vmas, MAX_VMA);
  for(int i = 0; i < n && !t->reg_at; i++) {
    if((vmas[i].prot & (P_R | P_X)) != P_R) continue;
    for(uint64_t a = vmas[i].start; a < vmas[i].end && !t->reg_at && a < vmas[i].start + (64u << 20); a += CHUNK) {
      size_t len = vmas[i].end - a > CHUNK ? CHUNK : vmas[i].end - a;
      if(plat_read(t->pid, a, buf, len)) continue;
      for(size_t k = 0; k + 8 <= len; k += 8) if(!memcmp(buf + k, &fn, 8)) { t->reg_at = a + k; break; }
    }
  }
  if(!t->reg_at) { sharp_fail(t, "the game does not name its pictures itself"); return; }
  memset(c, 0xcc, sizeof(c)); memcpy(c, gpu_reg, sizeof(gpu_reg));
  for(size_t i = 0; i + 8 <= sizeof(gpu_reg); i++) {
    static const uint64_t a = 0x1122334455667788ull, b = 0x1099aabbccddeeffull;
    if(!memcmp(gpu_reg + i, &a, 8)) memcpy(c + i, &t->rec, 8);
    if(!memcmp(gpu_reg + i, &b, 8)) memcpy(c + i, &fn, 8);
  }
  if(plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, back, sizeof(c)) || memcmp(c, back, sizeof(c)) || !point(t, &t->reg_at, 1, at)) { sharp_fail(t, "could not be written"); return; }
  t->reg_fn = fn; t->sharp = SH_LISTEN; plat_log("%s: listening for its pictures", t->tid);
}

/* One call with up to six arguments, by way of the per-picture import. */
static int video_call(track_t *t, uint64_t fn, const uint64_t a[6]) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08}, reg[6][2] = {{0x48, 0xbf}, {0x48, 0xbe}, {0x48, 0xba}, {0x48, 0xb9}, {0x49, 0xb8}, {0x49, 0xb9}},
    out[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
  uint8_t c[256], back[256], *p = c; uint64_t at = t->cave + VIDEO + VCALL; uint32_t unset = UNSET;
  if(!fn) return 0;
  memset(c, 0xcc, sizeof(c)); memcpy(p, in, sizeof(in)); p += sizeof(in);
  for(int i = 0; i < 6; i++) { memcpy(p, reg[i], 2); memcpy(p + 2, &a[i], 8); p += 10; }
  p = mov_rax(p, fn); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x48; *p++ = 0xb9; uint64_t done = t->note + 12; memcpy(p, &done, 8); p += 8; *p++ = 0x89; *p++ = 0x01;        /* mov [rcx],eax */
  memcpy(p, out, sizeof(out)); p += sizeof(out);
  p = mov_rax(p, t->home); *p++ = 0xff; *p++ = 0xe0;
  if(plat_write_data(t->pid, t->note + 12, &unset, 4) || plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, back, sizeof(c)) || memcmp(c, back, sizeof(c))) return 0;
  t->now_at = t->tick_at; t->now_home = t->home; t->tick_since = plat_ms(); t->nowcall = 2;
  return t->ticking = point(t, &t->now_at, 1, at);
}

#define SPARE (64ull << 20)              /* what must be left for the game */
static uint64_t pitch_of(const rec_t *r) { return ((uint64_t)r->attr.pitch + 127) & ~127ull; }

static uint64_t sharp_size(const rec_t *r) { return (pitch_of(r) * ((r->attr.height + 127) & ~127u) * 4 + BLOB_SIZE + 0x20000 + 0x3fff) & ~0x3fffull; }

/* Called when one of the calls above has come back. */
static void sharp_ready(track_t *t);
static void sharp_answer(track_t *t, uint32_t r) {
  rec_t rec;
  if(plat_read(t->pid, t->rec, &rec, sizeof(rec))) { sharp_fail(t, "its notes are gone"); return; }
  if(t->sharp == SH_NEO) { t->neo = r == 1 && t->base_mode != 1; t->sharp = SH_ROOM; return; }
  if(t->sharp == SH_ROOM) {                    /* a game that runs out of memory later closes */
    uint64_t zero = 0, need = sharp_size(&rec) + SPARE; char m[96];
    plat_log("%s: %llu MB of memory free, %llu wanted", t->tid, (unsigned long long)rec.out >> 20, (unsigned long long)need >> 20);
    if(r || rec.out < need) { snprintf(m, sizeof(m), "it would leave the game too little memory"); sharp_fail(t, m); return; }
    plat_write_data(t->pid, t->rec + offsetof(rec_t, out), &zero, 8); t->sharp = SH_MEM; return;
  }
  if(t->sharp == SH_EXEC) { if(r) sharp_fail(t, "its code cannot be set apart"); else sharp_ready(t); return; }
  if(r || !rec.out) { char m[64]; snprintf(m, sizeof(m), "the game has no memory to spare (0x%x)", r); sharp_fail(t, m); return; }
  t->block = (rec.out + 0x3fff) & ~0x3fffull; t->tmp = (t->block + BLOB_SIZE + 0xffff) & ~0xffffull;
  static uint8_t img[BLOB_SIZE]; memset(img, 0, sizeof(img)); state_t *s = (state_t *)img;
  s->magic = BLOB_MAGIC; s->on = 0; s->nbuf = rec.num; s->alt = (uint32_t)t->neo; s->attr = rec.attr; memcpy(s->buf, rec.buf, sizeof(s->buf)); s->tmp = t->tmp; s->submit = t->home; s->rec = t->rec;
  memcpy(img + BLOB_CODE, gpu_blob, sizeof(gpu_blob)); memcpy(img + BLOB_GPU + GPU_COPY, gpu_copy, sizeof(gpu_copy)); memcpy(img + BLOB_GPU + GPU_SHARP, gpu_sharp, sizeof(gpu_sharp));
  if(plat_write_data(t->pid, t->block, img, sizeof(img)) || plat_read(t->pid, t->block, buf, sizeof(img)) || memcmp(buf, img, sizeof(img))) { sharp_fail(t, "could not be put into the game"); return; }
  t->sharp = SH_EXEC;
}

/* The game has set the page of code apart from the rest: only that one is made to run. */
static void sharp_ready(track_t *t) {
  rec_t rec; uint64_t at = t->block + BLOB_CODE; int n = plat_vmas(t->pid, vmas, MAX_VMA), alone = 0;
  for(int i = 0; i < n; i++) alone |= vmas[i].start == at && vmas[i].end == at + 0x4000;
  if(!alone || plat_read(t->pid, t->rec, &rec, sizeof(rec)) || plat_make_code(t->pid, at, 0x4000)) { sharp_fail(t, "its code cannot be made to run"); return; }
  if(!point(t, &t->tick_at, 1, t->block + BLOB_CODE)) { sharp_fail(t, "could not be put in its way"); return; }
  t->home = t->block + BLOB_CODE; t->sharp = SH_WAIT; t->sharp_at = plat_ms();
  plat_log("%s: %u x %u, %u pictures, %s, format 0x%x, pro %d: sharpening ready at 0x%llx", t->tid, rec.attr.width, rec.attr.height, rec.num, rec.attr.linear ? "in lines" : "in tiles", rec.attr.format, t->neo, (unsigned long long)t->block);
}

static void sharpen(track_t *t, game_t *g, uint64_t now) {
  int want = !!(g->gfx & GFX_SHARP); rec_t rec; uint32_t w[4];
  if(t->tid[0] != 'C' || g->engine == ENG_UNREAL) return;
  if(!t->sharp) {
    if(!want) return;
    if(t->old || now - t->born > 2500) { t->sharp = SH_LATE; plat_log("%s: sharpening starts the next time the game is opened", t->tid); }
    else sharp_listen(t);
  }
  g->gfx_can |= GFX_SHARP;
  g->sharp = t->sharp == SH_FAIL ? 3 : t->sharp == SH_LATE ? 4 : want && t->sharp == SH_ON ? 2 : want ? 1 : 0;
  if(t->sharp == SH_LISTEN && t->counting && !t->ask_rate && free_now(t) && now - t->born > SETTLED) {
    if(t->tick_kind != 2) { sharp_fail(t, "it hands over its pictures in another way"); return; }
    if(plat_read(t->pid, t->rec, &rec, sizeof(rec)) || !rec.set) { if(now - t->born > 60000) sharp_fail(t, "it never named its pictures"); return; }
    if(rec.attr.width < 640 || rec.attr.width > 3840 || rec.attr.height < 360 || rec.attr.height > 2160 || rec.attr.pitch < rec.attr.width || rec.attr.pitch > 4096 || !rec.num || rec.num > 16) { sharp_fail(t, "pictures of an unknown kind"); return; }
    static const uint64_t none[6]; if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode"), none)) sharp_fail(t, "no call"); else t->sharp = SH_NEO;
  } else if(t->sharp == SH_ROOM && !t->ask_rate && free_now(t)) {
    uint64_t a[6] = {t->rec + offsetof(rec_t, out), 0, 0, 0, 0, 0};
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelAvailableFlexibleMemorySize"), a)) sharp_fail(t, "no call");
  } else if(t->sharp == SH_MEM && !t->ask_rate && free_now(t)) {
    if(plat_read(t->pid, t->rec, &rec, sizeof(rec))) { sharp_fail(t, "its notes are gone"); return; }
    uint64_t size = sharp_size(&rec);
    uint64_t a[6] = {t->rec + offsetof(rec_t, out), size, 0x33, 0, 0, 0};            /* for the processor and for the graphics chip */
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelMapFlexibleMemory"), a)) sharp_fail(t, "no call");
  } else if(t->sharp == SH_EXEC && !t->ask_rate && free_now(t)) {
    uint64_t a[6] = {t->block + BLOB_CODE, 0x4000, 1, 0, 0, 0};          /* read only, which is always allowed, splits it off */
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelMprotect"), a)) sharp_fail(t, "no call");
  } else if((t->sharp == SH_WAIT || t->sharp == SH_ON) && now >= t->sharp_at) {
    t->sharp_at = now + 500;
    if(plat_read(t->pid, t->block + 4, &w[0], 4)) { sharp_fail(t, "its memory is gone"); return; }
    if((int)w[0] != want) { w[0] = (uint32_t)want; plat_write_data(t->pid, t->block + 4, w, 4); plat_log("%s: sharpening %s", t->tid, want ? "on" : "off"); }
    if(!plat_read(t->pid, t->block + offsetof(state_t, seq), w, 16) && w[1] != t->sharp_seen) { if(t->sharp == SH_WAIT) plat_log("%s: first pictures sharpened (%u, %u left alone, why %u)", t->tid, w[1], w[2], w[3]); t->sharp_seen = w[1]; t->sharp = SH_ON; }
    else if(want && t->sharp == SH_WAIT && w[2] > 600) { char m[64]; snprintf(m, sizeof(m), "its pictures are left alone, reason %u", w[3]); sharp_fail(t, m); }
  }
}

static void sharp_out(track_t *t) {
  uint32_t off = 0;
  if(t->block) plat_write_data(t->pid, t->block + 4, &off, 4);
  if(t->reg_at) point(t, &t->reg_at, 1, t->reg_fn);
}

/* Unity draws at the resolution the game asks for, and the output makes it fit
 * the TV. First it is asked for its own, then for so many % of that. */
static void resize(track_t *t, game_t *g, uint64_t now) {
  int res = g->res && !g_hot ? g->res : 100;
  g->gfx_can |= GFX_RES;
  if(now - un.since < 5000 || t->ncall || t->nowcall || now < t->rz_at) return;
  if(!t->rz) {
    if(res == 100) return;
    t->rz = ask_engine4(t, WIDTH, 0, 0, 0, 0) && ask_engine4(t, HEIGHT, 0, 0, 0, 0) ? 1 : 9; t->rz_now = 100; g->res_state = t->rz == 1 ? 1 : 3; return;
  }
  if(t->rz == 1 || t->rz == 4) { t->rz = 9; g->res_state = 3; return; }          /* the game never got to answer */
  if(t->rz == 2 && (t->rz_w < 640 || t->rz_w > 3840 || t->rz_h < 360 || t->rz_h > 2160)) { plat_log("%s: resolution %d x %d makes no sense", t->tid, t->rz_w, t->rz_h); t->rz = 9; g->res_state = 3; }
  if(t->rz == 5) {                                          /* did it do it? */
    int w = t->rz_w * t->rz_now / 100; if(w > 3840) w = 3840;
    g->res_state = t->rz_got > w - 16 && t->rz_got < w + 16 ? 2 : 3; t->rz = 2;
    plat_log("%s: is %d wide now%s", t->tid, t->rz_got, g->res_state == 2 ? "" : ", it does not change");
  }
  if(t->rz == 3) { t->rz = ask_engine4(t, WIDTH, 0, 0, 0, 0) && ask_engine4(t, HEIGHT, 0, 0, 0, 0) ? 4 : 9; return; }
  if(t->rz != 2 || res == t->rz_now) return;
  int k = res; if(t->rz_w * k > 3840 * 100) k = 3840 * 100 / t->rz_w;           /* there is no memory for more */
  uint32_t w = (uint32_t)(t->rz_w * k / 100) & ~7u, h = (uint32_t)(t->rz_h * k / 100) & ~7u;
  if(res == 100) { w = (uint32_t)t->rz_w; h = (uint32_t)t->rz_h; }
  plat_log("%s: from %d x %d to %u x %u", t->tid, t->rz_w, t->rz_h, w, h);
  if(!ask_engine4(t, "UnityEngine.Screen::SetResolution", w, h, 1, 0)) { t->rz = 9; g->res_state = 3; return; }
  t->rz_now = res; t->rz = 3; t->rz_at = now + 2000; t->changed = now; g->res_state = 1;
}

/* The picture, in games of the engines we know. */
static void picture(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 0);
  if(!g || !t->rate_done) return;
  if(t->bare) {                 /* measured first, and only touched if it really shows 30 */
    int on = allowed(g);
    if(on && !t->bare_try) { t->bare_try = 1; if(place_cave(t)) t->find_done = 0; }
    int want = on && (t->lifted || t->slow >= 4);
    if(want && !t->lifted) { t->changed = now; find_engine(t, g); plat_log("%s: shows 30 without asking for it, engine %s", t->tid, eng_name(g->engine)); }
    t->lifted = want;
  }
  if(!t->find_done && !t->ticking && now - t->born > 3000) start_count(t);
  /* it had asked before the import was changed */
  if(!t->checked && !t->bare && t->lifted && t->counting && g->fps > 0 && !t->ticking && !t->ask_rate) {
    uint32_t word[4]; t->checked = 1;
    if(!plat_read(t->pid, t->note, word, 16) && !word[2] && can_force(t)) { t->ask_rate = 1; plat_log("%s: had asked for its rate before, asked again", t->tid); }
  }
  if(g->engine != ENG_UNREAL && t->tid[0] == 'C') g->gfx_can = 0;
  if(g->engine == ENG_UNKNOWN) {         /* a normal PS4 or a Pro, or how big the TV is: asked for at the start */
    uint32_t n = 0; int want = g->res && g->res < 100;
    g->gfx_can |= GFX_RES;
    if(want != (t->base_mode == 1)) g->res_state = 4;
    else if(!want) g->res_state = 0;
    else if(!plat_read(t->pid, t->note + 24, &n, 4) && n) { if(g->res_state != 2) plat_log("%s: asked %u times what it runs on", t->tid, n); g->res_state = 2; }
    else g->res_state = now - t->born > 30000 ? 3 : 1;
  }
  read_count(t, g, now);
  if(t->find_done && !t->counting && !t->fs && now - t->born > 8000) use_status(t);
  ask_status(t, now);
  if(g->engine == ENG_UNREAL) {
    int want = g->gfx | (t->lifted ? UE_LIMIT : 0) | (g->res && !g_hot ? g->res << RES_SHIFT : 0);
    if(want && ue_pid != t->pid) { unreal_reset(&ue); ue_pid = t->pid; }
    if(ue_pid == t->pid) {
      g->gfx_state = unreal_step(&ue, t->pid, want, now); g->gfx_can = 0;
      static const uint8_t group[] = {0, 0, GFX_SHARP, GFX_RES, GFX_RES, GFX_RES, GFX_TEX, GFX_TEX, GFX_TEX, GFX_BLUR, GFX_BLUR};
      for(int i = 0; i < UE_VARS; i++) if(ue.v[i].at) g->gfx_can |= group[i];
    }
  } else if(g->engine == ENG_UNITY && un_pid == t->pid && un.state == UN_ON) {
    int tex = !!(g->gfx & GFX_TEX);
    if(tex != t->gfx_done && now - un.since > 5000) {
      t->gfx_done = tex;
      ask_engine(t, "UnityEngine.Texture::SetGlobalAnisotropicFilteringLimits", tex ? 16 : (uint32_t)-1, tex ? 16 : (uint32_t)-1);
      ask_engine(t, "UnityEngine.QualitySettings::set_anisotropicFiltering", tex ? 2 : 1, 0);
      g->gfx_state = t->ncall ? UE_ON : UE_FAIL;
    }
    g->gfx_can = GFX_TEX;
    resize(t, g, now);
  }
  sharpen(t, g, now);
  if(g->engine == ENG_UNKNOWN && allowed(g) && now - t->born > 20000) {        /* does it still go at its own speed? Also where its pictures cannot be counted */
    if(ck_pid != t->pid && !ck_pid) { clock_reset(&ck); ck_pid = t->pid; }
    if(ck_pid == t->pid) clock_step(&ck, t->pid, t->tid, t->base, now);
  }
  own_limit(t, g, now);
  next_call(t);
}

/* PS5 games ask how big the picture on the TV is, and some draw no more than
 * that. The system's answer, with 1920 x 1080 in place of anything bigger. */
static uint64_t small_tv(track_t *t) {
  static const uint8_t in[] = {0xff, 0x05, 0, 0, 0, 0, 0x56}, out[] = {0xff, 0xd0, 0x5e, 0x85, 0xc0, 0x75, 0x23, 0x81, 0x3e, 0x80, 0x07, 0, 0, 0x76, 0x1b,
    0xc7, 0x06, 0x80, 0x07, 0, 0, 0xc7, 0x46, 0x04, 0x38, 0x04, 0, 0, 0xc7, 0x46, 0x08, 0x80, 0x07, 0, 0, 0xc7, 0x46, 0x0c, 0x38, 0x04, 0, 0, 0xc3};
  uint8_t c[64], old[512]; uint64_t at = t->cave + CAVE_LEN - 1536; int64_t far = (int64_t)(t->note + 24) - (int64_t)(at + 6); int32_t d = (int32_t)far;
  if(far != d || plat_read(t->pid, at, old, sizeof(old))) return 0;
  for(size_t i = 1; i < sizeof(old); i++) if(old[i] != old[0] || (old[0] && old[0] != 0xcc)) return 0;
  memset(c, 0xcc, sizeof(c)); memcpy(c, in, sizeof(in)); memcpy(c + 2, &d, 4); memcpy(mov_rax(c + sizeof(in), t->fn_neo), out, sizeof(out));
  _Static_assert(sizeof(in) + 10 + sizeof(out) <= sizeof(c), "size");
  return !plat_write_code(t->pid, at, c, sizeof(c)) && !plat_read(t->pid, at, old, sizeof(c)) && !memcmp(c, old, sizeof(c)) ? at : 0;
}

static void lift(track_t *t, game_t *g, int on, uint64_t now) {
  t->rate_done = 1; t->bare = t->hunt = 0;
  /* without room for code, a function that does nothing and returns 0. While
   * it is off the game only leaves word of what it asks for, so that it can be
   * turned on later without starting it again */
  uint64_t to = place_cave(t) ? t->cave + (on ? 0 : PASS) : on ? plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode") : t->fn_rate;
  int n = to ? point(t, t->rate_at, t->nrate, to) : 0;
  find_engine(t, g); remember(t);
  g->state = !n ? ST_FAIL : on ? ST_LIFTED : ST_OFF;
  t->lifted = on && n > 0; g->live = 0;
  if(!on) return;
  if(n && t->old) { t->ask_rate = can_force(t); g->live = t->ask_rate ? 3 : 2; }          /* it had asked before anyone listened */
  if(n) { t->changed = now; plat_say("%s: %s%s%s", g->name, say()->lifted, g->engine ? "" : ". ", g->engine ? "" : say()->fast); }
  plat_log("%s: engine %s, limit %s (%d of %d, %s)", t->tid, eng_name(g->engine), n ? "lifted" : "NOT lifted", n, t->nrate, t->cave ? "code" : "no code");
}

/* It does not ask, at least not yet. */
static void no_rate(track_t *t, game_t *g, uint64_t now) {
  g->state = ST_NOLIMIT; plat_log("%s: does not ask the system for a frame rate", t->tid);
  t->rate_done = t->bare = 1;
  if(t->base && t->fn_rate) { t->hunt = 1; t->again = now + 30000; }
}

static void step(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 1);
  if(!g || now < t->next) return;
  g->running = 1;
  if(g->bad == 1 && t->changed && now - t->changed > CRASH_MS) { g->bad = 0; config_save(); }     /* it was fine after all */
  int late = now - t->born > FIND_MS, on = allowed(g);
  if(t->ticking) after_force(t, g);
  if(t->ask_rate && free_now(t)) { if(!force(t, (uint32_t)t->ask_rate - 1)) g->live = 2; t->ask_rate = 0; }
  if(g->bad > 1 && !on && !t->rate_done) { t->old = 1; g->state = ST_OFF; t->next = now + 200; return; }       /* closed twice: not touched at all */
  if(t->rate_done && t->nrate && t->lifted != on && (g->state != ST_FAIL || now >= t->retry)) {
    if(t->nowcall == 2 && t->sharp == SH_NEO) t->sharp = SH_LISTEN;      /* ask that again */
    end(t);        /* moved again before the game got to it */
    turn(t, g, on, now);
  }
  if(t->hunt && now >= t->again && !t->ticking) {          /* a few more looks, for modules loaded with the first level */
    if(g->fps > 40 || ++t->hunts > 3) t->hunt = 0;
    else if(find_slots(t, g, 1)) { plat_log("%s: asks for a frame rate after all", t->tid); t->old = 1; lift(t, g, on, now); }
    else t->again = now + 30000ull * (uint64_t)(t->hunts + 1);
  }
  int want_hz = g->hz120 && on && !t->hz_done;
  if(t->rate_done && !want_hz) { t->next = now + (t->ticking || t->ask_rate ? 10 : 100); return; }
  if(!t->base) t->base = plat_module(t->pid, "eboot.bin");
  if(t->base && !t->fn_rate) {
    t->fn_rate = plat_symbol(t->pid, VO_LIB, "sceVideoOutSetFlipRate");
    t->fn_open = plat_symbol(t->pid, VO_LIB, "sceVideoOutOpen");
    t->fn_neo = t->tid[0] == 'C' ? plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode") : plat_symbol(t->pid, VO_LIB, "sceVideoOutGetResolutionStatus");
  }
  if(!t->rate_done && t->base && t->fn_rate && (!t->seen || t->deep)) {
    /* it asks which PS4 it runs on right at the start: hold it for a moment */
    int hold = !t->old && !t->deep && t->fn_neo && g->met && g->res && g->res < 100 && g->engine == ENG_UNKNOWN;
    if(hold) plat_freeze(t->pid, 1);
    int f = find_slots(t, g, t->deep); t->seen |= f;
    if(hold && t->nneo && t->eng != ENG_UNITY && t->eng != ENG_UNREAL && place_cave(t) && t->base_mode == -1) {
      uint64_t to = t->tid[0] == 'C' ? t->cave + BASE : small_tv(t);
      t->base_mode = to && point(t, t->neo_at, t->nneo, to) > 0; if(t->base_mode) t->changed = now;
      plat_log("%s: %s", t->tid, !t->base_mode ? "could not be told of a smaller machine" : t->tid[0] == 'C' ? "is told that this is a normal PS4" : "is told that the TV has 1080 lines");
    }
    if(hold) plat_freeze(t->pid, 0);
  }
  if(!t->seen) {
    if(!late) { if(!t->rate_done) g->state = ST_WAIT; t->next = now + 20; return; }
    if(!t->rate_done) no_rate(t, g, now);
    if(want_hz) g->hz_state = 2;
    t->hz_done = 1;
    return;
  }
  if(want_hz) {
    int c = t->nopen ? place_cave(t) : 0;
    int ok = c == 2 && point(t, t->open_at, t->nopen, t->cave + OPEN);
    g->hz_state = ok ? 1 : 2;
    t->hz_done = 1;
    if(ok) t->changed = now;
    plat_log("%s: 120 Hz %s", t->tid, ok ? "will be asked for" : "not possible in this copy");
  }
  if(!t->rate_done) {
    if(t->nrate) { lift(t, g, on, now); return; }
    if(!late) { g->state = ST_WAIT; t->deep = 1; t->next = now + 1000; return; }       /* only the other function so far */
    no_rate(t, g, now);
  }
}

/* Before this program ends: running games get their import table back. */
void watcher_quit(void) {
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid && plat_alive(tr[i].pid)) {
    track_t *t = &tr[i];
    if(un_pid == t->pid) unity_off(&un, t->pid);
    end(t); tighten(t); sharp_out(t);
    if(t->fs_buf) { static const uint8_t none[STATUS]; plat_write_data(t->pid, t->fs_buf, none, sizeof(none)); }
    if(t->counting) point(t, &t->tick_at, 1, t->tick_fn);
    if(ue_pid == t->pid) unreal_step(&ue, t->pid, 0, ue.next);
    if(t->rate_done && t->nrate) point(t, t->rate_at, t->nrate, t->fn_rate);
    if(t->base_mode == 1) point(t, t->neo_at, t->nneo, t->fn_neo);
  }
}

/* Without a limit the graphics chip never rests. The console looks after
 * itself, but only by switching off: before that, games go back to 30. */
#define HOT 95
#define COOL 87
static void heat(uint64_t now) {
  static uint64_t next, since; static int over, told = -100;
  if(now < next) return;
  next = now + 5000; g_temp = plat_temp();
  if(g_temp < 0) return;
  if(g_temp >= told + 5 || g_temp <= told - 5) { told = g_temp; plat_log("%d degrees", g_temp); }
  over = g_temp >= HOT ? over + 1 : 0;
  if(!g_hot && over >= 3) { g_hot = 1; since = now; plat_notify("%d \xc2\xb0""C. %s", g_temp, say()->hot); plat_log("too hot, limits back"); }
  else if(g_hot && g_temp <= COOL && now - since > (getenv("VF_GOOD") ? 0 : 60000)) { g_hot = 0; plat_log("cooler, limits off again"); }
}

int watcher_step(void) {
  proc_t p[64]; static int passes;
  uint64_t now = plat_ms();
  int busy = 0;
  heat(now);
  if(!g_open) return 250;
  if(un.burst && un_pid) for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid == un_pid) { smooth(&tr[i], now); return 2; }
  int n = plat_procs(p, 64);
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid) {
    int k = 0;
    while(k < n && p[k].pid != tr[i].pid) k++;
    if(k < n && plat_alive(tr[i].pid) && !strcmp(p[k].tid, tr[i].tid)) { tr[i].missing = 0; continue; }
    if(!tr[i].missing) tr[i].missing = now;
    if(plat_alive(tr[i].pid) && k == n && now - tr[i].missing < 1000) continue;       /* not listed for a moment: still there */
    game_t *g = game_get(tr[i].tid, 0);
    if(g) {
      g->running = 0; g->live = 0; g->gfx_state = 0; g->res_state = 0; g->own_limit = 0; g->fps = 0; g->sharp = 0; g->hz_state = 0; g->sm_state = g->sm_hz = g->fps = 0;
      if(tr[i].changed && tr[i].missing - tr[i].changed < CRASH_MS) {
        plat_log("%s: closed %llu s after the change", tr[i].tid, (unsigned long long)(tr[i].missing - tr[i].changed) / 1000);
        if(++g->bad == 2) { g->hz120 = 0; g->res = 0; plat_say("%s: %s", g->name, say()->twice); }
        config_save();
      }
      g->state = ST_NONE;
    }
    if(un_pid == tr[i].pid) un_pid = 0;
    if(ue_pid == tr[i].pid) ue_pid = 0;
    if(ck_pid == tr[i].pid) ck_pid = 0;
    memset(&tr[i], 0, sizeof(tr[i]));
  }
  for(int i = 0; i < n; i++) {
    int k = 0, room = -1;
    for(; k < MAX_TRACK && tr[k].pid != p[i].pid; k++) if(!tr[k].pid && room < 0) room = k;
    if(k < MAX_TRACK || room < 0 || !game_get(p[i].tid, 1)) continue;
    memset(&tr[room], 0, sizeof(tr[room]));
    tr[room].pid = p[i].pid; memcpy(tr[room].tid, p[i].tid, 10); tr[room].born = now; tr[room].old = !passes;
    plat_log("%s: started, process %d", p[i].tid, p[i].pid);
  }
  passes = 1;
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid) { step(&tr[i], now); smooth(&tr[i], now); picture(&tr[i], now); busy |= tr[i].ticking || (now - tr[i].born < FIND_MS && !tr[i].rate_done); }
  return busy || un.state == UN_LOOK || un.direct || (ue_pid && ue.state == UE_LOOK) ? 10 : 60;
}
