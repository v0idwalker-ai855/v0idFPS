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
#include <time.h>
#include <unistd.h>
#include "game.h"
#include "sum.h"
#include "patch.h"
#include "lang.h"
#include "unity.h"
#include "clock.h"
#include "unreal.h"
#include "gpu_bin.h"
#include "fg5.h"
#include "frostbite.h"
#include "sixty.h"
#include "named.h"
#include "forms.h"
#include "hz.h"
#include "hz_bin.h"
#include "tempo.h"
#include "../gpu/blob.h"
#include "../gpu/order.h"
#include "../gpu/hz.h"

#define MAX_TRACK 16
#define MAX_VMA 4096
#define MAX_SLOT 16
#define CHUNK (256 * 1024)
#define SPAN (1ull << 30)
#define FIND_MS 20000            /* how long the game may take to load */
#define CRASH_MS 12000
#define HZ_SHUT_MS 20000
#define VO_LIB "libSceVideoOut.sprx"
#define VO_MODE_120 15

typedef struct {
  int pid; uint32_t run; char tid[10];
  uint64_t born, next, changed;
  uint64_t base, fn_rate, fn_open, cave;
  uint64_t fn_conf, conf_at[MAX_SLOT], rate_at[MAX_SLOT], open_at[MAX_SLOT], rate_was[MAX_SLOT];       /* rate_was: what another program had put there */
  int nconf, nrate, nopen, rate_done, hz_done, hz_res, hz_live, hz_asked, hz_beats, hz_now, seen, cave_ok, lifted;
  uint64_t note, tick_at, tick_fn, tick_since, retry; int tick_kind, ticking, old;
  uint64_t tick_end; uint32_t end_count; int ask_rate;     /* rate to ask for, plus one */
  uint64_t pad_at, pad_fn, now_at, now_home;           /* the import pointed at tick now, and what goes back there */
  uint64_t missing, home, count_at; uint32_t count; int counting, find_done, ncall, nowcall;
  struct { uint64_t fn; uint32_t a, b, c, d; const char *what; int real; } call[8]; int gfx_done, slow;
  uint64_t fn_neo, neo_at[MAX_SLOT]; int nneo, base_mode;        /* PS4 games: told that they run on a normal PS4 */
  int rz, rz_w, rz_h, rz_now, rz_got; uint64_t rz_at;            /* Unity: resolution of the game when it was met, and what was asked for */
  uint64_t rec, reg_at, reg_fn, block, tmp; int sharp, neo, fgs, fg_go, fg_bad; uint64_t fg_at, fg_since, fg_len, fg_room; uint32_t fg_made; int fg_fps, fg_n, no_tmp, fg_calm, want_fg, fg_flex, fg_seen, fg_low, fg_blame, fg_was; uint64_t fg_pause, fg_say, fg_said; int fg_nms; double fg_ms[10]; uint64_t flex_left, fg_got, fg_ready; uint32_t fg_from; uint64_t sharp_at; uint32_t sharp_seen;
  uint64_t brake_at[8], brake_fn[8], loose_at; int loose, own_limit, asked;
  int eng, deep, hunt, hunts, bare, bare_try, checked, own_tries, asks, told, fseen, froze, may_asked, may_ok, may_late, hz_low, guard_no, patched, fast, fix, fix_round, capped;   /* bare: never asks for a rate, so there is no import to change */
  uint64_t again, fs_fn, fs_buf, fs_count, fs_when, fs_next;      /* fs: pictures as the video output counts them */
  struct { uint64_t at, fn; int kind; } cand[8]; int ncand, cur, dead, fs, by_pad, forced;          /* functions called at every picture; dead: looks at a count of 0 */
  int named, named_n, named_on; uint64_t named_at;              /* an engine that names its settings: as sixty, and 4 = its object is not there yet */
  int frost_part, sixty, sixty_on; uint64_t sixty_at, six_at; uint32_t six_n; float six_f;      /* the engine's own 60 FPS mode: 0 to be looked for, 1 on the way, 2 no, 3 yes */
  uint64_t hz_from;                         /* since when it may have 120 Hz, or has them */
  uint64_t flip_at, flip_ms; uint32_t flip_n; int flip_now, flip_said;      /* flip_soon */
  int still, no_fs;                                                  /* its count stood still so often in a row; the video output cannot count for it */
  uint64_t figs_at, frost_turn, frost_lev; int figs, frosty, frost_fast, frost_to, frost_had, frost_load, frost_said, frost_n_, frost_good, frost_sum; uint32_t frost_fps; uint64_t frost_wait, frost_up, frost_back, frost_rise; int trial, forms, frost_n, cave_said; uint64_t beat_fn, beat_buf, beat_at, beat_n, beat_us; uint64_t frost_at, frost_look, nat_at, nat_own; int nat_good, nat_bad; uint32_t frost_seen;               /* Frostbite: its own setting is held at 60; looks for it so far; see own_setting */
  int roomed, room_seen, frost, drew, ordered; uint32_t order_said, order_seen, order_waited; uint64_t order_at[2], order_fn[2], order, order_code, stopped; uint64_t fn_size;                    /* its block was made smaller, or it was told of less memory; that was looked at */
  int rounds;                                                     /* how often its pictures were counted */
  int fg_next, fg_try; uint64_t fg_quiet, fg_early; const char *fg_told;     /* fg_next: at the next start, as a normal PS4; fg_told: what was last said about why there are none */
  /* 120 Hz. hz_rec, hz_code: gpu/hz.c in this game and what it writes down, 0 = not there; name_at: where it imports the two functions that name pictures;
   * hz_level: PACE_*, hz_as: the rate the system was last given for that, hz_cap: why it stays at 60 for good, hz_why: why it was refused; lim_*: Unity's own limits as they were */
  uint64_t hz_rec, hz_code, name_fn[2], name_at[2][4], pace_at; int fg_well; uint64_t hz_wait, hz_since, took_at, hold5; int nname[2], hz_kick, both_n, both_low, no_ue, hz_again, hz_back, hz_level, hz_as, hz_cap, hz_why, hz_todo, hz_lines, lim_set, lim_got, lim_v, lim_t; uint32_t hz_seen, hz_raw, fps_n, pace_n; pace_t pace; int paced;
  uint64_t un_back, load, load_next; uint32_t un_was, load_n; int load_said, load_runs;       /* the engine is to have its own step back; see loading */
  uint32_t about; int others, took; uint64_t waits;                               /* what was said before it was done; another program is in its import table; was stopped by somebody else */
  fg5_t f5; uint64_t f5_at;                                       /* PS5 games: pictures in between */
} track_t;

/* Pictures in between are wanted, and it is not one that runs at 60 by itself */
static int fg_on(const game_t *g) { return g->fg && (g->nat != 1 || game_both(g)); }
static int low30(const track_t *t, const game_t *g);
static int hz_on(const track_t *t) { return t->hz_now >= 100 && t->hz_now <= 130; }       /* measured, not what was asked for */
/* the limit inside its engine is lifted right now */
static int own_60(const track_t *t) { return t->sixty_on || t->frost == 3; }
static int frost_hz(const track_t *t) { return t->frost_fast == 1 && t->frost_to ? t->frost_to : 60; }

static track_t tr[MAX_TRACK];
/* Said, and on the disk, before it is done, once for each game: if the console goes off, the last line tells by what */
enum { A_LIBS, A_LOOK, A_HOLD, A_ROOM, A_LIFT, A_COUNT, A_MEMORY, A_CODE, A_GO, A_WAITS, A_ORDER, A_CALL, A_ENGINE, A_TAKE, A_PUT, A_SPLIT, A_SHARP };
static void about(track_t *t, int k, const char *what) { if(t->about >> k & 1) return; t->about |= 1u << k; plat_log("%s: next: %s", t->tid, what); plat_log_sync(); }
/* closed twice, or the console went off: not touched at all, not even read, until its owner turns it on again */
static int left_alone(const game_t *g) { return g->bad > 1; }
int g_temp = -1, g_hot, g_other_hz;
/* 120 Hz and what the console is connected to: 0 = not known, 1 = measured, 2 = the TV, the monitor or the console's settings do not give them. Only what is certain */
int g_hz_tv;
/* Once they were measured they can be had: a game that is not given them then has another reason, such as a picture of 4K. */
static void hz_tv(int is) { if(is == 2 && g_hz_tv == 1) return; if(g_hz_tv != is) plat_log("120 Hz: %s", is == 1 ? "the output was measured at them" : "the TV, the monitor or the settings of the console do not give them"); g_hz_tv = is; }
static int allowed(const game_t *g) { return game_on(g) && !g_hot && (!g->slow || (g->slow == 2 && g->guard)); }
static int between_ok(const game_t *g) { return game_on(g) && !g_hot && fg_on(g); }      /* also one that keeps its limit: pictures in between are for just those */
static unity_t un;                      /* one game at a time is in front */
static int un_pid;
static clock_st ck; static int ck_pid;
static tempo_t pc; static int pc_fed;      /* the speed of a game of any engine, and what holds it at 30: tempo.c */
static int ab(const track_t *t) { return pc.ab && pc.pid == t->pid; }       /* has its limit back for some seconds, to see how its time goes */
static unreal_t ue;
static int ue_pid;
static vma_t vmas[MAX_VMA];
static uint8_t buf[CHUNK + 512];
/* where the import table of a game was last time, relative to its base */
static struct { char tid[10]; uint64_t rate[MAX_SLOT], open[MAX_SLOT], neo[MAX_SLOT], conf[MAX_SLOT], name[2][4]; int nrate, nopen, nneo, nconf, nname[2], engine; } known[32];
static int nknown;

/* The segments of the module loaded at base. */
static int module_vmas(int pid, uint64_t base, vma_t *out, int max) {
  static vma_t all[MAX_VMA];
  int n = plat_vmas(pid, all, MAX_VMA), k = 0;
  uint64_t end = base, top = base == 0x400000 ? plat_top(pid, base) : 0;       /* one built for a fixed place has its heap right behind it: not that as well */
  for(int i = 0; i < n && k < max; i++) {
    if(all[i].end <= base) continue;
    if(top && all[i].start >= top) break;
    if(all[i].start > end + 0x1000000 || all[i].start >= base + SPAN) break;
    out[k] = all[i]; if(top && out[k].end > top) out[k].end = top;
    k++; end = all[i].end;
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
  if(has(b, n, "r.ScreenPercentage", 1)) return ENG_UNREAL;       /* a studio's own name for its branch: its settings are still called the same, in letters of two bytes */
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
    int ok = 1; uint64_t v = 0;
    for(int k = 0; k < known[i].nrate && ok; k++) ok = !plat_read(t->pid, t->base + known[i].rate[k], &v, 8) && v == t->fn_rate;
    for(int k = 0; k < known[i].nopen && ok; k++) ok = !plat_read(t->pid, t->base + known[i].open[k], &v, 8) && v == t->fn_open;
    if(!ok) {
      if(v && v != t->fn_rate && v != t->fn_open && !t->others && !plat_in_module(t->pid, t->base, v) && !is_ours(t->pid, v)) { t->others = 1; plat_log("%s: another program stands in its import table (0x%llx), that place is left to it", t->tid, (unsigned long long)v); }
      return 0;
    }
    for(int k = 0; k < known[i].nrate; k++) t->rate_at[k] = t->base + known[i].rate[k];
    for(int k = 0; k < known[i].nopen; k++) t->open_at[k] = t->base + known[i].open[k];
    for(int k = 0; k < known[i].nneo; k++) if(!plat_read(t->pid, t->base + known[i].neo[k], &v, 8) && v == t->fn_neo) t->neo_at[t->nneo++] = t->base + known[i].neo[k];
    for(int k = 0; k < known[i].nconf; k++) if(!plat_read(t->pid, t->base + known[i].conf[k], &v, 8) && v == t->fn_conf) t->conf_at[t->nconf++] = t->base + known[i].conf[k];
    for(int q = 0; q < 2; q++) for(int k = 0; k < known[i].nname[q]; k++) if(!plat_read(t->pid, t->base + known[i].name[q][k], &v, 8) && v == t->name_fn[q]) t->name_at[q][t->nname[q]++] = t->base + known[i].name[q][k];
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
        else if(!deep && v == t->fn_conf && t->fn_conf && t->nconf < MAX_SLOT) t->conf_at[t->nconf++] = a + k;
        else if(!deep && v && (v == t->name_fn[0] || v == t->name_fn[1])) { int q = v == t->name_fn[1]; if(t->nname[q] < 4) t->name_at[q][t->nname[q]++] = a + k; }
      }
    }
    if((t->nrate || (t->nopen && !deep)) && eng) break;      /* all there: do not read the game's whole memory */
  }
  /* some engines keep it in a module of their own. Not in PS5 games: this goes through the memory around the game, again and again
   * while it starts, and that is what consoles are thought to go off by */
  if(!t->nrate && t->tid[0] == 'C') {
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
  if(t->old) return;             /* an earlier copy of this program may have changed it: look properly next time */
  int k = 0; while(k < nknown && strcmp(known[k].tid, t->tid)) k++;
  if(k == nknown) k = nknown < 32 ? nknown++ : 0;
  memset(&known[k], 0, sizeof(known[k])); memcpy(known[k].tid, t->tid, 10);
  for(int i = 0; i < t->nrate; i++) known[k].rate[i] = t->rate_at[i] - t->base;
  for(int i = 0; i < t->nopen; i++) known[k].open[i] = t->open_at[i] - t->base;
  for(int i = 0; i < t->nneo; i++) known[k].neo[i] = t->neo_at[i] - t->base;
  for(int i = 0; i < t->nconf; i++) known[k].conf[i] = t->conf_at[i] - t->base;
  for(int q = 0; q < 2; q++) { known[k].nname[q] = t->nname[q]; for(int i = 0; i < t->nname[q]; i++) known[k].name[q][i] = t->name_at[q][i] - t->base; }
  known[k].nconf = t->nconf; known[k].nneo = t->nneo; known[k].nrate = t->nrate; known[k].nopen = t->nopen; known[k].engine = t->eng;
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
enum { SH_NONE, SH_LISTEN, SH_NEO, SH_ROOM, SH_MEM, SH_EXEC, SH_WAIT, SH_ON, SH_FAIL, SH_LATE };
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
  {VO_LIB, "sceVideoOutGetResolutionStatus"}, {VO_LIB, "sceVideoOutIsOutputSupported"}, {"libkernel.sprx", "sceKernelIsNeoMode"}, {"libkernel.sprx", "sceKernelIsTrinityMode"}, {VO_LIB, "sceVideoOutIsFlipPending"}, {VO_LIB, "sceVideoOutGetBufferLabelAddress"},
  {"libSceGnmDriver.sprx", "sceGnmInsertWaitFlipDone"}, {"libkernel.sprx", "sceKernelGetDirectMemorySize"}, {"libkernel.sprx", "sceKernelAvailableDirectMemorySize"}, {"libkernel.sprx", "sceKernelAllocateMainDirectMemory"}, {"libkernel.sprx", "sceKernelAllocateDirectMemory"}};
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
  if(kind == 1 || kind == 2) { p = mov_rax(p, note + 28); *p++ = 0x89; *p++ = 0x38; }          /* the handle of its output, for one that had opened it before anyone looked */
  *p++ = 0xbe; memcpy(p, &n, 4); p += 4;
  p = mov_rax(p, rate); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x48; *p++ = 0xb9; memcpy(p, &note, 8); p += 8;        /* mov rcx,note; mov [rcx+12],eax */
  *p++ = 0x89; *p++ = 0x41; *p++ = 0x0c;
  memcpy(p, out, sizeof(out)); p += sizeof(out);
  p = mov_rax(p, real); *p++ = 0xff; *p++ = 0xe0;
  return (size_t)(p - c);
}

/* The same for any function of the game: two whole numbers, the first also as
 * the bits of a float. is_real: its answer is a float, and those bits are what is wanted. */
static size_t make_call(uint8_t *c, uint64_t fn, uint32_t a, uint32_t b, uint32_t c3, uint32_t c4, int is_real, uint64_t note, uint64_t real) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08}, xmm[] = {0xc5, 0xf9, 0x6e, 0xc7},
    done[] = {0x89, 0x41, 0x0c}, out[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
  uint8_t *p = c;
  memcpy(p, in, sizeof(in)); p += sizeof(in);
  *p++ = 0xbf; memcpy(p, &a, 4); p += 4; memcpy(p, xmm, 4); p += 4; *p++ = 0xbe; memcpy(p, &b, 4); p += 4;
  *p++ = 0xba; memcpy(p, &c3, 4); p += 4; *p++ = 0xb9; memcpy(p, &c4, 4); p += 4; *p++ = 0x45; *p++ = 0x31; *p++ = 0xc0;
  p = mov_rax(p, fn); *p++ = 0xff; *p++ = 0xd0;
  if(is_real) { static const uint8_t bits[] = {0xc5, 0xf9, 0x7e, 0xc0}; memcpy(p, bits, 4); p += 4; }          /* vmovd eax,xmm0 */
  *p++ = 0x48; *p++ = 0xb9; memcpy(p, &note, 8); p += 8; memcpy(p, done, sizeof(done)); p += sizeof(done);
  memcpy(p, out, sizeof(out)); p += sizeof(out);
  p = mov_rax(p, real); *p++ = 0xff; *p++ = 0xe0;
  return (size_t)(p - c);
}

/* 32 bytes nobody uses: the very end of the game's own data, filled up to a
 * whole page with zeros. Never beyond it, where memory may still be handed out. */
static int note_free(int pid, uint64_t end, int own) {
  uint8_t z[64]; uint32_t w, older = 2; int k = 0;
  if(plat_read(pid, end - sizeof(z), z, sizeof(z))) return 0;
  while(k < 64 && !z[k]) k++;
  if(k == 64) return 1;
  memcpy(&w, z + 40, 4);
  return own && k >= 32 && (w == 1 || w == 2) && !plat_write_data(pid, end - NOTE + 8, &older, 4);      /* word left for an earlier copy of this program */
}
static uint64_t place_note(int pid, uint64_t base, int n, int own, const char *tid) {
  int i = 0, used = 0, heap = 0; while(i < n && (vmas[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) i++;
  int from = i;
  for(; i < n && (i == from || vmas[i].start == vmas[i - 1].end); i++) {
    if(i + 1 < n && vmas[i + 1].start == vmas[i].end && (vmas[i + 1].prot & (P_R | P_W | P_X)) == (P_R | P_W)) continue;      /* it goes on */
    if(!plat_in_module(pid, base, vmas[i].end - 0x4000 + 1)) { heap++; continue; }       /* the game's heap, not its data */
    if((vmas[i].prot & (P_R | P_W | P_X)) != (P_R | P_W)) continue;
    if(note_free(pid, vmas[i].end, own)) return vmas[i].end - NOTE;
    used++;
  }
  /* The game's heap begins right behind its data, so the system shows both as one piece: the last page that is still the game's own */
  for(i = from; i < n && (i == from || vmas[i].start == vmas[i - 1].end); i++) {
    uint64_t lo = vmas[i].start, hi = vmas[i].end;                 /* whole pages up to lo are the game's own, up to hi not all are */
    if((vmas[i].prot & (P_R | P_W | P_X)) != (P_R | P_W) || (lo & 0x3fff) || !plat_in_module(pid, base, lo + 1)) continue;
    if(plat_in_module(pid, base, hi - 0x4000 + 1)) lo = hi;
    while(hi - lo > 0x4000) { uint64_t mid = lo + ((hi - lo) / 2 & ~0x3fffull); if(plat_in_module(pid, base, mid - 0x4000 + 1)) lo = mid; else hi = mid; }
    if(lo == vmas[i].start) continue;
    if(lo < vmas[i].end || (i + 1 < n && vmas[i + 1].start == lo && !plat_in_module(pid, base, lo + 1))) {
      if(note_free(pid, lo, own)) { plat_log("%s: room for a note in front of its heap", tid); return lo - NOTE; }
      used++;
    }
  }
  plat_log("%s: no room for a note: %d ends of its data are in use, %d belong to its heap", tid, used, heap);
  return 0;
}

/* Unused room at the end of the game's code. Code that cannot be read (games
 * from the store or a disc) is never written to. */
static int place_cave(track_t *t) {
  uint8_t c[CAVE_LEN], old[512];
  if(t->cave) return t->cave_ok;
  uint64_t sup = plat_symbol(t->pid, VO_LIB, "sceVideoOutIsOutputSupported");
  uint64_t cfg = plat_symbol(t->pid, VO_LIB, "sceVideoOutConfigureOutput");
  /* its own code first. Some versions have no room left there: then at the end of a library it brings along, which is as much its own */
  static const char *const its[] = {NULL, "libc.prx", "libSceFios2.prx"}; int n = 0;
  for(int q = 0; q < 3; q++) { uint64_t mod = q ? plat_module(t->pid, its[q]) : t->base; int m = mod ? module_vmas(t->pid, mod, vmas, MAX_VMA) : 0; if(!q) n = m;
  for(int i = 0; i < m; i++) {
    if(!(vmas[i].prot & P_X) || vmas[i].end - vmas[i].start < 0x4000) continue;
    if(!plat_code_open(t->pid, vmas[i].start)) { if(q) break; if(!t->cave_said) plat_log("%s: its code cannot be read, so nothing can be added to it: no pictures in between, and its FPS cannot be counted", t->tid); t->cave_said = 1; return 0; }
    uint64_t at = vmas[i].end - sizeof(old);
    if(plat_read(t->pid, at, old, sizeof(old))) continue;
    size_t k = 1, own = sizeof(old) - CAVE_LEN; int mine = 0;
    while(k < sizeof(old) && old[k] == old[0]) k++;
    /* or what an earlier copy of this program left there and took out of use */
    if(k >= 32 && k < sizeof(old) && old[own] == 0x48 && old[own + 1] == 0xb8 && old[own + CAVE_LEN - 1] == 0xcc) { k = sizeof(old); mine = 1; }
    if(k < sizeof(old) || (old[0] != 0 && old[0] != 0xcc)) continue;
    /* without the two 120 Hz functions, "open" is not hooked */
    uint64_t note = place_note(t->pid, t->base, q ? module_vmas(t->pid, t->base, vmas, MAX_VMA) : n, mine, t->tid);
    if(!note) plat_log("%s: without it, switches work from the next start", t->tid);
    make_cave(c, t->fn_rate, t->fn_open, sup, cfg, note);
    at += sizeof(old) - CAVE_LEN;
    if(note) {
      static const uint8_t no[] = {0xff, 0x05, 0, 0, 0, 0, 0x31, 0xc0, 0xc3}; int64_t far = (int64_t)(note + 24) - (int64_t)(at + BASE + 6);
      if(far == (int32_t)far) { int32_t d = (int32_t)far; uint32_t zero = 0; memcpy(c + BASE, no, sizeof(no)); memcpy(c + BASE + 2, &d, 4); plat_write_data(t->pid, note + 24, &zero, 4); t->base_mode = -1; }
    }
    if(plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, old, sizeof(c)) || memcmp(old, c, sizeof(c))) { if(q) break; continue; }
    t->cave = at; t->note = note; if(q) plat_log("%s: no room at the end of its code, there is some in its %s", t->tid, its[q]);
    return t->cave_ok = sup && cfg ? 2 : 1;
  } }
  if(n && !t->cave_said) { plat_log("%s: no unused room at the end of its code: no pictures in between, and its FPS cannot be counted", t->tid); t->cave_said = 1; }
  return 0;
}

/* What may stand in the import table: the system's functions, as they were found, and what we put there. Everything else is another program's. */
static int familiar(track_t *t, uint64_t v) {
  const uint64_t is[] = {t->fn_rate, t->fn_open, t->fn_conf, t->fn_neo, t->tick_fn, t->home, t->pad_fn, t->reg_fn, t->now_home, t->order_fn[0], t->order_fn[1], t->name_fn[0], t->name_fn[1]};
  for(size_t i = 0; i < sizeof(is) / sizeof(*is); i++) if(v && v == is[i]) return 1;
  for(int i = 0; i < NBRAKE; i++) if(v && v == t->brake_fn[i]) return 1;
  for(int i = 0; i < t->ncand; i++) if(v && v == t->cand[i].fn) return 1;
  if(t->cave && v >= t->cave + CAVE_LEN - 0x1000 && v < t->cave + CAVE_LEN) return 1;
  if(t->block && v >= t->block && v < t->block + BLOB_SIZE) return 1;
  if((t->hz_code && v >= t->hz_code && v < t->hz_code + HZ_CODE) || (t->order_code && v == t->order_code)) return 1;          /* these may lie further away */
  return is_ours(t->pid, v) || (v && v == plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode"));
}
static int point(track_t *t, uint64_t *at, int n, uint64_t to) {
  int done = 0;
  for(int i = 0; i < n; i++) {
    uint64_t v = 0;
    if(plat_read(t->pid, at[i], &v, 8)) continue;
    if(v != to && !familiar(t, v)) {       /* somebody else was there since we looked */
      if(t->others < 2) plat_log("%s: another program stands at 0x%llx in its import table (0x%llx), that place is left to it", t->tid, (unsigned long long)at[i], (unsigned long long)v);
      t->others = 2; continue;
    }
    if(!plat_write_data(t->pid, at[i], &to, 8) && !plat_read(t->pid, at[i], &v, 8) && v == to) done++;
  }
  return done;
}

/* The same for the request for a frame rate. A HEN with a frame rate or 120 Hz option puts itself there as well, mostly a moment after us, and then the game kept
 * its limit for all that was switched on here. Its owner wants ours in this game: so it takes the place, and gives it back with the switch or at the end. The code
 * of the other one is not touched. At most three times for each: no two programs that take turns */
static int point_rate(track_t *t, uint64_t to) {
  int done = 0;
  for(int i = 0; i < t->nrate; i++) {
    uint64_t v = 0, as = to; if(plat_read(t->pid, t->rate_at[i], &v, 8)) continue;
    int ours = to != t->fn_rate;
    if(v != to && !familiar(t, v)) {
      if(!ours) continue;
      if(t->took >= 3) { if(t->took++ == 3) plat_log("%s: another program keeps taking the place of its request for a frame rate (0x%llx): left to it", t->tid, (unsigned long long)v); continue; }
      t->took++; t->rate_was[i] = v; plat_log("%s: another program stands where it asks for its frame rate (0x%llx): ours takes the place, and gives it back at the end", t->tid, (unsigned long long)v);
    } else if(!ours && t->rate_was[i]) { as = t->rate_was[i]; t->rate_was[i] = 0; }
    if(!plat_write_data(t->pid, t->rate_at[i], &as, 8) && !plat_read(t->pid, t->rate_at[i], &v, 8) && v == as) done++;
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
  t->find_done = 1; if(!t->cave || !t->note) return;
  about(t, A_COUNT, "looks for what it calls at every picture, and counts them");
  if(!find_tick(t) || t->tick_kind == 3) return;
  memset(c, 0xcc, sizeof(c)); t->flip_at = 0; t->flip_now = t->flip_ms = 0;
  p = mov_rax(c, t->note + 16); memcpy(p, inc, 3); p += 3;
  game_t *g = game_get(t->tid, 0);
  if(g && game_hz(g) && t->tid[0] == 'C' && (t->tick_kind == 1 || t->tick_kind == 2)) {          /* when a picture is shown: see flip_soon */
    static const uint8_t how[2][5] = {{0xba, 1, 0, 0, 0}, {0xc6, 0x44, 0x24, 0x10, 1}};         /* mov edx,1 / mov byte [rsp+16],1 */
    memcpy(p, how[t->tick_kind - 1], 5); t->flip_at = t->cave + COUNT + (uint64_t)(p - c) + (t->tick_kind == 1 ? 1 : 4); p += 5;
  }
  p = mov_rax(p, t->tick_fn); *p++ = 0xff; *p++ = 0xe0;
  if(plat_write_data(t->pid, t->note + 16, &zero, 4) || plat_write_code(t->pid, t->cave + COUNT, c, sizeof(c)) || plat_read(t->pid, t->cave + COUNT, back, sizeof(c)) || memcmp(c, back, sizeof(c))) return;
  if(point(t, &t->tick_at, 1, t->cave + COUNT)) { t->home = t->cave + COUNT; t->counting = 1; t->count_at = 0; } else t->flip_at = 0;
}

/* A picture that waits for the TV and comes a little too late waits for the whole next refresh: 120 falls to 60 at once, and nothing in between is
 * possible for an engine with two pictures only. While a game does not reach 120 each picture is shown as soon as it is ready (the system's flip
 * mode 2, which gasb07 uses for that in the patch of one game), so it shows all it can draw; the picture may tear then. When it reaches 120 it
 * waits for the TV again. */
static void flip_soon(track_t *t, uint64_t now) {
  uint32_t n; if(!t->flip_at || !t->counting || now - t->flip_ms < 400 || plat_read(t->pid, t->note + 16, &n, 4)) return;
  int f = t->flip_ms ? (int)((uint64_t)(n - t->flip_n) * 1000 / (now - t->flip_ms)) : -1; t->flip_n = n; t->flip_ms = now; if(f < 0) return;
  int full = t->hz_level == PACE_FULL && hz_on(t) && g_loose && !game_both(game_get(t->tid, 1)), soon = full && (t->flip_now ? f < 124 : f > 20 && f < 110);
  uint8_t b = soon ? 2 : 1; if(soon == t->flip_now) return;
  if(plat_write_code(t->pid, t->flip_at, &b, 1)) { plat_log("%s: how it shows its pictures cannot be changed", t->tid); t->flip_at = 0; return; }
  t->flip_now = soon; if(t->flip_said++ < 6) plat_log("%s: %d pictures a second, %s", t->tid, f, soon ? "each is shown as soon as it is ready" : "each waits for the TV again");
}

/* The game has several functions for its pictures and does not call this one. */
static void unload(track_t *t);
static void next_tick(track_t *t) {
  if(t->ticking || (t->sharp > SH_LISTEN && t->sharp < SH_FAIL) || t->ncand < 2) return;      /* not once the sharpening works with this one */
  unload(t); point(t, &t->tick_at, 1, t->tick_fn);
  t->cur = (t->cur + 1) % t->ncand; t->counting = 0;
  t->tick_at = t->cand[t->cur].at; t->tick_fn = t->home = t->cand[t->cur].fn; t->tick_kind = t->cand[t->cur].kind;
  start_count(t);
}

static void say_fps(track_t *t, game_t *g, int f) {
  int was = g->fps; if(f > 0) t->drew = 1;
  t->fps_n++; t->rounds++;
  g->fps = f;
  if(f >= 20 && f < 400 && plat_ms() - t->born > (getenv("VF_USUAL") ? 3000 : 40000)) { if(g->nmean < 150) g->nmean++; g->mean += ((float)f - g->mean) / (float)g->nmean; }
  if(f > was + 5 || f < was - 5) plat_log("%s: %d pictures a second", t->tid, f);
  /* it was running well and then stopped: most likely a freeze, noted once so a report can show it */
  if(f >= 45) t->fseen = 1;
  if(t->fseen && f <= 5 && !t->froze) { t->froze = 1; plat_log("%s: ran at 45+ and fell to %d: the game may have frozen (%d degrees)", t->tid, f, g_temp); }
  if(f >= 20) { t->froze = 0; t->stopped = 0; } else if(t->fseen && f <= 5 && !t->stopped) t->stopped = plat_ms();
  /* still half of what the TV shows, with nothing in its way: a limit inside */
  t->slow = f >= 20 && f <= 36 ? t->slow + 1 : 0;
  t->capped = f >= 27 && f <= 33 ? t->capped + 1 : 0;
}

/* Its video output: as it told gpu/hz.c, or as it said when it asked for a rate */
static int handle_of(track_t *t, uint32_t *h) {
  uint32_t word[4]; hz_t r;
  if(t->note && !plat_read(t->pid, t->note, word, 16) && word[2]) { *h = word[0]; return 1; }
  if(t->hz_rec && !plat_read(t->pid, t->hz_rec, &r, sizeof(r)) && r.opens | r.confs | r.regs) { *h = (uint32_t)r.handle; return 1; }
  return t->note && !plat_read(t->pid, t->note + 28, h, 4) && *h && !(*h >> 31);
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
  if(t->fs || fg5_busy(&t->f5) || (t->sharp && t->sharp != SH_LATE) || !t->cave || !t->note || !t->pad_at || t->ticking || plat_read(t->pid, t->note, word, 16) || !word[2]) return;
  t->fs = -1; t->fs_fn = plat_symbol(t->pid, VO_LIB, "sceVideoOutGetFlipStatus");
  if(!t->fs_fn || !(t->fs_buf = t->beat_buf && !t->hz_rec ? t->beat_buf : place_rec(t, STATUS))) { plat_log("%s: its pictures cannot be counted", t->tid); return; }
  unload(t);
  if(t->counting) { point(t, &t->tick_at, 1, t->tick_fn); t->home = t->tick_fn; t->counting = 0; }
  t->fs = 1; plat_log("%s: the video output counts its pictures", t->tid);
}

static void read_count(track_t *t, game_t *g, uint64_t now) {
  uint32_t n;
  if(!t->counting || t->f5.rec || (t->count_at && now - t->count_at < 2000) || plat_read(t->pid, t->note + 16, &n, 4)) return;
  if(t->count_at && n - t->count < 4000) {
    say_fps(t, g, (int)((double)(n - t->count) * 1000 / (double)(now - t->count_at) + .5));
    /* it did count and has stopped: a film, which some games show in another way. Then the video output counts, for good: it knows them all.
     * Not while pictures in between hang on this one */
    if(n && n == t->count && !t->no_fs) { if(++t->still >= 2) { t->still = 0; use_status(t); if(t->fs == 1) { plat_log("%s: shows its pictures in another way for now", t->tid); return; } t->no_fs = 1; } } else t->still = 0;
    if(n) t->dead = 0; else if(++t->dead >= 3) { t->dead = 0; if(t->ncand > 1 && (t->cur + 1 < t->ncand || t->sharp == SH_LISTEN)) next_tick(t); else use_status(t); return; }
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

/* Without a limit some games draw their loading screens as fast as they can: 1730 pictures a second were seen, heat and power for nothing. While
 * one draws more than PACE_FAST it takes a rest of 3 ms after each, which is some 300 a second at most and still many times what it had with its
 * limit. The code for that is only put there when it is needed, and the import is pointed back as soon as the pictures come slower than that. */
#define PACE_AT (CAVE_LEN - 368)         /* 48 bytes between what unity_hold and make_cave use */
#define PACE_FAST 400
#define PACE_SLOW 200
static size_t make_load(uint8_t *c, uint64_t at, uint64_t sleep, uint64_t to) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08, 0xbf, 0xb8, 0x0b, 0, 0},       /* mov edi,3000 */
    out[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f, 0xe9};
  uint8_t *p = c; memcpy(p, in, sizeof(in)); p += sizeof(in);
  p = mov_rax(p, sleep); *p++ = 0xff; *p++ = 0xd0; memcpy(p, out, sizeof(out)); p += sizeof(out);
  int64_t far = (int64_t)to - (int64_t)(at + (uint64_t)(p - c) + 4); int32_t d = (int32_t)far; memcpy(p, &d, 4); p += 4;
  return far == d ? (size_t)(p - c) : 0;
}
static void unload(track_t *t) {
  if(!t->load) return;
  if(!t->ticking || t->now_at != t->tick_at) point(t, &t->tick_at, 1, t->cave + COUNT); else t->now_home = t->cave + COUNT;
  t->home = t->cave + COUNT; t->load = 0;
}
static void loading(track_t *t, uint64_t now) {
  uint8_t c[48], old[48]; uint32_t n; uint64_t since = now - t->load_next, at = t->cave + PACE_AT;
  int may = t->counting && t->lifted && (!t->sharp || t->sharp == SH_LATE) && !t->loose && !fg5_busy(&t->f5);
  if(!may) { unload(t); t->load_next = 0; return; }
  if(since < 250 || t->ticking || plat_read(t->pid, t->note + 16, &n, 4)) return;
  uint32_t rate = since > 1000 ? 0 : (uint32_t)((uint64_t)(n - t->load_n) * 1000 / since); t->load_next = now; t->load_n = n;
  if(t->load) { if(rate < PACE_SLOW) { unload(t); if(t->load_said < 3) { t->load_said++; plat_log("%s: draws at its usual speed again", t->tid); } } return; }
  t->load_runs = rate > PACE_FAST ? t->load_runs + 1 : 0;
  if(t->load_runs < 2 || t->home != t->cave + COUNT || !t->brake_fn[0]) return;
  t->load_runs = 0; memset(c, 0xcc, sizeof(c));
  if(!make_load(c, at, t->brake_fn[0], t->cave + COUNT) || plat_read(t->pid, at, old, sizeof(old))) return;
  if(memcmp(c, old, sizeof(c))) {
    for(size_t i = 1; i < sizeof(old); i++) if(old[i] != old[0] || (old[0] && old[0] != 0xcc)) return;           /* no room */
    if(plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, old, sizeof(old)) || memcmp(c, old, sizeof(c))) return;
  }
  if(point(t, &t->tick_at, 1, at)) { t->home = at; t->load = at; if(t->load_said < 3) plat_log("%s: %u pictures a second, for nothing: slowed down until it is done with that", t->tid, rate); }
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
  if(which) about(t, A_WAITS, "its waits get shorter");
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
  uint32_t h;
  if(!t->note || !t->cave || !find_tick(t)) return 0;
  return t->tick_kind == 1 || t->tick_kind == 2 || handle_of(t, &h);            /* or its handle is not known */
}
static int force(track_t *t, uint32_t n) {
  uint8_t c[TICK_LEN]; uint32_t word[1] = {0};
  if(!can_force(t)) return 0;
  int known_h = handle_of(t, word);
  t->forced = (int)n + 1;
  if(t->by_pad && known_h && t->pad_at) {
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
  t->call[t->ncall].c = c; t->call[t->ncall].d = d; t->call[t->ncall].real = 0;
  t->call[t->ncall].fn = fn; t->call[t->ncall].a = a; t->call[t->ncall].b = b; t->call[t->ncall++].what = name;
  return 1;
}
static void ask_engine(track_t *t, const char *name, uint32_t a, uint32_t b) { ask_engine4(t, name, a, b, 0, 0); }
static void next_call(track_t *t) {
  uint8_t c[TICK_LEN];
  if(!t->ncall || t->ask_rate || !free_now(t) || !t->note || !t->cave) return;
  find_tick(t);
  if(!t->pad_at) { plat_log("%s: no look at the pad to go by", t->tid); t->ncall = 0; return; }
  if(begin(t, t->pad_at, t->pad_at == t->tick_at ? t->home : t->pad_fn, c, make_call(c, t->call[0].fn, t->call[0].a, t->call[0].b, t->call[0].c, t->call[0].d, t->call[0].real, t->note, t->pad_at == t->tick_at ? t->home : t->pad_fn))) t->nowcall = 1;
  else t->ncall = 0;
}

static const char GET_SYNC[] = "UnityEngine.QualitySettings::get_vSyncCount", GET_RATE[] = "UnityEngine.Application::get_targetFrameRate";
/* The step of the movement clock through the engine's own two functions, where it cannot be written: see WAY_* in unity.h */
static const char STEP_GET[] = "get_fixedDeltaTime", STEP_SET[] = "set_fixedDeltaTime";
static int ask_step(track_t *t, uint64_t fn, int set, uint32_t bits) {
  if(!fn || t->ncall >= 8) return 0;
  t->call[t->ncall].fn = fn; t->call[t->ncall].a = bits; t->call[t->ncall].b = t->call[t->ncall].c = t->call[t->ncall].d = 0; t->call[t->ncall].real = !set; t->call[t->ncall++].what = set ? STEP_SET : STEP_GET;
  return 1;
}
static void engine_step(track_t *t) {
  float step = UNITY_STEP; uint32_t bits; memcpy(&bits, &step, 4);
  if(t->un_back) { if(!t->ncall && ask_step(t, t->un_back, 1, t->un_was)) t->un_back = 0; return; }
  if(un_pid != t->pid || un.way == WAY_NONE || un.way >= WAY_ON || t->ncall || !t->find_done) return;
  ask_step(t, un.way == WAY_SET ? un.set : un.get, un.way == WAY_SET, un.way == WAY_SET ? bits : 0);
}

static const char WIDTH[] = "UnityEngine.Screen::get_width", HEIGHT[] = "UnityEngine.Screen::get_height";
static void sharp_answer(track_t *t, uint32_t r);
enum { FG_NONE, FG_ALLOC, FG_MAP, FG_ALLOC2, FG_MAP2, FG_FLEX, FG_REG, FG_NOTES, FG_GIVE, FG_READY, FG_FAIL };
static void fg_answer(track_t *t, uint32_t r);

/* 120 Hz: the output is asked by the game itself, in its own thread, whether it
 * can and, where it was opened before this could be put in its way, to do it. */
static const char HZ_CAN[] = "sceVideoOutIsOutputSupported", HZ_SET[] = "sceVideoOutConfigureOutput", HZ_BACK[] = "sceVideoOutConfigureOutput, back";
static void ask_video(track_t *t, const char *what, uint32_t handle) {
  uint64_t fn = plat_symbol(t->pid, VO_LIB, what == HZ_BACK ? HZ_SET : what);
  if(!fn || t->ncall >= 8) { t->hz_res = 2; t->hz_why = HZ_NO_MODE; return; }
  t->call[t->ncall].fn = fn; t->call[t->ncall].a = handle; t->call[t->ncall].b = what == HZ_BACK ? 1 : VO_MODE_120; t->call[t->ncall].c = t->call[t->ncall].d = 0; t->call[t->ncall].real = 0; t->call[t->ncall++].what = what;
}
/* What gpu/hz.c has written down. All of it goes to the log: whether 120 Hz are refused before the game has named its pictures or only after that, for
 * their size, for what the game itself chooses or whatever is asked cannot be tried again without starting the game again */
static void hz_told(track_t *t, const hz_t *r) {
  int32_t last = r->at_reg != HZ_UNSET ? r->at_reg : r->at_conf != HZ_UNSET ? r->at_conf : r->at_open; char a[4][48]; const int32_t v[4] = {r->at_open, r->at_conf, r->own, r->at_reg};
  for(int i = 0; i < 4; i++) { if(v[i] == HZ_UNSET) snprintf(a[i], sizeof(a[i]), "not asked"); else snprintf(a[i], sizeof(a[i]), "%s (0x%x)", hz_error((uint32_t)v[i]), (uint32_t)v[i]); }
  if(t->hz_lines < 10) {
    t->hz_lines++;
    plat_log("%s: 120 Hz as it opened its output: %s, as it set it up: %s, before it named its pictures: %s. Now %s", t->tid, a[0], a[1], a[3], r->now ? "accepted" : "not in use");
    if(r->confs) plat_log("%s: its own choice is mode %llu%s: %s", t->tid, (unsigned long long)r->mode, r->extra ? " with options" : "", r->own == HZ_UNSET ? "not needed" : a[2]);
    plat_log("%s: the system says for modes 1, 13, 14 and 15: %d %d %d %d", t->tid, r->can[0], r->can[1], r->can[2], r->can[3]);
    if(r->regs) {
      char m[2][120]; int k[2] = {0, 0}; for(int i = 0; i < 8; i++) k[0] += snprintf(m[0] + k[0], sizeof(m[0]) - (size_t)k[0], " %x", r->res[i]);
      for(int i = 0; i < 12; i++) k[1] += snprintf(m[1] + k[1], sizeof(m[1]) - (size_t)k[1], " %x", r->out[i]);
      plat_log("%s: pictures of %u x %u, format 0x%llx, named with sceVideoOutRegisterBuffers%s. Resolution:%s. Output:%s", t->tid, r->w, r->h, (unsigned long long)r->format, r->kind == 2 ? "2" : "", m[0], m[1]);
      double us = (double)(r->beat[1][1] - r->beat[0][1]); if(r->beat[1][1] > r->beat[0][1] + 200000) plat_log("%s: %.1f refreshes a second from the opening until then", t->tid, (double)(r->beat[1][0] - r->beat[0][0]) * 1e6 / us);
      /* where the game is not asked again this is all there is, see picture() */
      if(t->tid[0] == 'P' && t->eng == ENG_UNREAL && r->now && us > 400000 && (double)(r->beat[1][0] - r->beat[0][0]) * 1e6 / us > 100) { t->hz_now = 120; hz_tv(1); }
    }
  }
  if(t->may_ok && r->can[0] > 0 && !r->can[3]) hz_tv(2);       /* it may have them, and still not */
  if(last == HZ_UNSET && r->can[3] > 0) return;                /* nothing asked yet */
  t->hz_raw = last == HZ_UNSET ? (uint32_t)r->can[3] : (uint32_t)last; t->hz_res = r->now ? 3 : 2; t->hz_asked = 1; t->hz_beats = 0; t->beat_us = 0;
  t->hz_why = r->now ? 0 : last == HZ_UNSET ? HZ_NO_MODE : last == (int32_t)0x80290016 ? HZ_REFUSED : HZ_ERROR;
}
static void ask_hz(track_t *t, uint64_t now) {
  uint32_t h; hz_t r;
  if(t->hz_rec && !plat_read(t->pid, t->hz_rec, &r, sizeof(r))) { uint32_t k = r.opens + r.confs + r.regs, n = k + ((uint32_t)r.at_open ^ (uint32_t)r.at_conf * 3 ^ (uint32_t)r.at_reg * 5) * 8191 + (uint32_t)r.now; if(k && n != t->hz_seen && r.want <= 1 && r.now >= 0 && r.now <= 1 && k < 100000) { t->hz_seen = n; hz_told(t, &r); } }          /* not what is left in its memory as it closes */
  if(t->hz_res != 1) return;
  if(now - t->hz_since > 60000 && !t->ticking) { t->hz_res = 2; t->hz_why = HZ_UNKNOWN; plat_log("%s: nobody has answered about 120 Hz", t->tid); return; }
  if(t->hz_asked || now < t->hz_wait || !t->find_done || now - t->born < (t->counting ? 1500 : t->hz_live ? 4000 : 15000) || t->ncall || !handle_of(t, &h)) return;
  t->hz_asked = 1; ask_video(t, HZ_CAN, h);
}

static void ask_status(track_t *t, uint64_t now) {
  uint8_t c[TICK_LEN]; uint32_t word[4];
  if(t->fs != 1 || now < t->fs_next || t->ncall || t->ask_rate || !free_now(t) || plat_read(t->pid, t->note, word, 16)) return;
  uint64_t real = t->pad_at == t->tick_at ? t->home : t->pad_fn;
  if(begin(t, t->pad_at, real, c, make_status(c, t->fs_fn, word[0], t->fs_buf, t->note, real))) t->nowcall = 3;
  t->fs_next = now + 2000;
}
/* Is 120 what the output really does? It counts its own refreshes, and knows the time of each. Asked for after an answer about 120 Hz, whatever that was,
 * and where the game shows more pictures than 60 Hz can or another program for 120 Hz is there. Now and then again as long as it runs at 120 */
static void ask_beat(track_t *t, const game_t *g, uint64_t now) {
  uint8_t c[TICK_LEN]; uint32_t h;
  if(now < t->beat_at || t->hz_beats < 0 || !(t->hz_beats ? t->hz_beats < 4 || t->hz_now >= 90 : (t->hz_res >= 2 && t->hz_asked) || g->fps > 66 || (g_other_hz && t->tid[0] == 'P'))) return;
  if(t->ncall || t->ask_rate || !t->pad_at || !t->note || !t->cave || !free_now(t) || !handle_of(t, &h)) return;
  if(!t->beat_fn) {
    t->beat_fn = plat_symbol(t->pid, VO_LIB, "sceVideoOutGetVblankStatus");
    /* others may have the end of its data by then, and have not written there yet */
    t->beat_buf = !t->beat_fn ? 0 : t->hz_rec ? t->hz_rec + offsetof(hz_t, room) : t->fs_buf ? t->fs_buf : fg5_busy(&t->f5) || (t->sharp && t->sharp != SH_LATE && t->sharp != SH_FAIL) ? 0 : t->sharp == SH_FAIL && t->rec ? t->rec : place_rec(t, STATUS);
    if(!t->beat_buf && t->sharp && t->sharp != SH_LATE && t->sharp != SH_FAIL && now - t->born < 90000) { t->beat_at = now + 2000; return; }          /* the sharper picture has the only room there is: once that turns out not to work in it, it is free */
    if(!t->beat_buf) { t->hz_beats = -1; plat_log("%s: how fast the video output runs cannot be asked", t->tid); return; }
  }
  uint64_t real = t->pad_at == t->tick_at ? t->home : t->pad_fn;
  if(begin(t, t->pad_at, real, c, make_status(c, t->beat_fn, h, t->beat_buf, t->note, real))) t->nowcall = 4;
  t->beat_at = now + (!t->hz_beats ? 800 : t->hz_beats < 4 ? 3000 : 20000);        /* the second one tells: soon */
}
static void beat_answer(track_t *t, uint32_t r) {
  uint64_t v[2];
  if(r || plat_read(t->pid, t->beat_buf, v, 16)) { t->hz_beats = -1; plat_log("%s: the video output does not say how fast it runs (0x%x)", t->tid, r); return; }
  if(t->beat_us && v[1] > t->beat_us + 500000 && v[0] > t->beat_n) {
    int hz = (int)((double)(v[0] - t->beat_n) * 1e6 / (double)(v[1] - t->beat_us) + .5); hz = hz >= 117 && hz <= 123 ? 120 : hz >= 58 && hz <= 62 ? 60 : hz;          /* looked at for less than a second: one refresh more or less */
    if(hz >= 90) hz_tv(1);
    t->hz_low = hz <= 66 && t->hz_res == 3 ? t->hz_low + 1 : 0; if(t->hz_low == 2 && t->may_ok && !t->hz_kick) t->hz_kick = 1;          /* see hz_pace */
    else if(t->hz_low == 2 && t->may_ok) { static char who[10]; if(who[0] && strcmp(who, t->tid)) hz_tv(2); memcpy(who, t->tid, 10); }          /* in two games. Accepted, and two times in a row it is not so: not just the moment of the change */
    if(hz > 66 && hz < 100) { t->beat_at = plat_ms() + 3000; if(t->hz_beats > 2) t->hz_beats = 2; }          /* it has just changed */
    else {
      if(hz < t->hz_now - 5 || hz > t->hz_now + 5) plat_log("%s: the video output runs at %d Hz%s", t->tid, hz, hz < 90 && t->hz_res == 3 ? ": 120 were accepted, but not given" : "");
      t->hz_now = hz; if(hz >= 90 && t->hz_res == 2) t->hz_res = 3;            /* whoever asked for it */
    }
  }
  t->beat_n = v[0]; t->beat_us = v[1]; if(t->hz_beats < 4) t->hz_beats++;
}

static void status_answer(track_t *t, game_t *g, uint32_t r) {
  uint64_t n, now = plat_ms();
  if(r || plat_read(t->pid, t->fs_buf, &n, 8)) { t->fs = -1; plat_log("%s: the video output does not say (0x%x)", t->tid, r); if(t->tick_at && t->tick_kind != 3 && !t->no_fs) t->find_done = 0; t->no_fs = 1; return; }          /* back to the count of before, if there was one */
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
    else if(t->nowcall == 4) { end(t); t->beat_at = plat_ms() + 1000; }
    else if(!t->nowcall && t->forced && t->pad_at && t->pad_at != t->tick_at) { end(t); t->by_pad ^= 1; t->ask_rate = t->forced; }
    return;
  }
  if(t->nowcall == 2) { end(t); if(t->fgs > FG_NONE && t->fgs < FG_READY) fg_answer(t, r); else sharp_answer(t, r); return; }
  if(t->nowcall == 3) { end(t); status_answer(t, g, r); return; }
  if(t->nowcall == 4) { end(t); beat_answer(t, r); return; }
  if(t->nowcall) {
    plat_log("%s: %s(0x%x, %u) done", t->tid, t->call[0].what, t->call[0].a, t->call[0].b);
    if(t->call[0].what == GET_SYNC) t->lim_v = (int)r;
    if(t->call[0].what == GET_RATE) { t->lim_t = (int)r; t->lim_got = 1; plat_log("%s: its engine has %d pictures a second as its aim and waits for %d refreshes", t->tid, t->lim_t, t->lim_v); }
    if(t->call[0].what == HZ_CAN) {
      if((int)r < 0 && t->hz_again < 3) { t->hz_again++; t->hz_asked = 0; t->hz_wait = plat_ms() + 2500; plat_log("%s: no answer about 120 Hz yet, %s (0x%x)", t->tid, hz_error(r), r); }          /* an output that it has closed since: no word of the TV's */
      else if((int)r <= 0) { t->hz_res = 2; t->hz_why = HZ_NO_MODE; t->hz_raw = r; plat_log("%s: the TV or the system does not accept 120 Hz (0x%x)", t->tid, r); if(!r && t->may_ok) hz_tv(2); }
      else ask_video(t, HZ_SET, t->call[0].a);         /* asked for when it was opened as well, but nobody heard the answer then */
    }
    if(t->call[0].what == HZ_BACK) {
      plat_log("%s: the output back at 60 Hz in the running game: %s (0x%x)", t->tid, (int)r < 0 ? hz_error(r) : "accepted", r);
      if((int)r >= 0) { t->hz_res = 0; t->hz_now = 60; t->hz_beats = 1; t->hz_low = 0; t->beat_us = 0; t->beat_at = plat_ms() + 1000; } else t->hz_back = 2;
    }
    if(t->call[0].what == HZ_SET) { t->hz_res = (int)r < 0 && t->hz_kick != 2 ? 2 : 3; t->hz_raw = r; if((int)r >= 0) t->hz_from = plat_ms(); t->hz_why = (int)r >= 0 ? 0 : r == 0x80290016 ? HZ_REFUSED : HZ_ERROR; plat_log("%s: 120 Hz in the running game: %s (0x%x)", t->tid, (int)r < 0 ? hz_error(r) : "accepted", r); }
    if((t->call[0].what == STEP_GET || t->call[0].what == STEP_SET) && un_pid == t->pid && un.way) { float x; memcpy(&x, &r, 4); unity_said(&un, t->pid, t->base, plat_ms(), x); }
    if(t->call[0].what == WIDTH) { if(t->rz == 1) t->rz_w = (int)r; else t->rz_got = (int)r; }
    if(t->call[0].what == HEIGHT) { if(t->rz == 1) { t->rz_h = (int)r; t->rz = 2; } else if(t->rz == 4) t->rz = 5; }
    memmove(t->call, t->call + 1, sizeof(t->call) - sizeof(t->call[0])); t->ncall--; end(t); return;
  }
  end(t); g->live = r ? 2 : 1;
  if(r && t->forced == 4) t->ask_rate = 3;          /* every fourth refresh is more than the system knows: every third */
  plat_log("%s: rate asked for in the running game, answer 0x%x, %llu ms", t->tid, r, (unsigned long long)(plat_ms() - t->tick_since));
}

/* The rate the system is to hear of. With its limit a game that wants 30 says "every second refresh", and that would be 60 now */
static int rate_as(const track_t *t, int on) { return on ? t->hz_level == PACE_HALF : hz_on(t) ? AS_TWICE : AS_OWN; }
static int rate_real(int as, uint32_t own) { return as >= 0 ? as : (int)(as == AS_TWICE ? 2 * own + 1 : own); }
/* and what the game calls for it */
static uint64_t rate_to(track_t *t, int on) {
  t->hz_as = rate_as(t, on);
  if(t->hz_rec && !plat_write_data(t->pid, t->hz_rec + offsetof(hz_t, as), &t->hz_as, 4)) return t->hz_code + HZ_RATE;
  return t->cave + (on ? 0 : PASS);
}

/* The switch was moved while the game runs. */
static void turn(track_t *t, game_t *g, int on, uint64_t now) {
  uint32_t word[4] = {0};
  if(t->note) plat_read(t->pid, t->note, word, 16);
  uint64_t to = t->cave ? rate_to(t, on) : on ? plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode") : t->fn_rate;
  if(!on) for(int i = 0; i < t->nrate; i++) if(t->rate_was[i]) to = t->fn_rate;          /* back to the program that was there */
  int n = to ? point_rate(t, to) : 0;
  /* off again needs to know what the game had asked for */
  int live = n && (on || word[2]) && can_force(t);
  t->ask_rate = live ? rate_real(rate_as(t, on), word[1]) + 1 : 0;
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
  if(!want && un.way && un.was > 0) { t->un_back = un.set; memcpy(&t->un_was, &un.was, 4); }
  if(!want) { unity_off(&un, t->pid); un_pid = 0; g->sm_state = g->sm_hz = 0; return; }
  int was = g->sm_hz; un.full = t->hz_level == PACE_FULL;
  g->sm_state = unity_step(&un, t->pid, now);
  g->sm_hz = g->sm_state == UN_ON ? (int)(un.hz + .5f) : 0;       /* only what was measured is said */
  if(!t->counting && t->fs != 1) g->fps = g->sm_hz && un.pic > 0 ? (int)(1 / un.pic + .5f) : 0;
  if(!was && g->sm_hz) plat_say("%s: %s %d/s", g->name, say()->movement, g->sm_hz);
}

static void own_limit(track_t *t, game_t *g, uint64_t now) {
  if(!t->counting && t->fs != 1 && !t->f5.rec) return;
  if(!t->lifted) {
    if(t->bare && allowed(g)) return;         /* only being measured so far */
    if(t->loose) tighten(t);
    if(t->asked) { t->asked = 0; t->ncall = t->nowcall ? 1 : 0; ask_engine(t, "UnityEngine.Application::set_targetFrameRate", 30, 0); }
    t->own_limit = t->slow = t->own_tries = t->asks = 0; t->loose_at = 0; g->own_limit = 0; return;
  }
  if(low30(t, g)) { t->own_limit = 2; t->own_tries = 3; t->loose_at = now; t->slow = 0; g->own_limit = 0; return; }          /* at 30 because we want it */
  if(!t->own_limit && t->slow >= 4) {
    if(g->engine == ENG_UNITY && un_pid == t->pid && un.state == UN_ON && (!t->loose_at || (now - t->loose_at > 20000 && t->asks < 8))) {      /* the engine's own way first; a new scene may set it again */
      t->asks++; t->loose_at = t->changed = now; t->slow = 0; t->asked = 1;
      ask_engine(t, "UnityEngine.Application::set_targetFrameRate", t->hz_level == PACE_FULL ? 120 : 60, 0); ask_engine(t, "UnityEngine.QualitySettings::set_vSyncCount", 1, 0); return;
    }
    /* only what looks like a limit: 30 and steady. A game that is loading, just draws
     * slowly or has shown that it can do more is left alone */
    if(t->fg_go || t->capped < 4 || t->fseen || now - t->born < 12000) return;
    if(t->named == 3 && t->named_on) { t->own_limit = 2; t->loose_at = now; t->own_tries = 3; t->slow = 0; return; }
    if(t->sixty == 1 || t->named == 1 || (t->tid[0] == 'C' && g->engine == ENG_UNKNOWN && !t->frosty && now - t->born < 20000)) return;       /* what kind of engine it is comes first */
    if(t->sixty == 3) { t->own_limit = 2; t->loose_at = now; t->own_tries = 3; t->slow = 0; return; }
    /* never in a Frostbite game: seen on a console, with nothing else holding it any more the shorter waits made one hang and close. Its own setting is the way there */
    if(t->frosty == 1) { t->own_limit = 2; t->loose_at = now; t->own_tries = 3; t->slow = 0; plat_log("%s: a Frostbite game, its waits are left alone", t->tid); return; }
    t->own_tries++; loosen(t); t->own_limit = 1; t->loose_at = now; t->slow = 0; if(t->loose) t->changed = now;
  } else if(t->own_limit == 1 && now - t->loose_at > 9000) {
    if(t->slow >= 3) { tighten(t); t->own_limit = 2; plat_log("%s: no faster for it, put back", t->tid); } else t->own_limit = 3;
  } else if(t->own_limit == 2 && t->slow == 0 && g->fps > 40) t->own_limit = 0;       /* it was only this part of the game */
  else if(t->own_limit == 2 && t->slow >= 4 && t->own_tries < 3 && now - t->loose_at > (t->own_tries == 1 ? 60000 : 180000)) t->own_limit = 0;       /* a film or a heavy place may have been in the way */
  g->own_limit = t->own_limit == 2;
}

/* An engine that can be told to keep to 30. Without its limit a heavy game often draws 37 to 55: too much for pictures in between, which fill up 30, and not the 60 its
 * owner wants. So where they are wanted and 60 is not held, it is told to do an even 30, and they make 60 of that */
static int can30(const track_t *t) { return t->named == 3 || (ue_pid == t->pid && ue.state == UE_ON && ue.v[0].at) || (un_pid == t->pid && un.state == UN_ON); }
static int low30(const track_t *t, const game_t *g) { return g->fg && g->nat == 2 && allowed(g) && t->lifted && can30(t); }

/* --- Sharpening for PS4 games of any engine -------------------------------
 * The finished picture is made sharper on the graphics chip, between the game's
 * last command list and its way to the TV (gpu/blob.c, gpu/sharp.ll). For that
 * the game must be caught at its start, when it tells the system about its
 * pictures (gpu/reg.c), and it must lend some memory. Only for games whose
 * owner switched it on; nothing of this happens in others. */
#define VIDEO (CAVE_LEN - 1536)          /* 512 bytes of code, before those of the brakes */
#define VCALL 256
#define SETTLED 25000            /* by then a game has taken the memory it needs */
#define SOON 3000                /* where ours was seen to fit beside it, and to work: it may as well be taken at once */

static void sharp_fail(track_t *t, const char *why) { uint32_t off = 0; if(t->block) { plat_write_data(t->pid, t->block + 4, &off, 4); plat_write_data(t->pid, t->block + BLOB_FG + offsetof(fg_t, go), &off, 4); t->fg_go = 0; } t->sharp = SH_FAIL; plat_log("%s: sharpening not possible: %s", t->tid, why); }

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
  t->reg_fn = fn;
  memset(c, 0xcc, sizeof(c)); memcpy(c, gpu_reg, sizeof(gpu_reg));
  for(size_t i = 0; i + 8 <= sizeof(gpu_reg); i++) {
    static const uint64_t a = 0x1122334455667788ull, b = 0x1099aabbccddeeffull;
    if(!memcmp(gpu_reg + i, &a, 8)) memcpy(c + i, &t->rec, 8);
    if(!memcmp(gpu_reg + i, &b, 8)) memcpy(c + i, &fn, 8);
  }
  if(plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, back, sizeof(c)) || memcmp(c, back, sizeof(c)) || !point(t, &t->reg_at, 1, at)) { sharp_fail(t, "could not be written"); return; }
  t->sharp = SH_LISTEN; plat_log("%s: listening for its pictures", t->tid);
}

/* One call with up to six arguments, by way of the per-picture import. */
static int video_call(track_t *t, uint64_t fn, const uint64_t a[6]) {
  static const uint8_t in[] = {0x57, 0x56, 0x52, 0x51, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xec, 0x08}, reg[6][2] = {{0x48, 0xbf}, {0x48, 0xbe}, {0x48, 0xba}, {0x48, 0xb9}, {0x49, 0xb8}, {0x49, 0xb9}},
    out[] = {0x48, 0x83, 0xc4, 0x08, 0x41, 0x59, 0x41, 0x58, 0x59, 0x5a, 0x5e, 0x5f};
  uint8_t c[256], back[256], *p = c; uint64_t at = t->cave + VIDEO + VCALL; uint32_t unset = UNSET;
  if(!fn) return 0;
  about(t, A_MEMORY, "it is asked how much memory it has left, for the sharper picture or pictures in between");
  memset(c, 0xcc, sizeof(c)); memcpy(p, in, sizeof(in)); p += sizeof(in);
  /* only the first time by: the game may come here again before we have looked */
  *p++ = 0x48; *p++ = 0xb9; uint64_t done = t->note + 12; memcpy(p, &done, 8); p += 8; *p++ = 0x81; *p++ = 0x39; memcpy(p, &unset, 4); p += 4; *p++ = 0x75; uint8_t *skip = p++;
  for(int i = 0; i < 6; i++) { memcpy(p, reg[i], 2); memcpy(p + 2, &a[i], 8); p += 10; }
  p = mov_rax(p, fn); *p++ = 0xff; *p++ = 0xd0;
  *p++ = 0x48; *p++ = 0xb9; memcpy(p, &done, 8); p += 8; *p++ = 0x89; *p++ = 0x01;        /* mov [rcx],eax */
  *skip = (uint8_t)(p - skip - 1);
  memcpy(p, out, sizeof(out)); p += sizeof(out);
  p = mov_rax(p, t->home); *p++ = 0xff; *p++ = 0xe0;
  if(plat_write_data(t->pid, t->note + 12, &unset, 4) || plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, back, sizeof(c)) || memcmp(c, back, sizeof(c))) return 0;
  t->now_at = t->tick_at; t->now_home = t->home; t->tick_since = plat_ms(); t->nowcall = 2;
  return t->ticking = point(t, &t->now_at, 1, at);
}

#define SPARE (64ull << 20)              /* what must be left for the game */
#define SPARE_FG (16ull << 20)           /* the same when we only need a little, under 1 or 2 MB */
static uint64_t pitch_of(const rec_t *r) { return ((uint64_t)r->attr.pitch + 127) & ~127ull; }

static uint64_t shot_size(const rec_t *r) { return (pitch_of(r) * ((r->attr.height + 127) & ~127u) * 4 + 0xffff) & ~0xffffull; }
static uint64_t cells_of(const rec_t *r) { uint64_t w = (r->attr.width + 15) / 16, h = (r->attr.height + 15) / 16; return (w * 23 + 2) * h * 4 + 1616; }       /* small pictures, ways and the camera: up to 18 words for each block of 16 x 16, see gpu/fg_core.h */
/* the pictures in between do not need the copy that the sharpening works from */
static uint64_t sharp_size(const track_t *t, const rec_t *r) { return ((t->no_tmp ? 0 : shot_size(r)) + cells_of(r) + BLOB_SIZE + 0x20000 + 0x3fff) & ~0x3fffull; }

/* Called when one of the calls above has come back. */
static void sharp_ready(track_t *t);
static void sharp_answer(track_t *t, uint32_t r) {
  rec_t rec;
  if(plat_read(t->pid, t->rec, &rec, sizeof(rec))) { sharp_fail(t, "its notes are gone"); return; }
  if(t->sharp == SH_NEO) { t->neo = r == 1 && t->base_mode != 1; t->sharp = SH_ROOM; return; }
  if(t->sharp == SH_ROOM) {                    /* a game that runs out of memory later closes */
    uint64_t zero = 0, need = sharp_size(t, &rec) + (t->no_tmp ? SPARE_FG : SPARE); char m[96];
    plat_log("%s: %llu MB of memory free, %llu wanted", t->tid, (unsigned long long)rec.out >> 20, (unsigned long long)need >> 20);
    if(!r && rec.out < need && !t->no_tmp && t->want_fg) { t->no_tmp = 1; plat_log("%s: not enough for the sharper picture", t->tid); return; }        /* asked again for less */
    t->flex_left = rec.out - need;
    if(r || rec.out < need) { snprintf(m, sizeof(m), "it would leave the game too little memory"); sharp_fail(t, m); return; }
    plat_write_data(t->pid, t->rec + offsetof(rec_t, out), &zero, 8); t->sharp = SH_MEM; return;
  }
  if(t->sharp == SH_EXEC) { if(r) sharp_fail(t, "its code cannot be set apart"); else sharp_ready(t); return; }
  if(r || !rec.out) { char m[64]; snprintf(m, sizeof(m), "the game has no memory to spare (0x%x)", r); sharp_fail(t, m); return; }
  t->block = (rec.out + 0x3fff) & ~0x3fffull; t->tmp = (t->block + BLOB_SIZE + 0xffff) & ~0xffffull;
  static uint8_t img[BLOB_SIZE]; memset(img, 0, sizeof(img)); state_t *s = (state_t *)img;
  s->magic = BLOB_MAGIC; s->on = 0; s->nbuf = rec.num; s->alt = (uint32_t)t->neo; s->attr = rec.attr; memcpy(s->buf, rec.buf, sizeof(s->buf)); s->tmp = t->no_tmp ? 0 : t->tmp; s->submit = t->home; s->rec = t->rec;
  ((fg_t *)(img + BLOB_FG))->mem = t->tmp + (t->no_tmp ? 0 : shot_size(&rec)); ((fg_t *)(img + BLOB_FG))->raw = t->tick_fn; memcpy(img + BLOB_GPU + GPU_FG, gpu_fg, sizeof(gpu_fg)); memcpy(img + BLOB_CODE, gpu_blob, sizeof(gpu_blob)); memcpy(img + BLOB_GPU + GPU_COPY, gpu_copy, sizeof(gpu_copy)); memcpy(img + BLOB_GPU + GPU_SHARP, gpu_sharp, sizeof(gpu_sharp));
  about(t, A_PUT, "our part is written into that memory");
  if(plat_write_data(t->pid, t->block, img, sizeof(img)) || plat_read(t->pid, t->block, buf, sizeof(img)) || memcmp(buf, img, sizeof(img))) { sharp_fail(t, "could not be put into the game"); return; }
  t->sharp = SH_EXEC;
}

/* The game has set the page of code apart from the rest: only that one is made to run. */
static void sharp_ready(track_t *t) {
  rec_t rec; uint64_t at = t->block + BLOB_CODE; int alone = 0;
  about(t, A_CODE, "its page of our code is made to run, and stands between it and the TV");
  plat_freeze(t->pid, 1);                   /* the system's list of its memory is changed for that: not while the game changes it too */
  int n = plat_vmas(t->pid, vmas, MAX_VMA);
  for(int i = 0; i < n; i++) alone |= vmas[i].start == at && vmas[i].end == at + 0x4000;
  int no = !alone || plat_read(t->pid, t->rec, &rec, sizeof(rec)) || plat_make_code(t->pid, at, 0x4000); plat_freeze(t->pid, 0);
  if(no) { sharp_fail(t, "its code cannot be made to run"); return; }
  if(!point(t, &t->tick_at, 1, t->block + BLOB_CODE)) { sharp_fail(t, "could not be put in its way"); return; }
  t->home = t->block + BLOB_CODE; t->sharp = SH_WAIT; t->sharp_at = plat_ms();
  plat_log("%s: %u x %u, %u pictures, %s, format 0x%x, pro %d: sharpening ready at 0x%llx", t->tid, rec.attr.width, rec.attr.height, rec.num, rec.attr.linear ? "in lines" : "in tiles", rec.attr.format, t->neo, (unsigned long long)t->block);
}

#define TOO_BIG(r) ((uint64_t)(r).attr.width * (r).attr.height > 1920 * 1088)
static void fg_big(track_t *t, game_t *g, const rec_t *r);
static void sharpen(track_t *t, game_t *g, uint64_t now) {
  t->want_fg = fg_on(g);
  int want = !!(g->gfx & GFX_SHARP); rec_t rec; uint32_t w[4];
  if(t->tid[0] != 'C') return;
  if(g->engine == ENG_UNREAL) want = 0;          /* has its own */
  if(!t->sharp) {
    if((!want && !fg_on(g)) || !allowed(g)) return;
    if(t->old || now - t->born > 2500) { t->sharp = SH_LATE; plat_log("%s: sharpening starts the next time the game is opened", t->tid); }
    else sharp_listen(t);
  }
  if(g->engine != ENG_UNREAL) g->gfx_can |= GFX_SHARP;
  if(want && t->no_tmp) { want = 0; g->sharp = 4; } else
  g->sharp = t->sharp == SH_FAIL ? 3 : t->sharp == SH_LATE ? 4 : want && t->sharp == SH_ON ? 2 : want ? 1 : 0;
  if(t->sharp == SH_LISTEN && !want && (t->fg_next || t->fgs)) return;       /* only here for pictures in between, and these were too big */
  if(t->sharp == SH_LISTEN && t->counting && !t->ask_rate && free_now(t) && now - t->born > (g->fgok == 1 && fg_on(g) ? SOON : SETTLED)) {
    if(now - t->born < SETTLED && !t->fg_early) { t->fg_early = now; plat_log("%s: pictures in between have worked in it before: they begin at once", t->tid); }
    if(t->tick_kind != 2) {
      /* sceVideoOutSubmitFlip: the processor says when, whatever the chip is doing. A list of ours would stand behind
       * those of the next picture, and these may wait for the very flip that comes after ours: for ever */
      char m[128]; int k = 0; while(k < NTICK - 1 && (ticks[k].kind != t->tick_kind || plat_symbol(t->pid, ticks[k].lib, ticks[k].sym) != t->tick_fn)) k++;
      snprintf(m, sizeof(m), "it hands over its pictures in another way, with %s", ticks[k].sym); sharp_fail(t, m); return;
    }
    if(plat_read(t->pid, t->rec, &rec, sizeof(rec)) || !rec.set) { if(now - t->born > 60000) sharp_fail(t, "it never named its pictures"); return; }
    if(rec.attr.width < 640 || rec.attr.width > 3840 || rec.attr.height < 360 || rec.attr.height > 2160 || rec.attr.pitch < rec.attr.width || rec.attr.pitch > 4096 || !rec.num || rec.num > 16) { sharp_fail(t, "pictures of an unknown kind"); return; }
    if(!want && TOO_BIG(rec)) { if(fg_on(g)) fg_big(t, g, &rec); return; }           /* before anything is taken from the game */
    static const uint64_t none[6]; note_set(NOTE_FG, t->tid);
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode"), none)) sharp_fail(t, "no call"); else { t->sharp = SH_NEO; t->no_tmp = !want; }
  } else if(t->sharp == SH_ROOM && !t->ask_rate && free_now(t)) {
    uint64_t a[6] = {t->rec + offsetof(rec_t, out), 0, 0, 0, 0, 0};
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelAvailableFlexibleMemorySize"), a)) sharp_fail(t, "no call");
  } else if(t->sharp == SH_MEM && !t->ask_rate && free_now(t)) {
    if(plat_read(t->pid, t->rec, &rec, sizeof(rec))) { sharp_fail(t, "its notes are gone"); return; }
    uint64_t size = sharp_size(t, &rec); about(t, A_TAKE, "it takes memory for us");
    uint64_t a[6] = {t->rec + offsetof(rec_t, out), size, 0x33, 0, 0, 0};            /* for the processor and for the graphics chip */
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelMapFlexibleMemory"), a)) sharp_fail(t, "no call");
  } else if(t->sharp == SH_EXEC && !t->ask_rate && free_now(t)) {
    about(t, A_SPLIT, "it sets the page of our code apart");
    uint64_t a[6] = {t->block + BLOB_CODE, 0x4000, 1, 0, 0, 0};          /* read only, which is always allowed, splits it off */
    if(!video_call(t, plat_symbol(t->pid, "libkernel.sprx", "sceKernelMprotect"), a)) sharp_fail(t, "no call");
  } else if((t->sharp == SH_WAIT || t->sharp == SH_ON) && now >= t->sharp_at) {
    t->sharp_at = now + 500;
    w[0] = w[1] = 0; if(plat_read(t->pid, t->block, w, 8) || w[0] != BLOB_MAGIC) { if(plat_alive(t->pid)) sharp_fail(t, "its memory is gone"); return; }          /* a game that is ending is read as nothing at all */
    w[0] = w[1];
    if((int)w[0] != want) { if(want) about(t, A_SHARP, "the graphics chip makes its picture sharper"); w[0] = (uint32_t)want; plat_write_data(t->pid, t->block + 4, w, 4); plat_log("%s: sharpening %s", t->tid, want ? "on" : "off"); }
    if(!plat_read(t->pid, t->block + offsetof(state_t, seq), w, 16) && w[1] != t->sharp_seen) { if(t->sharp == SH_WAIT) plat_log("%s: first pictures sharpened (%u, %u left alone, why %u)", t->tid, w[1], w[2], w[3]); t->sharp_seen = w[1]; t->sharp = SH_ON; }
    else if(want && t->sharp == SH_WAIT && w[2] > 600) { char m[64]; snprintf(m, sizeof(m), "its pictures are left alone, reason %u", w[3]); sharp_fail(t, m); }
  }
}

/* --- Pictures in between, experimental -------------------------------------
 * For games that cannot draw more by themselves. The same way in as the
 * sharpening, plus two more pictures of our own that the TV may show: for these
 * the game has to have memory of the right kind left. Between two pictures of
 * the game goes one made from both (gpu/fg_core.h). It adds no speed, only
 * smoothness, and what the game counts stays as it was. */
#define FG_FIELD(f) (t->block + BLOB_FG + offsetof(fg_t, f))
static void fg_fail(track_t *t, const char *why) { uint32_t off = 0; if(t->block) plat_write_data(t->pid, FG_FIELD(go), &off, 4); t->fg_go = 0; t->fgs = FG_FAIL; plat_log("%s: pictures in between not possible: %s", t->tid, why); }

/* Many PS4 games draw more than 1920 x 1080 because the PS5 tells them that it
 * is a PS4 Pro. Four times the memory and the time for each picture in between is
 * more than such a game has left. From its next start on it is told that this is a
 * normal PS4, the same way as for "Performance" (BASE), and that alone brings it
 * to pictures of a size that is known to work. Only while they are wanted, and with
 * nothing new of ours on the graphics chip. If it does not help it is not done again. */
static void fg_big(track_t *t, game_t *g, const rec_t *r) {
  char m[200]; uint32_t n = 0; unsigned w = r->attr.width, h = r->attr.height;
  if(t->base_mode != 1 && t->nneo && g->base != 2) {
    t->fg_next = 1; if(g->base != 1) { g->base = 1; config_save(); }
    plat_log("%s: its pictures are %u x %u, too big for pictures in between. From its next start on it is told that this is a normal PS4, most games draw 1920 x 1080 then", t->tid, w, h); return;
  }
  if(t->base_mode == 1) {
    if(plat_read(t->pid, t->note + 24, &n, 4)) n = 0;
    g->base = 2; config_save(); snprintf(m, sizeof(m), "its pictures are %u x %u, too big, although it was told that this is a normal PS4 (it asked %u times)", w, h, n);
  } else snprintf(m, sizeof(m), "its pictures are %u x %u, too big, and %s", w, h, g->base == 2 ? "being told that this is a normal PS4 did not change that" : "it does not ask which PS4 it runs on");
  fg_fail(t, m);
}

/* Pictures in between were refused for lack of memory: what can be done at the
 * next start of this game. 1 = something. Never again if it did not help or if
 * the game closed early with it. */
#ifndef ROOM_EARLY
#define ROOM_EARLY 60000
#endif
#ifndef STUCK_MS
#define STUCK_MS 20000
#endif
#define ROOM_CODE (CAVE_LEN - 2560 - ROOM_STUB)         /* in front of all the others */
static int no_memory(track_t *t, game_t *g, uint64_t two, uint64_t one) {
  room_t *r = &g->room;
  if(t->roomed) { r->st = ROOM_NEVER; config_save(); plat_log("%s: less memory for the game did not help, not done again", t->tid); return 0; }
  if(r->st == ROOM_NEVER) { plat_log("%s: less memory for the game was tried before, not done again", t->tid); return 0; }
  if(t->old || !room_learn(t->pid, t->base, t->tid, plat_symbol(t->pid, "libkernel.sprx", "sceKernelGetDirectMemorySize"), two, one, r)) { r->st = ROOM_NONE; return 0; }
  game_meta(g); snprintf(r->ver, sizeof(r->ver), "%s", g->ver); if(strchr(r->ver, ' ') || !r->ver[0]) { r->st = ROOM_NONE; return 0; }
  r->st = ROOM_TRY; config_save(); t->fg_next = 1; return 1;
}
/* At its start, before it has taken anything. */
static void make_room(track_t *t, game_t *g, uint64_t now) {
  room_t *r = &g->room;
  if(t->room_seen || !between_ok(g) || (r->st != ROOM_TRY && r->st != ROOM_WORKS)) return;
  if(t->old || now - t->born > 2500) { t->room_seen = 1; plat_log("%s: has all of its memory this time, %s", t->tid, t->old ? "it was running already" : "its code was not there in time"); return; }
  if(plat_held(t->pid) != 1) about(t, A_ROOM, "its memory is made smaller");
  if(r->kind == ROOM_ASKS && !(t->cave && (t->fn_size = plat_symbol(t->pid, "libkernel.sprx", "sceKernelGetDirectMemorySize")))) return;
  t->room_seen = 1; game_meta(g);
  if(strcmp(g->ver, r->ver)) { plat_log("%s: another version than the one that was looked through, its memory is looked at again", t->tid); memset(r, 0, sizeof(*r)); config_save(); return; }
  plat_freeze(t->pid, 1);
  t->roomed = r->kind == ROOM_FIXED ? room_smaller(t->pid, t->base, t->tid, r) : room_tell(t->pid, t->base, t->tid, r, t->fn_size, t->cave + ROOM_CODE);
  plat_freeze(t->pid, 0);
  if(t->roomed < 0) { t->roomed = t->room_seen = 0; return; }          /* its code is not there yet */
  if(!t->roomed && r->kind == ROOM_FIXED) return;                       /* not done this time. What is known about it stays: another version was seen above, and if it still lacks memory it is looked through again */
  if(t->roomed) { t->changed = now; if(r->st == ROOM_TRY) { r->st = ROOM_OPEN; config_save(); plat_log_sync(); } } else { memset(r, 0, sizeof(*r)); config_save(); }
}

/* What the code in the game says about a picture it left alone (blob.c). */
static const char *left_why(uint32_t w) {
  static const char *const s[] = {"nothing", "off", "more command lists at once than usual", "it shows pictures it has not named, or named them again", "pictures of an unknown kind", "its last command list has no place for the way to the TV",
    "the graphics chip is behind", "nothing to go in between", "the system refused them", "the system had too many waiting", "", "to be quicker", "another video output, or not in step with the TV", "too many pictures wait for the TV"};
  return w < sizeof(s) / sizeof(*s) ? s[w] : "unknown";
}

/* One picture as the game has them: the space between two of its own, if that makes sense */
static uint64_t one_shot(const rec_t *r) {
  uint64_t best = shot_size(r), least = (uint64_t)r->attr.width * r->attr.height * 4;
  for(uint32_t i = 0; i < r->num; i++) for(uint32_t j = 0; j < r->num; j++) if(r->buf[i] && r->buf[j] > r->buf[i]) { uint64_t d = r->buf[j] - r->buf[i]; if(d >= least && d < best && !(d & 0xffff)) best = d; }
  return best;
}

static void fg_answer(track_t *t, uint32_t r) {
  rec_t rec; uint64_t w[3], z[16]; char m[80];
  if(plat_read(t->pid, t->rec, &rec, sizeof(rec)) || plat_read(t->pid, FG_FIELD(buf), w, 16) || plat_read(t->pid, FG_FIELD(phys), &w[2], 8)) { fg_fail(t, "its memory is gone"); return; }
  if(t->fgs == FG_ALLOC) { snprintf(m, sizeof(m), "the game has left no memory for pictures (0x%x)", r); int none = r == 0x80020023 || r == 0x8002000c; if(r && none && t->fg_n > 1) { t->fg_n = 1; plat_log("%s: no memory for two pictures (0x%x), trying one", t->tid, r); } else if(r && none && t->flex_left > one_shot(&rec) + 0x10000) { plat_log("%s: none for one either, trying the other kind of memory", t->tid); t->fg_flex = 1; t->fgs = FG_FLEX; } else if(r) { fg_fail(t, m); game_t *g = game_get(t->tid, 0); if(none && g) no_memory(t, g, 2 * one_shot(&rec) + (16ull << 20), one_shot(&rec) + (16ull << 20)); } else { t->fg_room = w[2]; t->fgs = FG_MAP; } return; }
  /* 16 MB in one piece are rare, two times 8 less so */
  if(t->fgs == FG_ALLOC2) { t->fg_room = w[2]; t->fgs = r ? FG_REG : FG_MAP2; return; }
  if(t->fgs == FG_MAP2) { if(!r && w[1] && !(w[1] & 0xffff)) t->fg_n = 2; t->fgs = FG_REG; return; }
  if(t->fgs == FG_GIVE) { fg_fail(t, "the system does not take pictures in this kind of memory"); game_t *g = game_get(t->tid, 0); if(g) no_memory(t, g, 2 * one_shot(&rec) + (16ull << 20), one_shot(&rec) + (16ull << 20)); return; }
  if(t->fgs == FG_NOTES) {                      /* where the system says which pictures are being shown */
    if((int)r <= 0 || plat_read(t->pid, FG_FIELD(shown), w, 8) || !w[0] || plat_read(t->pid, w[0], z, sizeof(z))) { fg_fail(t, "cannot tell which pictures are being shown"); return; }
    t->fgs = FG_READY; { game_t *g = game_get(t->tid, 0); if(g && t->roomed && g->room.st == ROOM_OPEN) { g->room.st = ROOM_WORKS; config_save(); } } t->fg_at = 0; t->fg_ready = plat_ms(); plat_log("%s: ready for pictures in between, %d of our own after the game's %u", t->tid, t->fg_n, rec.num); return;
  }
  if(t->fgs == FG_REG) {
    if((int)r < 0) { snprintf(m, sizeof(m), "the system does not take our pictures (0x%x)", r); if(t->fg_flex) { plat_log("%s: %s", t->tid, m); t->fgs = FG_GIVE; } else fg_fail(t, m); return; }
    uint32_t first = rec.num, num = rec.num; plat_write_data(t->pid, t->block + offsetof(state_t, nbuf), &num, 4); plat_write_data(t->pid, t->block + offsetof(state_t, buf), rec.buf, sizeof(rec.buf)); uint32_t one = t->fg_n < 2; plat_write_data(t->pid, FG_FIELD(first), &first, 4); plat_write_data(t->pid, FG_FIELD(one), &one, 4);
    uint64_t ask = plat_symbol(t->pid, VO_LIB, "sceVideoOutGetFlipStatus"); uint32_t mine; if(!ask || plat_read(t->pid, FG_FIELD(handle), &mine, 4) || plat_write_data(t->pid, FG_FIELD(mine), &mine, 4) || plat_write_data(t->pid, FG_FIELD(status), &ask, 8)) { fg_fail(t, "the system does not say how many are waiting"); return; }
    t->fgs = FG_NOTES; return;
  }
  if(r || !w[0]) { snprintf(m, sizeof(m), "its memory could not be used (0x%x)", r); fg_fail(t, m); return; }
  t->fg_got = w[0]; w[0] = (w[0] + 0xffff) & ~0xffffull; w[1] = t->fg_n > 1 ? w[0] + one_shot(&rec) : 0;
  if(plat_write_data(t->pid, FG_FIELD(buf), w, 16)) fg_fail(t, "its memory is gone"); else t->fgs = t->fgs == FG_MAP && t->fg_n == 1 ? FG_ALLOC2 : FG_REG;
}

/* Whether the console goes off while a game has pictures in between is only
 * known afterwards: a note says which game it is and when the console was
 * started, and goes when the game ends (safe.c). Still there after another start
 * of the console, that game goes without them. And none of the PS4 games has them
 * any more until each is switched on again: there they are our own code on the
 * graphics chip, and two consoles went off so far. */
static void none_between(const char *but) {
  int n = 0;
  for(int i = 0; i < ngames; i++) if(own_code(&games[i]) && strcmp(games[i].tid, but)) { own_code_off(&games[i]); n++; plat_log("%s: pictures in between and the sharper picture are off, as the console went off. They can be switched on again in the app", games[i].tid); }
  if(n) config_save();
}
void between_lost(void) {
  char tid[10]; game_t *g;
  if(!note_lost(NOTE_FG, tid) || !(g = game_get(tid, 1))) return;
  if(tid[0] == 'C') own_code_off(g); else g->fg = 0;
  g->fgx = 1; config_save(); plat_log("%s: the console went off with pictures in between or the sharper picture, off%s", tid, tid[0] == 'C' ? ", and they stay off for this game" : ""); plat_notify("%s: %s", g->name[0] ? g->name : tid, say()->fgoff);
  none_between(tid);
}
/* The same for the first minutes of any game: if the console goes off in them, that game is left alone from then on, whatever else was on. */
#define FIRST 180000
void start_lost(void) {
  char tid[10]; game_t *g;
  if(note_lost(NOTE_RUN, tid)) plat_log("%s: was running when the console went off or was switched off", tid);
  if(!note_lost(NOTE_START, tid) || !(g = game_get(tid, 1))) return;
  if(g->fg || own_code(g)) g->fgx = 1;
  if(tid[0] == 'C') own_code_off(g);
  g->mode = MODE_OFF; g->bad = 2; g->fg = 0; config_save(); plat_log("%s: the console went off in its first minutes, it is left alone now", tid);
  plat_notify("%s: the console went off while it started. v0idFPS leaves it alone now, turn it on again in the app if it was not that", g->name[0] ? g->name : tid);
  none_between(tid);
}
static void note_now(void) {
  const char *first = "", *who = "", *any = ""; uint64_t at = plat_ms();
  for(int i = 0; i < MAX_TRACK; i++) {
    track_t *t = &tr[i]; game_t *g = t->pid ? game_get(t->tid, 0) : NULL; if(!g) continue;
    if(!any[0]) any = t->tid;
    if(!first[0] && !left_alone(g) && at - t->born < FIRST) first = t->tid;          /* also one that is switched off: it is read, and hooked for being switched on */
    int busy = (t->sharp > SH_LISTEN && t->sharp < SH_FAIL && t->fgs != FG_FAIL) || (t->fgs > FG_NONE && t->fgs < FG_FAIL) || t->f5.ready || fg5_busy(&t->f5);          /* from the first thing that is asked for them */
    if(!who[0] && busy && (fg_on(g) || own_code(g) || t->fg_go || t->f5.go)) who = t->tid;
  }
  note_set(NOTE_START, first); note_set(NOTE_FG, who); note_set(NOTE_RUN, any);
}

static void both_slow(track_t *t, game_t *g, uint64_t now);
static void between(track_t *t, game_t *g, uint64_t now) {
  rec_t rec; uint32_t w[3]; uint64_t zero[3] = {0};
  if(!t->fg_go) g->gen = 0;
  if(!fg_on(g) && !t->fg_go) { g->fgs = g->fg ? 5 : 0; return; }
  g->fgs = t->tid[0] != 'C' || t->sharp == SH_FAIL || t->fgs == FG_FAIL ? 3 : t->sharp == SH_LATE ? 4 : t->fgs != FG_READY ? 1 : t->fg_go ? 2 : 5;
  int both = game_both(g); both_slow(t, g, now);
  if(t->fg_next || (hz_on(t) && fg_on(g) && !both)) { g->fgs = 4; return; }
  if(t->tid[0] != 'C' || t->sharp < SH_WAIT || t->sharp > SH_ON) return;
  if(t->fgs < FG_READY) {
    if(t->ask_rate || !free_now(t)) return;
    if(plat_read(t->pid, t->rec, &rec, sizeof(rec)) || plat_read(t->pid, FG_FIELD(handle), &w[0], 4)) { fg_fail(t, "its memory is gone"); return; }
    if(rec.set != 1 || rec.num < 2 || rec.num > 14) { fg_fail(t, "pictures of an unknown kind"); return; }
    if(TOO_BIG(rec)) { fg_big(t, g, &rec); return; }
    if(!w[0]) return;                            /* no picture has come by yet */
    if(!t->fg_n) t->fg_n = 2;
    t->fg_len = (uint64_t)t->fg_n * one_shot(&rec) + (t->fgs >= FG_FLEX && t->fg_flex ? 0x10000 : 0);
    uint64_t none[6] = {0}, *a = none; const char *fn = NULL;
    if(t->fgs == FG_NONE) {
      if(plat_write_data(t->pid, FG_FIELD(buf), zero, 16) || plat_write_data(t->pid, FG_FIELD(phys), zero, 8)) { fg_fail(t, "its memory is gone"); return; }
      t->fgs = FG_ALLOC; return;                 /* from here on each number is what is asked next: a call that was cut short is made again */
    } else if(t->fgs == FG_ALLOC || t->fgs == FG_ALLOC2) { fn = "sceKernelAllocateMainDirectMemory"; a[0] = t->fg_len; a[1] = 0x10000; a[2] = 3; a[3] = FG_FIELD(phys); }        /* the kind the graphics chip likes best */
    else if(t->fgs == FG_MAP || t->fgs == FG_MAP2) { fn = "sceKernelMapDirectMemory"; a[0] = FG_FIELD(buf) + (t->fgs == FG_MAP2 ? 8 : 0); a[1] = t->fg_len; a[2] = 0x33; a[4] = t->fg_room; a[5] = 0x10000; }
    else if(t->fgs == FG_FLEX) { fn = "sceKernelMapFlexibleMemory"; a[0] = FG_FIELD(buf); a[1] = t->fg_len; a[2] = 0x33; }
    else if(t->fgs == FG_GIVE) { fn = "sceKernelReleaseFlexibleMemory"; a[0] = t->fg_got; a[1] = t->fg_len; }
    else if(t->fgs == FG_NOTES) { a[0] = w[0]; a[1] = FG_FIELD(shown); if(!video_call(t, plat_symbol(t->pid, VO_LIB, "sceVideoOutGetBufferLabelAddress"), a)) fg_fail(t, "no call"); return; }
    else if(t->fgs == FG_REG) { a[0] = w[0]; a[1] = rec.num; a[2] = FG_FIELD(buf); a[3] = (uint64_t)t->fg_n; a[4] = t->rec + offsetof(rec_t, attr); }
    if(!video_call(t, fn ? plat_symbol(t->pid, "libkernel.sprx", fn) : t->reg_fn, a)) fg_fail(t, "no call");
    return;
  }
  if(t->fgs != FG_READY) return;
  if(t->fg_seen != 3) {                          /* the system's notes about the game's own pictures have to change as expected: the graphics chip will wait for ours */
    uint64_t at, z[16]; int own = 0;
    if(plat_read(t->pid, FG_FIELD(shown), &at, 8) || plat_read(t->pid, FG_FIELD(first), &w[0], 4) || w[0] > 16 || plat_read(t->pid, at, z, sizeof(z))) { fg_fail(t, "its memory is gone"); return; }
    for(uint32_t i = 0; i < w[0]; i++) own |= z[i] == 0 ? 1 : z[i] == 1 ? 2 : 4;
    t->fg_seen |= own;
    if(t->fg_seen & 4 || (t->fg_seen != 3 && now - t->fg_ready > 20000)) { plat_log("%s: notes %llx %llx %llx", t->tid, (unsigned long long)z[0], (unsigned long long)z[1], (unsigned long long)z[2]); fg_fail(t, "cannot tell which pictures are being shown"); }
    return;
  }
  if(now < t->fg_at) return;
  uint64_t was = t->fg_at; t->fg_at = now + 1000;
  if(plat_read(t->pid, FG_FIELD(made), w, 12)) { fg_fail(t, "its memory is gone"); return; }
  if(t->fg_go && was) g->gen = (int)((uint64_t)(w[0] - t->fg_made) * 1000 / (now - was + 1000));
  t->fg_made = w[0];
  if(t->fg_go && w[0] != t->fg_from) {
    t->fg_try = 1; if(!g->fgok && ++t->fg_well >= 60) { g->fgok = 1; config_save(); plat_log("%s: pictures in between work in it: from its next start on they begin at once", t->tid); }
  }
  if(t->fg_go) {                                 /* how long it takes, on average; said after 8 s and then every minute */
    uint64_t c[10]; uint32_t skipped = 0;
    if(!plat_read(t->pid, FG_FIELD(time), c, sizeof(c)) && !plat_read(t->pid, FG_FIELD(skipped), &skipped, 4)) {
      int ok = 1; for(int i = 1; i < 10; i++) ok &= c[i] > c[i - 1] && c[i] - c[i - 1] < 10000000;
      if(ok) { t->fg_nms++; for(int i = 1; i < 10; i++) t->fg_ms[i] += (double)(c[i] - c[i - 1]) / 1e5; }
    }
    if(now >= t->fg_say) {
      char m[160] = ""; int k = 0;
      for(int i = 1; i < 10 && t->fg_nms; i++) { k += snprintf(m + k, sizeof(m) - (size_t)k, " %.2f", t->fg_ms[i] / t->fg_nms); t->fg_ms[i] = 0; }
      plat_log("%s: %u made in %d s, %u without (why %u, %u of them to be quicker), the game draws %d. ms: waiting, then each step:%s", t->tid, w[0] - t->fg_from, (int)((now - t->fg_said) / 1000), w[1], w[2], skipped, g->fps, m);
      t->fg_nms = 0; t->fg_from = w[0]; t->fg_said = now; t->fg_say = now + 60000;
    }
  }
  if(t->fg_go && w[0] == t->fg_from && now - t->fg_since > 20000 && t->fg_try != 1) { t->fg_try = 1; plat_log("%s: not one picture in between so far, all of its own are passed on as they are: %s", t->tid, left_why(w[2])); }
  if(t->fg_go && w[2] == 8) { fg_fail(t, "the system does not take them"); return; }
  /* a game that goes faster for it hangs its time on the pictures shown */
  if(t->fg_go && !both && now - t->fg_since < 6000 && g->fps > 40 && g->fps * 10 > t->fg_fps * 14 && ++t->fg_bad >= 2) { fg_fail(t, "the game would go too fast"); return; }
  /* and a game that draws fewer because of us: many go slower as a whole then. Stopped, and if it recovers without us, that was the reason */
  if(t->fg_go && now - t->fg_since > 4000) t->fg_low = g->fps > 0 && g->fps * 100 < t->fg_fps * 88 ? t->fg_low + 1 : 0;
  int weak = t->fg_go && t->fg_low >= 4;
  if(weak) { t->fg_low = 0; t->fg_was = g->fps; t->fg_pause = now; }
  if(t->fg_pause && !weak) {
    if(now - t->fg_pause < 5000) return;
    if(t->fg_was && g->fps * 100 > t->fg_was * 112 && ++t->fg_blame >= 2) { fg_fail(t, "the game itself draws fewer pictures with them, it has no time to spare"); return; }
    t->fg_was = 0; if(now - t->fg_pause > 15000) t->fg_pause = 0;
  }
  int go = !t->fg_pause && fg_on(g) && (both ? hz_on(t) && t->hz_level == PACE_FULL : !hz_on(t) && !own_60(t)) && allowed(g) && (t->lifted || t->bare)
    && (both ? g->fps >= (t->fg_go ? HOLDS_60 - 5 : HOLDS_60) : t->fg_go ? g->fps <= 45 : g->fps >= 10 && g->fps <= 36);
  if(go && !t->fg_go) { if(++t->fg_calm < (g->fgok == 1 ? 2 : 5)) return; } else t->fg_calm = 0;          /* a game that has just lost its limit may be about to go a lot faster */
  if(go == t->fg_go) return;
  t->fg_calm = 0; if(go) { note_set(NOTE_FG, t->tid); about(t, A_GO, "pictures in between go on"); }
  uint32_t v = (uint32_t)go;
  if(plat_write_data(t->pid, FG_FIELD(go), &v, 4)) { fg_fail(t, "its memory is gone"); return; }
  t->fg_go = go; t->fg_from = w[0]; t->fg_since = t->fg_said = now; t->fg_say = now + 8000; t->fg_nms = 0; memset(t->fg_ms, 0, sizeof(t->fg_ms)); t->fg_bad = 0; t->fg_fps = both && g->fps > 60 ? 60 : g->fps;          /* at 120 Hz it gets every second refresh, no more */
  plat_log("%s: pictures in between %s, the game draws %d (%u made, %u without, why %u)", t->tid, go ? "on" : "off", g->fps, w[0], w[1], w[2]);
}

/* Games made for the PS5 have theirs in fg5.c. It has to be there before the
 * game names its pictures, so this is asked from the very start. */
#define ROOM5 (CAVE_LEN - 2560)          /* 1024 bytes of code, before all the others */
static int hz_first(const track_t *t, const game_t *g) { return hz_on(t) || g->hz_state == 1 || (g->hz_state == 3 && (!t->hz_now || t->hz_now >= 90)); }       /* 120 Hz, or it is not known yet */
/* 120 Hz and pictures in between, in a game that does not hold 60 after all: one of its own for two refreshes does not work out then. Back to 60 Hz, where
 * they go between 30, and remembered */
static void both_slow(track_t *t, game_t *g, uint64_t now) {
  if(!game_both(g) || !hz_on(t) || (int)t->fps_n == t->both_n || now - t->born < 30000) return;
  t->both_n = (int)t->fps_n; t->both_low = g->fps >= 10 && g->fps < HOLDS_60 ? t->both_low + 1 : 0;
  if(t->both_low < 15) return;
  t->both_low = 0; g->hz120 = g_hz ? 2 : 0; config_save(); plat_log("%s: %d of its own, too few for 60 and 60 in between: back to 60 Hz", t->tid, g->fps);
}
static void between5(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 0);
  if(!g || t->tid[0] != 'P') return;
  /* not in PS5 games with Unreal Engine: every console that went off in a PS5 game so far did so with that engine, the last one with pictures in between on, while
   * it drew 705 pictures a second to load (#15). Until it is known why, nothing of ours for its pictures goes into such a game */
  if(t->eng == ENG_UNREAL || g->engine == ENG_UNREAL) {
    if(fg_on(g)) { g->fgs = 3; if(!t->no_ue) { t->no_ue = 1; plat_log("%s: no pictures in between in PS5 games with Unreal Engine for now: a console went off with them", t->tid); } }
    if(!fg5_busy(&t->f5) && !t->f5.rec) return;
  }
  int keeps = g->slow && game_on(g) && !g_hot;           /* has its limit because it goes too fast without: off only while there are ours, see blob5.c */
  if(fg_on(g) && t->base && t->fn_rate && !t->old && !t->cave && (allowed(g) || keeps)) { about(t, A_LIFT, "code of ours at the end of its code"); place_cave(t); }
  fg5_game_t a = {t->pid, t->old, t->tid, t->base, t->born, t->cave ? t->cave + ROOM5 : 0, t->note, t->nrate ? t->rate_at[0] : t->nopen ? t->open_at[0] : 0, g->fgok == 1, keeps && t->nrate, game_both(g) && hz_on(t)};
  int was = g->fgs, at = t->f5.step, s = fg5_step(&t->f5, &a, fg_on(g) && !t->no_ue, ((allowed(g) && (t->lifted || t->bare)) || (keeps && t->rate_done)) && (game_both(g) ? hz_on(t) && t->hz_level == PACE_FULL : !hz_first(t, g)), now);
  g->fgs = s == FG5_SOON && t->f5.ready && !t->f5.go ? 5 : s; g->gen = t->f5.made;
  if(t->f5.small && !t->fg_next) {               /* too little memory for one of that size: told that the TV has 1080 lines, some games register smaller ones then, as "Performance" does it */
    t->f5.small = 0;
    if(no_memory(t, g, t->f5.two, t->f5.single)) ;
    else if(t->f5.wide && t->base_mode != 1 && t->nneo && g->base != 2) { t->fg_next = 1; g->base = 1; config_save(); plat_log("%s: from its next start on it is told that the TV has 1080 lines, smaller pictures need less memory", t->tid); }
    else if(t->base_mode == 1 && g->base == 1) { g->base = 2; config_save(); plat_log("%s: its pictures are no smaller although it was told that the TV has 1080 lines, not done again", t->tid); }
  }
  if(t->f5.go && !g->fgok && ++t->fg_well > 1200) { g->fgok = 1; config_save(); plat_log("%s: pictures in between work in it: from its next start on they begin sooner", t->tid); }
  if(t->f5.refused && g->fgok == 1) { g->fgok = 2; config_save(); plat_log("%s: too soon for pictures in between: from its next start on they wait as long as before", t->tid); }
  if(t->f5.ready && t->roomed && g->room.st == ROOM_OPEN) { g->room.st = ROOM_WORKS; config_save(); plat_log("%s: with less memory of its own there is room for ours", t->tid); }
  both_slow(t, g, now);
  if((t->fg_next || (hz_on(t) && !game_both(g))) && fg_on(g)) g->fgs = 4;          /* wanted while it runs at 120 Hz: the output goes back to 60 with its next start */
  if((s == FG5_ON && was != FG5_ON) || (fg5_busy(&t->f5) && t->f5.step != at)) t->changed = now;              /* should it close now, that was why */
  if(t->fg_next) t->changed = 0;                 /* its owner is asked to start it again: closing it now says nothing */
  if(t->f5.rec && t->f5.when != t->f5_at) { t->f5_at = t->f5.when; say_fps(t, g, t->f5.fps); }          /* what the TV shows would count ours as well */
}

/* Wanted, not there, and nobody said why: whatever it is, it is said within a
 * minute of the start, and again when the reason is another one. */
#ifndef FG_QUIET
#define FG_QUIET 45000
#endif
static void quiet(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 0); const char *why = NULL; rec_t rec; int v = 0, five = t->tid[0] == 'P';
  if(!g || !fg_on(g) || now - t->born < FG_QUIET || now < t->fg_quiet) return;
  t->fg_quiet = now + 5000;
  if(five ? t->f5.go || t->f5.step >= FG5_END : t->fg_go || t->fg_next || t->sharp == SH_FAIL || t->sharp == SH_LATE || t->fgs == FG_FAIL) { t->fg_told = NULL; return; }       /* works, or it was said */
  if(five) why = fg5_waits(&t->f5);
  else if(t->rate_done && !t->sharp && !game_on(g)) why = "v0idFPS is off for this game, so it has its limit, and with it there is no room in between";          /* nothing was prepared for them either */
  else if(!t->rate_done || !t->sharp) why = "it is not known yet how it asks for its frame rate";
  else if(t->sharp == SH_LISTEN) why = !t->counting ? "none of the ways of showing a picture that are known here was found in it" : !g->fps ? "it does not use any of the ways of showing a picture that are known here, or shows none"
    : t->ask_rate || !free_now(t) ? "it has not answered since it was asked for its frame rate" : plat_read(t->pid, t->rec, &rec, sizeof(rec)) || !rec.set ? "it has not named its pictures since we listen" : NULL;
  else if(t->sharp < SH_WAIT || t->fgs < FG_READY) why = t->sharp >= SH_WAIT && t->fgs == FG_NONE ? "its pictures do not come by where we wait for them" : "it has not handed over a picture since it was asked for memory";
  if(!why) {
    v = g->fps;
    why = g_hot ? "the console is too hot" : g->slow && !five ? "it goes too fast without its limit and has it back, and with it there is no room in between. In the app, turn this game off and on again to have it without"
      : five && g->slow && t->f5.ready && !t->f5.go && !t->nrate && !t->bare ? "it goes too fast without its limit, and how it asks for that is not known" : !game_on(g) ? "v0idFPS is off for this game, so it has its limit, and with it there is no room in between" : !t->lifted && !t->bare && !(five && g->slow) ? "its limit could not be lifted, and with it there is no room in between"
      : game_both(g) && !hz_on(t) ? "60 in between are wanted, and the TV does not run at 120 Hz" : game_both(g) ? "it draws %d by itself, at 120 Hz they are for games that hold 60" : (five && hz_first(t, g)) || hz_on(t) ? "the TV runs at 120 Hz for it, they are for 60" : t->fg_pause ? "paused, the game got slower by them" : v > 36 ? "it draws %d by itself, they are for 36 or less"
      : v < 10 && !five ? "it draws only %d, they are for 10 or more" : NULL;
  }
  if(!why || why == t->fg_told) return;
  char m[256]; snprintf(m, sizeof(m), why, v);
  t->fg_told = why; t->fg_quiet = now + 60000; plat_log("%s: pictures in between are wanted but not on: %s", t->tid, m);
}

static void sharp_out(track_t *t) {
  uint32_t off = 0;
  if(t->block && t->fgs) plat_write_data(t->pid, FG_FIELD(go), &off, 4);
  if(t->block) plat_write_data(t->pid, t->block + 4, &off, 4);
  if(t->reg_at) point(t, &t->reg_at, 1, t->reg_fn);
}

#ifdef LAB
/* How do engines nobody knows call the size they draw at? Only for the log: names in the game that say so, once for each start, a piece at a time */
static void size_names(track_t *t, uint64_t now) {
  static int pid, n, vn; static uint64_t at; static vma_t vm[4096]; static uint8_t b[(1 << 20) + 64]; static const char *const say[] = {"Resolution", "resolution", "RenderScale", "renderScale", "ScreenScale", "RenderWidth", "RenderHeight", "renderWidth", "BufferWidth", "DynamicRes", "dynamicRes", "Upscal", "upscal"};
  if(pid != t->pid) { if(now - t->born < 45000 || !t->base) return; pid = t->pid; n = 0; at = 0; vn = module_vmas(pid, t->base, vm, 4096); }
  if(at == ~0ull || n >= 80) return;
  for(int i = 0; i < vn; i++) {
    if(vm[i].end <= at || !(vm[i].prot & P_R) || (vm[i].prot & P_W)) continue;
    uint64_t a = vm[i].start > at ? vm[i].start : at; if(a == vm[i].start && vm[i].prot & P_X && !plat_code_open(pid, a)) continue;
    size_t len = vm[i].end - a > sizeof(b) ? sizeof(b) : (size_t)(vm[i].end - a); at = a + (len < 1 << 20 ? len : 1 << 20);
    if(plat_read(pid, a, b, len)) return;
    for(size_t k = 0; k + 64 < len && n < 80; k++) for(size_t q = 0; q < sizeof(say) / sizeof(*say); q++) {
      size_t l = strlen(say[q]); if(b[k] != (uint8_t)say[q][0] || memcmp(b + k, say[q], l)) continue;
      size_t f = k, e = k + l; while(f && k - f < 40 && b[f - 1] > 32 && b[f - 1] < 127) f--; while(e < len && e - k < 48 && b[e] > 32 && b[e] < 127) e++;
      if(e < len && !b[e] && (!f || !b[f - 1])) { plat_log("%s: a name at +0x%llx: %.*s", t->tid, (unsigned long long)(a + f - t->base), (int)(e - f), b + f); n++; }
      k = e; break;
    }
    return;
  }
  at = ~0ull; plat_log("%s: %d names that have to do with its resolution", t->tid, n);
}
#endif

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
    int w = t->rz_now == RES_720 ? (t->rz_h > 720 ? t->rz_w * 720 / t->rz_h : t->rz_w) : t->rz_w * t->rz_now / 100; if(w > 3840) w = 3840;
    g->res_state = t->rz_got > w - 16 && t->rz_got < w + 16 ? 2 : 3; t->rz = 2;
    plat_log("%s: is %d wide now%s", t->tid, t->rz_got, g->res_state == 2 ? "" : ", it does not change");
  }
  if(t->rz == 3) { t->rz = ask_engine4(t, WIDTH, 0, 0, 0, 0) && ask_engine4(t, HEIGHT, 0, 0, 0, 0) ? 4 : 9; return; }
  if(t->rz != 2 || res == t->rz_now) return;
  int k = res == RES_720 ? (t->rz_h > 720 ? (72000 + t->rz_h - 1) / t->rz_h : 100) : res; if(t->rz_w * k > 3840 * 100) k = 3840 * 100 / t->rz_w;           /* there is no memory for more */
  uint32_t w = (uint32_t)(t->rz_w * k / 100) & ~7u, h = (uint32_t)(t->rz_h * k / 100) & ~7u;
  if(res == 100) { w = (uint32_t)t->rz_w; h = (uint32_t)t->rz_h; }
  if(res == RES_720 && t->rz_h > 720) { h = 720; w = (uint32_t)(t->rz_w * 720 / t->rz_h) & ~7u; }
  plat_log("%s: from %d x %d to %u x %u", t->tid, t->rz_w, t->rz_h, w, h);
  if(!ask_engine4(t, "UnityEngine.Screen::SetResolution", w, h, 1, 0)) { t->rz = 9; g->res_state = 3; return; }
  t->rz_now = res; t->rz = 3; t->rz_at = now + 2000; t->changed = now; g->res_state = 1;
}

/* The picture, in games of the engines we know. */
/* Some engines have a smallest step of 1/30 s: with more pictures than that a
 * second their games go too fast. It stands in their data twice in a row (the
 * smallest and the wanted one). Made as short as the engines themselves go, the
 * step is as long as the picture took. What HSgod found out for one game with
 * ViceTuner (GPL-3.0), here for any that looks like it, and only kept if the
 * clock of the game then goes right. */
static int step_floor(track_t *t, int i, int off) {
  static const uint8_t is[] = {0x89, 0x88, 0x08, 0x3d, 0x89, 0x88, 0x08, 0x3d}, to[] = {0x3e, 0xc3, 0xae, 0x39, 0x3e, 0xc3, 0xae, 0x39};
  uint8_t b[8]; uint64_t at = ck.pair[i];
  return !plat_read(t->pid, at, b, 8) && !memcmp(b, off ? is : to, 8) && !plat_write_data(t->pid, at, off ? to : is, 8);
}
static int step_wanted(track_t *t, game_t *g);
static void right_speed(track_t *t, game_t *g) {
  if(!t->lifted) {                               /* has its limit: as it was */
    if(t->fix) { step_floor(t, t->fix - 1, 0); t->fix = 0; }
    t->fast = g->fixed = 0; t->fix_round = ck.round; return;
  }
  if(t->fix_round == ck.round) return;
  t->fix_round = ck.round;
  if(!ck.speed) return;
  if(ck.speed > 115 && t->hz_level == PACE_FULL && t->frost_fast == 1) {      /* its own clocks say how fast it goes, and they are ours; something in it that never takes steps of less than 10 ms was taken for its time */
    if(!t->fast++) plat_log("%s: something in it goes at %d%% at 120; its clocks are right", t->tid, ck.speed);
    return;
  }
  if(ck.speed > 115 && t->hz_level == PACE_FULL) {           /* its time goes with the pictures: back to 60 first, that may be all */
    if(++t->fast >= 2) { t->fast = 0; t->hz_cap = HZ_TOO_FAST; plat_log("%s: goes too fast with more than 60 (%d%%)", t->tid, ck.speed); }
    return;
  }
  if(ck.speed <= 115) { t->fast = 0; if(t->fix && !g->fixed) { g->fixed = 1; plat_log("%s: goes at its own speed again, %d%%", t->tid, ck.speed); } return; }
  if(++t->fast < 2) return;                      /* once may be a film or a new place */
  t->fast = g->fixed = 0;
  int i = t->fix; if(i) step_floor(t, i - 1, 0);
  for(; i < ck.npair; i++) if(step_floor(t, i, 1)) { t->fix = i + 1; plat_log("%s: goes too fast (%d%%), its smallest step made shorter", t->tid, ck.speed); return; }
  t->fix = 0; if(step_wanted(t, g)) return;
  g->slow = 1; config_save();
  plat_log("%s: goes too fast (%d%%) and cannot be helped: has its limit back", t->tid, ck.speed);
}

/* A PS4 game that is no faster without its request for 30, or never makes one: is it Frostbite? That engine has a limit of its own, in its settings. The first
 * time such a game runs it is learned where they are, and its clocks are changed with them; from its next start on they are changed before the engine makes its clocks (early_setting). */
/* 60 of its own come first, also where pictures in between are wanted: those are for a game that was seen not to hold 60, see native() */
static int full_rate(const game_t *g) { return allowed(g) && (!g->fg || g->nat != 2); }
/* t->frost: 0 = not known yet, 3 = at 60, 4 = nothing to be done, 5 and 6 = what counts in the running game is looked for, 9 = known and at 30 */
static void setting_on(track_t *t, game_t *g, uint64_t now) { t->frost = 3; t->frosty = 1; t->frost_lev = now; t->frost_n = 0; t->frost_at = 0; t->frost_look = now + 4000; t->frost_seen = 0; t->changed = now; t->slow = 0; if(!t->lifted) g->state = ST_LIFTED; g->own_limit = 0; }
/* Its steps are as long as they say, whatever the pictures take: with fewer than that the game goes slower as a whole. So once it has held 60 for a moment, on an
 * output of 120 Hz, its rate goes up to 120, and then follows what it draws, in tens. Now and then 120 are tried again for a moment, less often each time that brought nothing.
 * Where a steady one is chosen it is 120 or 60 */
#define FROST_LEAST 110
static void frost_to(track_t *t, int to, uint64_t now) {
  if(!frost_hold(t->pid, t->tid, to, 1)) return;
  if(t->frost_said++ < 12) plat_log("%s: Frostbite, steps of 1/%d now", t->tid, to);
  t->frost_turn = now; t->frost_to = to; t->frost_n_ = t->frost_sum = 0; t->frost_wait = now + (to > 60 && t->frost_rise == now ? 900 : 2500);
}
static void frost_more(track_t *t, game_t *g, uint64_t now) {
  int may = game_hz(g) && hz_on(t) && !t->hz_cap && !game_both(g);
  if(t->frost_fast == 1 && !may && game_hz(g) && !t->hz_now && now - t->born < 30000) return;          /* from its start on, and how fast the output runs is not known yet */
  if(t->frost_fast == 1 && !may) { t->frost_fast = t->frost_good = 0; t->frost_look = now + 500; frost_to(t, 60, now); return; }
  if(!may || t->frost_fast == 2 || !frost_count(t->pid) || t->fps_n == t->frost_fps) return;
  t->frost_fps = t->fps_n;
  if(!t->frost_fast) {
    if(t->frost_look) return;
    t->frost_good = g->fps >= 58 && g->fps <= 63 ? t->frost_good + 1 : 0; if(t->frost_good < 3 || now - t->born < 10000) return;
    t->frost_fast = 1; t->frost_look = now + 500; t->frost_back = 6000; plat_log("%s: Frostbite, more than 60 are tried", t->tid); frost_to(t, 120, now); return;
  }
  if(now < t->frost_wait || g->fps < 20) return;
  t->frost_sum += g->fps; if(++t->frost_n_ < (t->frost_rise && now - t->frost_rise < 5000 ? 1 : 3)) return;          /* one step up that is too much is taken back at the first look */
  int mean = t->frost_sum / t->frost_n_, to = frost_hz(t); t->frost_n_ = t->frost_sum = 0;
  if(mean * 100 >= to * 97) {                    /* it keeps up */
    if(to >= FROST_LEAST && !g->frostok) { g->frostok = 1; config_save(); }
    if(to < 120 && now >= t->frost_up) { t->frost_rise = now; t->frost_had = to; frost_to(t, now - t->frost_lev < 30000 ? 120 : to + 10, now); }          /* soon after a level began: at 120 it shows what it can draw. Later in small steps: with 120 where it draws 90 all of it goes slower for two seconds, which was felt as a jolt */
    return;
  }
  if(mean < 55 && ++t->frost_load < 4) return;          /* loading: nothing moves, and it is over soon */
  t->frost_load = 0; int less = mean / 10 * 10; if(less >= to) less = to - 10; if(less < 60) less = 60;
  if(!g_loose) {                                 /* a steady one: 120 or 60 */
    t->frost_fast = 2; t->frost_look = now + 500; plat_log("%s: Frostbite, %d of %d: 60 again", t->tid, mean, to); frost_to(t, 60, now); return;
  }
  if(to == 60) return;
  if(t->frost_rise && now - t->frost_rise < 12000 && less <= t->frost_had) { if(t->frost_back < 120000) t->frost_back *= 2; } else t->frost_back = 6000;          /* no better than before: asked less often */
  t->frost_up = now + t->frost_back; frost_to(t, less, now);
}
static void own_setting(track_t *t, game_t *g, uint64_t now) {
  if(t->tid[0] != 'C' || g->engine != ENG_UNKNOWN) return;
  int want = full_rate(g);
  if(t->frost == 3) {
    if(now < t->frost_at) return;
    t->frost_at = now + (t->frost_look > 1 ? 500 : 100);
    if(!want) { frost_hold(t->pid, t->tid, 30, 1); t->frost = 9; t->changed = 0; if(!t->lifted) g->state = ST_OFF; return; }
    int r = frost_hold(t->pid, t->tid, frost_hz(t), 0); t->frost_part = r == 2; if(r) t->frost_n = 0; else if(++t->frost_n > 120) t->frost = 4;
    if(r == 1) frost_more(t, g, now);
    /* a new level, or just started: what there is now is looked for, so that it can go back to 30 at once, and in case something was made before */
    uint32_t c = frost_count(t->pid); if(c < t->frost_seen && now - t->frost_turn > 4000) { t->frost_look = now + 8000; t->frost_lev = now; }          /* it also counts from the beginning again when the rate is another */
    t->frost_seen = c;
    if(t->frost_look && now >= t->frost_look) { memcpy(frost_hint, g->fhint, sizeof(frost_hint)); int q = frost_scan(t->pid, t->tid, t->frost_look > 1); t->frost_look = q == 1 || q == 4; if(q >= 3) { frost_hold(t->pid, t->tid, frost_hz(t), 1); if(memcmp(g->fhint, frost_hint, sizeof(frost_hint))) { memcpy(g->fhint, frost_hint, sizeof(frost_hint)); config_save(); } } if(q == 2) t->frost_look = now + (now - t->born < 60000 ? 5000 : 20000); }
    return;
  }
  if(t->frost == 9) { if(want) { t->frost = 5; t->frost_at = 0; } return; }
  if(t->frost == 4 || !want) { if(t->own_limit == 2 && t->frost == 4 && t->frosty != 1 && t->sixty == 2 && t->forms < 2 && allowed(g)) t->forms = forms_look(t->pid, t->base, t->tid, t->forms); return; }      /* another engine: how does it do it? Only for the log */
  if(t->frost >= 5) {              /* running already */
    if(now < t->frost_at) return;
    int r = frost_scan(t->pid, t->tid, t->frost == 5); t->frost = 6; if(r == 1) return;
    if(r >= 3 && frost_hold(t->pid, t->tid, 60, 1)) { setting_on(t, g, now); t->frost_look = r == 4; return; }
    if(now - t->born < 60000) { t->frost = 5; t->frost_at = now + 1000; return; }            /* they are not made yet */
    t->frost = 4; plat_log("%s: Frostbite, no clocks found", t->tid); plat_say("%s: at 60 from its next start on", g->name); return;
  }
  if(!t->frosty) { if((t->lifted || t->bare) && now - t->born > 2000) { t->frosty = frost_is(t->pid, t->base, t->tid); if(t->frosty == 2) t->frost = 4; } return; }
  if(now < t->frost_at || now - t->born < (t->frosty == 1 ? 2500 : 45000) || (t->frosty == 3 && t->slow < 4 && t->own_limit != 2 && t->counting)) return;
  frost_t h; int r = frost_find(t->pid, t->base, t->tid, &h);
  if(r < 0) { t->frost = 4; return; }
  if(!r && t->frosty == 1 && now - t->born < 45000) { t->frost_at = now + 3000; return; }           /* they are not there yet */
  if(!r) { t->frost_at = now + 20000; if(++t->frost_n >= (t->frosty == 1 ? 8 : 2)) t->frost = 4; return; }
  if(memcmp(&h, &g->frost, sizeof(h))) { g->frost = h; config_save(); }
  frost_tell(t->pid, t->base, t->tid); t->frosty = 1; t->frost_n = 0; t->frost = 5; t->frost_at = 0;
}

/* That mode has steps of a fixed length. At 120 Hz they can go along with the pictures (sixty_pace), and then it need not stay at 60 */
static int paces(const track_t *t, const game_t *g) { return t->sixty_on && t->frost != 3 && hz_on(t) && game_hz(g) && g_loose && t->counting && !t->hz_cap && !game_both(g); }
/* An engine that has a 60 FPS mode and is told not to use it. Can be switched in the running game. Not together with pictures in between: they need 30 */
static void engine_mode(track_t *t, game_t *g, uint64_t now) {
  if(t->tid[0] != 'C' || g->engine != ENG_UNKNOWN || t->sixty == 2) return;
  int want = full_rate(g) && t->lifted;
  if(t->sixty == 3) {
    uint32_t n; int p = want && paces(t, g);
    if(!p && t->six_at) { t->six_at = 0; t->six_f = 0; if(t->sixty_on) sixty_pace(t->pid, t->tid, 0); }
    if(p && now - t->six_at >= 500 && !plat_read(t->pid, t->note + 16, &n, 4)) {
      float f = t->six_at && n - t->six_n < 400 ? (float)(n - t->six_n) * 1000 / (float)(now - t->six_at) : 0; t->six_n = n; t->six_at = now;
      if(f > 0) sixty_pace(t->pid, t->tid, t->six_f > 0 && f > t->six_f * .85f && f < t->six_f * 1.15f ? (f + t->six_f) / 2 : f);
      t->six_f = f;
    }
    if(now < t->sixty_at || (!want && !t->sixty_on)) return;
    t->sixty_at = now + 500; if(!sixty_set(t->pid, t->tid, want)) { if(++t->frost_n > 60) t->sixty = 2; return; }
    t->frost_n = 0; if(want != t->sixty_on) { t->sixty_on = want; t->changed = want ? now : 0; t->slow = 0; if(want) g->own_limit = 0; }
    return;
  }
  if(!want || !t->base) return;
  if(!t->sixty && g->sixty.vt && now - t->born < 60000) {          /* known: as soon as its object is there */
    int r = sixty_early(t->pid, t->base, t->tid, &g->sixty); if(!r) return;
    if(r == 1) { t->sixty = 3; engine_mode(t, g, now); return; }
    memset(&g->sixty, 0, sizeof(g->sixty)); config_save();
  }
  if(t->frosty != 2) return;
  about(t, A_ENGINE, "looks for a 60 FPS mode of its engine");
  t->sixty = sixty_look(t->pid, t->base, t->tid, t->sixty);
  if(t->sixty == 3) { sixty_t h; sixty_keep(&h); if(memcmp(&h, &g->sixty, sizeof(h))) { g->sixty = h; config_save(); } engine_mode(t, g, now); }
}

/* An engine whose own limit is a number with a name: that is set a little above what the TV takes, so that the TV leads and not the clock of the game. Can
 * be switched in the running game */
static void named_mode(track_t *t, game_t *g, uint64_t now) {
  if(t->tid[0] != 'C' || g->engine != ENG_UNKNOWN || t->named == 2 || t->sixty != 2 || !t->base) return;
  int low = low30(t, g), want = (full_rate(g) && t->lifted) || low; if(now < t->named_at) return;
  if(t->named == 3) {
    if(!want && !t->named_on) return;
    t->named_at = now + 500; if(!named_set(t->pid, t->tid, !want ? 0 : low ? 30 : t->hz_level == PACE_FULL && hz_on(t) ? 125 : 62.5f)) { if(++t->named_n > 60) t->named = 2; return; }
    t->named_n = 0; if(want != t->named_on) { t->named_on = want; t->changed = want ? now : 0; t->slow = 0; if(want) { g->own_limit = 0; if(t->loose) tighten(t); } }
    return;
  }
  if(!want) return;
  about(t, A_ENGINE, "looks for the names of its engine's settings");
  t->named = named_look(t->pid, t->base, t->tid, t->named); if(t->named == 4) t->named_at = now + 1000;
}

/* Pictures in between are only for games that cannot do 60 by themselves. Those that do have them switched off for good, those that do not hold it get
 * them, and an engine whose own limit was lifted goes back to 30 then: they are made between 30 of its own. Counted in seconds of play, not of loading. */
#ifndef NAT_GOOD
#define NAT_GOOD 120
#define NAT_BAD 60
#define NAT_ENGINE 25
#define NAT_QUIET 30000
#endif
static void native(track_t *t, game_t *g, uint64_t now) {
  if(!g->fg || game_both(g) || !allowed(g) || now < t->nat_at) return;
  t->nat_at = now + 1000;
  int own = own_60(t), able = can30(t), ours = t->fg_go || t->f5.go, f = g->fps;
  if(own && !t->nat_own) { t->nat_own = now; t->nat_good = t->nat_bad = 0; }
  if(!own) t->nat_own = 0;
  if(now - t->born < NAT_QUIET || (own && now - t->nat_own < NAT_QUIET / 3)) return;
  if(f >= (able ? 56 : 50) && f <= (hz_on(t) ? 130 : 75) && !ours) { t->nat_good++; if(t->nat_bad) t->nat_bad--; }
  else if(f >= 10 && f < (able ? 56 : 45) && !(able && f <= 36 && !own)) { t->nat_bad++; t->nat_good = t->nat_good > 4 ? t->nat_good - 4 : 0; }
  if(!g->nat && t->nat_good >= NAT_GOOD) { g->nat = 1; t->nat_bad = 0; config_save(); plat_log("%s: runs at 60 by itself, pictures in between are not needed and off", t->tid); }
  else if((g->nat == 1 && t->nat_bad >= NAT_BAD) || (!g->nat && (own || able) && t->nat_bad >= NAT_ENGINE)) { g->nat = 2; t->nat_bad = 0; config_save(); plat_log("%s: does not hold 60 by itself (%d), pictures in between are used", t->tid, f); }
}

static int soon_there(const track_t *t, const game_t *g, uint64_t now) { return g && g->frost.vt && t->base && t->tid[0] == 'C' && !t->frost && now - t->born < 60000; }
static void early_setting(track_t *t, game_t *g, uint64_t now) {
  int r = soon_there(t, g, now) ? frost_early(t->pid, t->base, &g->frost) : 0; if(!r) return;
  t->frosty = 1; t->frost_at = 0;
  if(!full_rate(g)) { t->frost = 9; return; }
  if(t->old) { t->frost = 5; return; }                 /* it was running before this program: what it made then has to be found first */
  if((g->frostok || g_hz_tv == 1) && game_hz(g) && g_hz_tv != 2 && !game_both(g)) {          /* the output has been at 120 Hz before: its clocks are made for that at once */
    t->frost_fast = 1; t->frost_to = 120; t->frost_back = 6000; t->frost_wait = now + 12000; }
  r = frost_hold(t->pid, t->tid, frost_hz(t), 0); if(!r) { memset(&g->frost, 0, sizeof(g->frost)); t->frosty = 0; config_save(); return; }          /* an update of the game: looked for again */
  t->frost_part = r == 2; setting_on(t, g, now); plat_log("%s: Frostbite, its settings were there %d ms after it was seen, %d from the start", t->tid, (int)(now - t->born), frost_hz(t));
}

/* What needs no knowledge of the engine, see tempo.c. The speed of a PS4 game that runs at 60 is checked without being asked for: that only reads its own data and
 * what that points to. Anything is changed only if its owner wants the trials, and in a PS5 game nothing is even read before. */
static tempo_in tempo_of(const track_t *t, const game_t *g, uint64_t now) {
  int ps4 = t->tid[0] == 'C', known = ps4 && g->engine == ENG_UNKNOWN;
  tempo_in in = {t->pid, t->tid, t->base, now, g->fps, t->rounds, t->lifted, 0, g->engine == ENG_UNREAL, ps4, g->tempo && full_rate(g) && (ps4 || g->engine != ENG_UNREAL) && !own_60(t), 0};
  int free_ = !t->fg_go && !t->f5.go && !low30(t, g) && now - t->born > 45000;
  in.stuck = free_ && t->lifted && t->own_limit == 2 && t->capped >= 4 && (!known || (t->frost == 4 && t->frosty != 1 && (t->sixty == 2 ? t->forms == 2 : t->frosty == 3)));
  in.guard = free_ && (ps4 || g->tempo) && !g->ran && !own_60(t) && (t->nrate || t->loose) && (ck_pid != t->pid || !ck.speed);
  return in;
}
static int step_wanted(track_t *t, game_t *g) { tempo_in in = tempo_of(t, g, plat_ms()); return tempo_fix(&pc, &in, g->tempo_st); }
static void any_engine(track_t *t, game_t *g, uint64_t now) {
  if(g->engine == ENG_UNITY || (g->engine == ENG_UNREAL && t->tid[0] != 'C') || !t->base || (pc.pid && pc.pid != t->pid)) return;
  if(g->tempo_st == PS_TRY && plat_held(t->pid) < 0) return;          /* it ends while something is being tried: no more to be learned from it, and that is noted once it is gone */
  tempo_in in = tempo_of(t, g, now); if(pc.pid != t->pid) pc_fed = 0;
  tempo_step(&pc, &in, &g->keep, &g->tempo_st);
  if(pc.save) { pc.save = 0; config_save(); if(g->tempo_st == PS_HELD) { g->own_limit = 0; t->slow = t->capped = 0; } }
  int fast = pc.fixing == 2 && t->lifted && !g->ran;
  if(ck_pid == t->pid) { if(pc_fed != pc.round || (pc_fed && !pc.speed)) { pc_fed = pc.speed ? pc.round : 0; ck.speed = pc.speed; ck.round++; } }        /* right_speed does the rest */
  else if(pc.speed > 115 && pc.round >= 2 && !tempo_fix(&pc, &in, g->tempo_st)) fast = 1;
  if(fast && !g->slow) { g->slow = 1; config_save(); plat_log("%s: goes too fast and cannot be helped: has its limit back", t->tid); }
}

static void picture(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 0);
  if(!g || !t->rate_done) return;
  if(g->engine != ENG_UNREAL && t->tid[0] == 'C') g->gfx_can = 0;
  /* PS5 games of this engine: the limit goes, and that is all, not even their pictures are counted. Looking for its settings goes through
   * nearly all of the memory of a game while it starts, and three consoles went off, all with such games (0.40 and 0.41). In the one log
   * there is, the limit had been gone for 3 seconds and all was well; what came next was that, and then asking the video output for its count */
  if(g->engine == ENG_UNREAL && t->tid[0] != 'C') { g->gfx_can = 0; g->gfx_state = 0; g->nofps = 1; return; }
  if(t->bare) {                 /* measured first, and only touched if it really shows 30 */
    int on = allowed(g) && !ab(t);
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
  if(g->engine == ENG_UNKNOWN) {         /* a normal PS4 or a Pro, or how big the TV is: asked for at the start */
    uint32_t n = 0; int want = g->res && g->res < 100, only_fg = !want && fg_on(g) && g->base == 1;
    g->gfx_can |= GFX_RES;
    if(!only_fg && want != (t->base_mode == 1)) g->res_state = 4;
    else if(!want) g->res_state = 0;
    else if(!plat_read(t->pid, t->note + 24, &n, 4) && n) { if(g->res_state != 2) plat_log("%s: asked %u times what it runs on", t->tid, n); g->res_state = 2; }
    else g->res_state = now - t->born > 30000 ? 3 : 1;
  }
  read_count(t, g, now);
  g->nofps = !g->fps && !t->counting && t->fs != 1 && !t->f5.rec && t->find_done && now - t->born > 25000 && (t->no_fs || t->fs == -1 || !t->cave_ok || !t->note || !t->pad_at);
  if(t->find_done && !t->counting && !t->fs && now - t->born > 8000) use_status(t);
  ask_status(t, now); ask_beat(t, g, now);
  if(g->engine == ENG_UNREAL) {
    int want = g->gfx | (t->lifted ? UE_LIMIT | (low30(t, g) ? UE_30 : t->hz_level == PACE_FULL ? UE_120 : 0) : 0) | (g->res && !g_hot ? g->res << RES_SHIFT : 0);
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
  if(t->tid[0] == 'C') between(t, g, now);
  /* only PS4 games: this and the next look through a lot of memory, and a PS5 game may be an Unreal one that was not recognized */
  if(t->tid[0] == 'C' && g->engine == ENG_UNKNOWN && allowed(g) && now - t->born > 20000) {        /* does it still go at its own speed? Also where its pictures cannot be counted */
    if(ck_pid != t->pid && !ck_pid) { clock_reset(&ck); ck_pid = t->pid; }
    if(ck_pid == t->pid) clock_step(&ck, t->pid, t->tid, t->base, now, g->fps);
  }
  any_engine(t, g, now); if(ck_pid == t->pid) right_speed(t, g);
  if(pc.pid != t->pid || !tempo_busy(&pc)) own_limit(t, g, now);
  own_setting(t, g, now); engine_mode(t, g, now); named_mode(t, g, now); native(t, g, now);
  engine_step(t); next_call(t); loading(t, now);
#ifdef LAB
  if(g->engine == ENG_UNKNOWN) size_names(t, now);
#endif
}

/* PS5 games ask how big the picture on the TV is, and some draw no more than
 * that. The system's answer, with 1920 x 1080 (or 1280 x 720) in place of anything bigger. */
static uint64_t small_tv(track_t *t, int lines) {
  static const uint8_t in[] = {0xff, 0x05, 0, 0, 0, 0, 0x56}; uint8_t out[] = {0xff, 0xd0, 0x5e, 0x85, 0xc0, 0x75, 0x23, 0x81, 0x3e, 0x80, 0x07, 0, 0, 0x76, 0x1b,
    0xc7, 0x06, 0x80, 0x07, 0, 0, 0xc7, 0x46, 0x04, 0x38, 0x04, 0, 0, 0xc7, 0x46, 0x08, 0x80, 0x07, 0, 0, 0xc7, 0x46, 0x0c, 0x38, 0x04, 0, 0, 0xc3};
  if(lines == 720) { static const uint8_t w[] = {9, 17, 31}, h[] = {24, 38}; for(int i = 0; i < 3; i++) { out[w[i]] = 0; out[w[i] + 1] = 5; } for(int i = 0; i < 2; i++) { out[h[i]] = 0xd0; out[h[i] + 1] = 2; } }
  uint8_t c[64], old[512]; uint64_t at = t->cave + CAVE_LEN - 1536; int64_t far = (int64_t)(t->note + 24) - (int64_t)(at + 6); int32_t d = (int32_t)far;
  if(far != d || plat_read(t->pid, at, old, sizeof(old))) return 0;
  for(size_t i = 1; i < sizeof(old); i++) if(old[i] != old[0] || (old[0] && old[0] != 0xcc)) return 0;
  memset(c, 0xcc, sizeof(c)); memcpy(c, in, sizeof(in)); memcpy(c + 2, &d, 4); memcpy(mov_rax(c + sizeof(in), t->fn_neo), out, sizeof(out));
  _Static_assert(sizeof(in) + 10 + sizeof(out) <= sizeof(c), "size");
  return !plat_write_code(t->pid, at, c, sizeof(c)) && !plat_read(t->pid, at, old, sizeof(c)) && !memcmp(c, old, sizeof(c)) ? at : 0;
}

static void lift(track_t *t, game_t *g, int on, uint64_t now) {
  t->rate_done = 1; t->bare = t->hunt = 0;
  about(t, A_LIFT, "code of ours at the end of its code, and its request for a frame rate goes there");
  /* without room for code, a function that does nothing and returns 0. While
   * it is off the game only leaves word of what it asks for, so that it can be
   * turned on later without starting it again */
  uint64_t to = place_cave(t) ? rate_to(t, on) : on ? plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode") : t->fn_rate;
  int n = to ? point_rate(t, to) : 0;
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

/* gpu/hz.c goes into the game, with all it needs, or nothing does. */
static int hz_free(track_t *t, uint64_t at) {           /* room nobody uses, or what an earlier copy of this program left there */
  static uint8_t b[HZ_CODE]; size_t i = 1;
  if(plat_read(t->pid, at, b, sizeof(b))) return 0;
  while(i < sizeof(b) && b[i] == b[0]) i++;
  return (i == sizeof(b) && (!b[0] || b[0] == 0xcc)) || !memcmp(b + sizeof(b) - 8, "v0idfpHZ", 8);
}
static int hz_place(track_t *t, const game_t *g) {
  static uint8_t c[HZ_CODE], back[512]; uint8_t z[sizeof(hz_t) + 32]; hz_t r, q; const char *why = NULL;
  int more = fg_on(g) || (t->tid[0] == 'C' && g->gfx & GFX_SHARP);           /* these have the first place in code, and they listen to how pictures are named */
  uint64_t rec = t->note - HZ_GAP - sizeof(hz_t), far = t->cave + CAVE_LEN - 2560 - ROOM_STUB - 512 - HZ_CODE, at = !more && hz_free(t, t->cave + CAVE_LEN - 2560) ? t->cave + CAVE_LEN - 2560 : hz_free(t, far) ? far : 0;
  _Static_assert(sizeof(gpu_hz) <= HZ_CODE - 8 && HZ_CODE % 512 == 0, "size");
  if(!t->note) return 0;
  if(!at) why = "no room at the end of its code";
  else if(plat_read(t->pid, rec - 32, z, sizeof(z))) why = "its data cannot be read";
  for(size_t i = 0; !why && i < sizeof(z); i++) if(z[i]) why = "no room at the end of its data";
  if(!why) {
    static const char *const sym[] = {"sceVideoOutConfigureOutput", "sceVideoOutGetVblankStatus", "sceVideoOutIsOutputSupported", "sceVideoOutSetFlipRate", "sceVideoOutOpen", "sceVideoOutGetResolutionStatus", "sceVideoOutGetOutputStatus", "sceVideoOutRegisterBuffers", "sceVideoOutRegisterBuffers2"};
    memset(&r, 0, sizeof(r)); r.want = 1; r.at_open = r.at_conf = r.own = r.at_reg = HZ_UNSET; r.as = t->hz_as;
    memset(c, 0xcc, sizeof(c)); memcpy(c, gpu_hz, sizeof(gpu_hz)); memcpy(c + sizeof(c) - 8, "v0idfpHZ", 8);
    for(int k = 0; k < 10; k++) {
      uint64_t mark = 0x1122334455667700ull + (uint64_t)k, to = k ? plat_symbol(t->pid, VO_LIB, sym[k - 1]) : rec;
      if(!to && (k == 1 || k == 3)) why = "the system lacks a function";
      for(size_t i = 0; i + 8 <= sizeof(gpu_hz); i++) if(!memcmp(gpu_hz + i, &mark, 8)) memcpy(c + i, &to, 8);
    }
  }
  if(!why && (plat_write_data(t->pid, rec, &r, sizeof(r)) || plat_read(t->pid, rec, &q, sizeof(q)) || memcmp(&r, &q, sizeof(r)))) why = "its data cannot be written";
  for(size_t i = 0; !why && i < sizeof(c); i += 512) if(plat_write_code(t->pid, at + i, c + i, 512) || plat_read(t->pid, at + i, back, 512) || memcmp(c + i, back, 512)) why = "its code cannot be written";
  if(why) { plat_log("%s: 120 Hz only as it opens its output: %s", t->tid, why); return 0; }
  t->hz_rec = rec; t->hz_code = at;
  /* ps5-force-120hz takes sceVideoOutOpen and sceVideoOutRegisterBuffers itself, but only where the system's own function still stands, and where it finds
   * none it stops the game and looks through all of its memory. So these two are left to it. Neither calls the other: both know the system's functions */
  int with = g_other_hz && t->tid[0] == 'P', o = with ? 0 : point(t, t->open_at, t->nopen, at + HZ_OPEN), s = point(t, t->conf_at, t->nconf, at + HZ_CONF), n[2] = {0, 0};
  if(!more) for(int k = 0; k < 2; k++) n[k] = with && !k ? 0 : point(t, t->name_at[k], t->nname[k], at + (k ? HZ_REG2 : HZ_REG));
  if(t->rate_done && t->nrate) point_rate(t, rate_to(t, t->lifted));
  plat_log("%s: 120 Hz: its output is opened through us in %d places, set up in %d, its pictures are named in %d and %d", t->tid, o, s, n[0], n[1]);
  return 1;
}
static void hz_out(track_t *t) {
  static const uint8_t none[sizeof(hz_t)];
  for(int i = 0; i < t->nopen && t->hz_done; i++) { uint64_t v; if(!plat_read(t->pid, t->open_at[i], &v, 8) && ((t->hz_code && v == t->hz_code + HZ_OPEN) || (t->cave && v == t->cave + OPEN))) point(t, &t->open_at[i], 1, t->fn_open); }      /* only what is ours */
  if(!t->hz_rec) return;
  point(t, t->conf_at, t->nconf, t->fn_conf); for(int k = 0; k < 2; k++) for(int i = 0; i < t->nname[k]; i++) { uint64_t v; if(!plat_read(t->pid, t->name_at[k][i], &v, 8) && v == t->hz_code + (k ? HZ_REG2 : HZ_REG)) point(t, &t->name_at[k][i], 1, t->name_fn[k]); }
  if(t->nrate) point_rate(t, t->fn_rate);
  plat_write_data(t->pid, t->hz_rec, none, sizeof(none)); t->hz_rec = 0;
}

/* With 120 measured, and only then: how many pictures the game gets, and what its engine has to know about it. src/hz.c decides */
#define WARM 90                          /* degrees: twice the pictures are not worth more heat than this */
static void unity_limits(track_t *t, const game_t *g) {
  static const char SYNC[] = "UnityEngine.QualitySettings::set_vSyncCount", RATE[] = "UnityEngine.Application::set_targetFrameRate";
  int to = !t->lifted ? 0 : low30(t, g) ? 30 : t->hz_level == PACE_FULL ? 120 : t->lim_set ? 60 : 0;
  if(to == t->lim_set || t->ncall || (to && (un_pid != t->pid || un.state != UN_ON))) return;
  if(!t->lim_got && !(ask_engine4(t, GET_SYNC, 0, 0, 0, 0) && ask_engine4(t, GET_RATE, 0, 0, 0, 0))) t->ncall = 0;
  if(to) { ask_engine(t, RATE, (uint32_t)to, 0); ask_engine(t, SYNC, to != 30, 0); }          /* with the TV it does not look at its rate */
  else if(t->lim_got) { ask_engine(t, RATE, (uint32_t)t->lim_t, 0); ask_engine(t, SYNC, (uint32_t)t->lim_v, 0); }
  t->lim_set = to;
}
/* One that can stand still for ever above 30: no 120 Hz, and no more than 60 where it has them already, unless what keeps it from that is at work */
static int hz_not(const track_t *t, const game_t *g) { return known_freeze(t->tid) && !(g->guard && t->ordered == 1); }
static void hz_pace(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 0); uint32_t word[4] = {0};
  if(!g || !t->rate_done) return;
  int wants = game_hz(g), on = hz_on(t), free_ = t->lifted || (t->bare && allowed(g)), blind = !t->hz_now && t->hz_res == 3 && g->engine == ENG_UNKNOWN;
  if(t->hz_rec) { uint32_t w; if(!plat_read(t->pid, t->hz_rec, &w, 4) && w != (uint32_t)wants) { w = (uint32_t)wants; plat_write_data(t->pid, t->hz_rec, &w, 4); if(wants && t->hz_res == 2 && t->hz_why == HZ_UNKNOWN) { t->hz_res = 1; t->hz_asked = t->hz_again = 0; t->hz_live = 1; t->hz_since = now; } } }          /* nobody had answered: once more */
  if(on && t->hz_level == PACE_FULL && g_temp >= WARM && !t->hz_cap) { t->hz_cap = HZ_TOO_HOT; plat_log("%s: %d degrees, back to 60", t->tid, g_temp); }
  /* accepted, but how fast it runs cannot be asked, and it shows 30 when it gets every second refresh: then it runs at 60 */
  if(blind && t->capped >= 4 && t->hz_level == PACE_HALF) { t->hz_now = 60; blind = 0; plat_log("%s: the video output seems to run at 60 Hz", t->tid); }
  int both = game_both(g), fixed = own_60(t) && !paces(t, g) && !both && t->frost_fast != 1;
  int hold = t->hz_cap || fixed || hz_not(t, g) || !free_ || (t->hz_done && !wants), fps = t->fps_n != t->pace_n ? g->fps : 0; t->pace_n = t->fps_n;
  if(!t->counting && t->fs != 1 && !t->f5.rec && now - t->pace_at >= 2000) { t->pace_at = now; fps = g->fps; }
  /* an engine that nobody knows may take one step for each picture: at 60 until it is known what the output does */
  if(t->paced != 1 + g_loose) { if(t->paced) memset(&t->pace, 0, sizeof(t->pace)); t->paced = 1 + g_loose; }          /* its owner has chosen the other one: from the beginning, at once */
  int level = blind ? PACE_HALF : pace_step(&t->pace, on, hold, (g_loose || both) && fps >= 20 ? 120 : fps, now);          /* its owner wants all it can draw, steady or not */
  if(level != t->hz_level || t->hz_todo) {
    static const char *const say_[] = {"as at 60 Hz", "every second refresh, a steady 60", "every refresh, up to 120"};
    if(level != t->hz_level) { plat_log("%s: %s", t->tid, say_[level]); t->hz_level = level; t->hz_todo = 1; t->slow = 0; }
    if(t->hz_as == rate_as(t, free_)) t->hz_todo = 0;
    else {
      int32_t as = rate_as(t, free_); if(t->hz_rec) plat_write_data(t->pid, t->hz_rec + offsetof(hz_t, as), &as, 4);
      t->hz_as = AS_OPEN;                /* the game may have heard it by now, or not: whatever comes next is to be said, also what was said before */
      if(t->find_done && t->tick_at && !t->ask_rate && !t->ticking) {
        if(t->note) plat_read(t->pid, t->note, word, 16);
        if((free_ || word[2]) && can_force(t)) t->ask_rate = rate_real(as, word[1]) + 1;
        t->hz_as = as; t->hz_todo = 0;
      }
    }
  }
  /* with its limit it wants 30, and every fourth refresh of 120 is more than the system knows; pictures in between are for 60 as well. So the output itself goes
   * back to 60 then. Not for 60 pictures: these are every second refresh, and 120 are there again at once */
  uint32_t h; if(on && !wants && t->hz_done && !t->hz_back && (!free_ || fg_on(g)) && !t->ncall && !t->ask_rate && !t->ticking && t->find_done && handle_of(t, &h)) { t->hz_back = 1; ask_video(t, HZ_BACK, h); }
  /* accepted as it opened its output, and the screen stays at 60: seen where the one before had just changed it. Back to 60 and 120 once more, in the running
   * game, has helped then. Once for each start */
  if(wants && t->hz_kick == 1 && !on && t->hz_res == 3 && !t->hz_back && !t->ncall && !t->ask_rate && !t->ticking && t->find_done && handle_of(t, &h)) {
    t->hz_kick = 2; t->hz_back = 1; plat_log("%s: 120 Hz are asked for once more", t->tid); ask_video(t, HZ_BACK, h);
  }
  if(wants && t->hz_back == 1 && !t->hz_res) { t->hz_back = 0; t->hz_res = 1; t->hz_asked = t->hz_again = 0; t->hz_live = 1; t->hz_since = now; }
  if(g->engine == ENG_UNITY) unity_limits(t, g);
  flip_soon(t, now);
  g->hz_out = t->hz_now; g->hz_level = level; g->hz_raw = t->hz_raw;
  g->hz_why = !wants || !t->hz_done ? HZ_FINE : t->may_late && (t->hz_res == 2 ? t->hz_why == HZ_NO_MODE || t->hz_why == HZ_REFUSED : t->hz_now && !on) ? HZ_LATE : t->hz_res == 2 ? t->hz_why : t->hz_res == 1 || (!t->hz_now && t->hz_beats >= 0 && now - t->hz_since < 60000) ? HZ_WAITS : !t->hz_now ? HZ_UNKNOWN : !on ? HZ_NOT_GIVEN
    : !free_ ? HZ_LIMIT : hz_not(t, g) ? HZ_LEFT_OUT : level == PACE_FULL ? HZ_FINE : t->hz_cap ? t->hz_cap : fixed ? HZ_ENGINE : t->pace.falls ? HZ_TOO_SLOW : HZ_WAITS;
}

static void order_step(track_t *t, game_t *g);
static void early_setting(track_t *t, game_t *g, uint64_t now); static int soon_there(const track_t *t, const game_t *g, uint64_t now);
/* The permission alone changes nothing in the game, and later on it is of no use: so each one gets it at its start, also where 60 are chosen or its own
 * switch is off, and 120 can be switched on while it runs. Not where it is known that there are none. Not one that is left alone. What keeps one from freezing is not asked for: it cannot be there this early */
static int may_120(const game_t *g) { return (game_hz(g) || g_hz_tv != 2) && !left_alone(g) && !g->stuck; }
#define MAY_SOON 3000                    /* later than that its output may have been opened before the permission was there, and a "no" says nothing */
#define MAY_LATE 10000                   /* and so late it is of no use any more */
/* most others come after us: looked at again in the first minute */
static void still_ours(track_t *t, uint64_t now) {
  if(!t->rate_done || !t->lifted || !t->nrate || now < t->took_at || now - t->born > 90000) return;
  t->took_at = now + 2000; uint64_t v; int k = 0, before = t->took; uint64_t to = 0;
  for(int i = 0; i < t->nrate; i++) if(!plat_read(t->pid, t->rate_at[i], &v, 8)) { if(!familiar(t, v)) k++; }
  if(!k) return;
  to = t->cave ? rate_to(t, 1) : plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode");
  if(to && point_rate(t, to) && t->took != before && can_force(t)) t->ask_rate = rate_real(rate_as(t, 1), 0) + 1;
}
#define HOLD5 1500                       /* ms, whatever happens */
static void let_go(track_t *t, int all) {
  if(!t->hold5) return;
  uint64_t ms = plat_ms() - t->hold5; int there = fg5_listens(&t->f5);
  if(!all && !there && ms < HOLD5 && !t->no_ue && t->eng != ENG_UNREAL && plat_alive(t->pid) && t->f5.step < FG5_END) return;
  plat_freeze(t->pid, 0); t->hold5 = 0; plat_log("%s: it was held for %d ms as it started, so that its pictures are listened to from the beginning%s", t->tid, (int)ms, there ? "" : ": in vain");
}
static void step(track_t *t, uint64_t now) {
  game_t *g = game_get(t->tid, 1);
  if(g && !g->slow && known_freeze(t->tid)) g->slow = 2;          /* also where its owner has turned it on by hand: without what keeps it from freezing its limit stays. Seen on a console: sent while the game was open there was no room for that, the limit went all the same, and a minute later it stood still */
  if(g && left_alone(g) && !t->rate_done) { g->running = 1; t->old = 1; g->state = ST_OFF; t->next = now + 200; return; }
  if(g) { early_setting(t, g, now); if(t->frost == 3 && now - t->born < 90000 && full_rate(g)) t->frost_part = frost_hold(t->pid, t->tid, frost_hz(t), 0) == 2;
    if(t->frost == 3 && t->base && full_rate(g) && t->figs < 12 && now - t->born > 2500 && now >= t->figs_at) { int r = frost_figures(t->pid, t->base, t->tid, frost_hz(t)); frost_ticks(t->pid, t->base, t->tid); t->figs++; t->figs_at = now + (!r ? 3000 : t->figs < 4 ? 8000 : 30000); }          /* some are only there once a level is */
  }
  if(!g || now < t->next) return;
  g->running = 1;
  if(!t->hz_from && t->hz_now >= 90) t->hz_from = now;
  if(!g->hzok && game_hz(g) && t->hz_now >= 90 && now - t->hz_from > 60000) { g->hzok = 1; g->hzbad = 0; config_save(); }
  if(g->bad == 1 && t->changed && now - t->changed > CRASH_MS) { g->bad = 0; config_save(); }     /* it was fine after all */
  if(t->changed && now - t->changed > 60000 && g->fps >= 40) g->proved = 1;
  int late = now - t->born > FIND_MS, on = allowed(g) && !ab(t);
  if(t->ticking) after_force(t, g);
  if(t->ask_rate && free_now(t)) { if(!force(t, (uint32_t)t->ask_rate - 1)) g->live = 2; t->ask_rate = 0; }
  if(t->rate_done && t->nrate && t->lifted != on && (g->state != ST_FAIL || now >= t->retry)) {
    if(t->nowcall == 2 && t->sharp == SH_NEO) t->sharp = SH_LISTEN;      /* ask that again */
    end(t);        /* moved again before the game got to it */
    turn(t, g, on, now);
  }
  still_ours(t, now); order_step(t, g);
  if(t->hunt && now >= t->again && !t->ticking) {          /* a few more looks, for modules loaded with the first level */
    if(g->fps > 40 || ++t->hunts > 3) t->hunt = 0;
    else if(find_slots(t, g, 1)) { plat_log("%s: asks for a frame rate after all", t->tid); t->old = 1; lift(t, g, on, now); }
    else t->again = now + 30000ull * (uint64_t)(t->hunts + 1);
  }
  int want_hz = game_hz(g) && on && !t->hz_done;
  if(want_hz && hz_not(t, g) && t->ordered >= 0 && !t->guard_no) want_hz = 0;          /* not yet: what keeps it from freezing comes in a moment */
  if(game_hz(g) && game_on(g) && !t->hz_done && known_freeze(t->tid) && (t->ordered < 0 || t->guard_no || g->stuck)) { g->hz_state = t->hz_res = 2; t->hz_why = HZ_LEFT_OUT; t->hz_done = 1; want_hz = 0; plat_log("%s: 120 Hz are not for it: nothing keeps it from freezing", t->tid); }
  /* first of all: once it has opened its output, or asked whether it may, it is too late, and some do that before their import table is found */
  if(!t->may_asked && may_120(g)) { t->may_asked = 1; t->may_late = t->old || now - t->born >= MAY_SOON; if(!t->old && now - t->born < MAY_LATE) t->may_ok = plat_allow_120(t->pid, t->tid) && !t->may_late; if(t->may_ok && game_hz(g)) t->hz_from = now; }
  if(want_hz && t->seen) g_other_hz = plat_other_hz() & 3;          /* it may have been loaded a moment ago */
  if(t->hz_done) { ask_hz(t, now); g->hz_state = game_hz(g) ? t->hz_res : t->hz_res == 1 || t->hz_res == 3 ? 4 : 0; }
  if(t->base && t->rate_done && !t->room_seen && g->room.kind == ROOM_FIXED) { make_room(t, g, now); if(!t->room_seen && between_ok(g) && (g->room.st == ROOM_TRY || g->room.st == ROOM_WORKS)) { t->next = now + 10; return; } }          /* its code was not there yet */
  if(t->rate_done && !want_hz) { t->next = now + (t->ticking || t->ask_rate ? 10 : 100); return; }
  if(!t->base) about(t, A_LIBS, "the system's list of its libraries is read");
  if(!t->base) t->base = plat_module(t->pid, "eboot.bin");
  if(t->base) make_room(t, g, now);
  if(t->base && !t->patched) {
    t->patched = 1; g->patch = PT_NONE;
    if(!t->old && on) { game_meta(g); g->patch = patch_game(t->pid, t->base, t->tid, g->ver, g->patch_ver, sizeof(g->patch_ver)); if(g->patch == PT_ON) t->changed = now; }
  }
  if(t->base && !t->fn_rate) {
    t->fn_rate = plat_symbol(t->pid, VO_LIB, "sceVideoOutSetFlipRate");
    t->fn_open = plat_symbol(t->pid, VO_LIB, "sceVideoOutOpen");
    t->fn_conf = plat_symbol(t->pid, VO_LIB, "sceVideoOutConfigureOutput");
    t->name_fn[0] = plat_symbol(t->pid, VO_LIB, "sceVideoOutRegisterBuffers"); t->name_fn[1] = plat_symbol(t->pid, VO_LIB, "sceVideoOutRegisterBuffers2");
    t->fn_neo = t->tid[0] == 'C' ? plat_symbol(t->pid, "libkernel.sprx", "sceKernelIsNeoMode") : plat_symbol(t->pid, VO_LIB, "sceVideoOutGetResolutionStatus");
  }
  if(!t->rate_done && t->base && t->fn_rate && (!t->seen || t->deep)) {
    /* it asks which PS4 it runs on right at the start: hold it for a moment */
    int early = !t->old && !t->deep && !t->sharp && on && t->tid[0] == 'C' && (fg_on(g) || ((g->gfx & GFX_SHARP) && g->engine != ENG_UNREAL));       /* names its pictures right at the start as well */
    int hold = early || (!t->old && !t->deep && t->fn_neo && g->met && g->res && g->res < 100 && g->engine == ENG_UNKNOWN);
    uint64_t held = plat_ms();
    int small = between_ok(g) && (on || g->slow) && g->base == 1 && (early || (t->tid[0] == 'P' && !t->old && !t->deep && t->fn_neo));       /* met with pictures too big, or too much memory, for pictures in between: any engine */
    int less = between_ok(g) && (on || g->slow) && !t->old && !t->room_seen && g->room.kind == ROOM_ASKS && (g->room.st == ROOM_TRY || g->room.st == ROOM_WORKS);
    hold |= small | less;
    about(t, A_LOOK, "its import table is looked for"); if(hold) about(t, A_HOLD, "it is held for a moment, so that code of ours is there before it begins");
    if(hold) plat_freeze(t->pid, 1);
    /* a PS5 game that is to have pictures in between: it names its own half a second after its start, and once it has, nobody can listen any more until the next
     * start. So it stands still until the code for that is there, see let_go */
    if(t->tid[0] == 'P' && fg_on(g) && !t->old && !t->deep && !t->hold5 && now - t->born < 2000 && g->engine != ENG_UNREAL && g->fgs != 3) { t->hold5 = plat_ms(); plat_freeze(t->pid, 1); }
    int f = find_slots(t, g, t->deep); t->seen |= f;
    if(early && f && place_cave(t)) sharp_listen(t);
    if(hold && (small || (g->met && g->res && g->res < 100 && t->eng != ENG_UNITY && t->eng != ENG_UNREAL)) && t->nneo && place_cave(t) && t->base_mode == -1) {
      uint64_t to = t->tid[0] == 'C' ? t->cave + BASE : small_tv(t, g->res == RES_720 && !fg_on(g) ? 720 : 1080);
      t->base_mode = to && point(t, t->neo_at, t->nneo, to) > 0; if(t->base_mode) t->changed = now;
      plat_log("%s: %s", t->tid, !t->base_mode ? "could not be told of a smaller machine" : t->tid[0] == 'C' ? "is told that this is a normal PS4" : "is told that the TV has 1080 lines");
    }
    if(less && f && place_cave(t)) make_room(t, g, now);
    if(hold) plat_freeze(t->pid, 0);
    if(early && f) plat_log("%s: held for %d ms, %d ms after it was seen", t->tid, (int)(plat_ms() - held), (int)(held - t->born));
  }
  if(!t->seen) {
    if(!late) { if(!t->rate_done) g->state = ST_WAIT; t->next = now + 20; return; }
    if(!t->rate_done) no_rate(t, g, now);
    if(want_hz) { g->hz_state = t->hz_res = 2; t->hz_why = HZ_NO_ROOM; }
    t->hz_done = 1;
    return;
  }
  if(want_hz) {
    int c = place_cave(t), ok = c == 2 && hz_place(t, g); uint32_t app[24];
    if(plat_app_words(t->pid, app, 24)) { char m[240]; int k = 0; for(int i = 0; i < 24; i++) k += snprintf(m + k, sizeof(m) - (size_t)k, " %x", app[i]); plat_log("%s: its file %s, %s. The system knows about it:%s", t->tid, g->hz_may == 1 ? "says that it may have 120 Hz" : g->hz_may ? "does not say that it may have 120 Hz" : "says nothing about 120 Hz", g_other_hz == 1 ? "ps5-force-120hz is running" : "ps5-force-120hz is not running", m); }       /* what it may do is among these */
    int with = g_other_hz && t->tid[0] == 'P';
    t->hz_live = t->old || t->rate_done || !(t->nopen | t->nconf);           /* it has its output already, or is not seen opening it: asked for in the running game */
    if(c == 2 && !ok) { ok = t->nopen && !with && point(t, t->open_at, t->nopen, t->cave + OPEN); if(!ok || !t->note) t->hz_live = 1; ok |= t->note && (with || !t->nopen); }
    if(c == 2 && (with || !t->nopen)) plat_log("%s: %s", t->tid, with ? "ps5-force-120hz or the like asks as it opens its output, we where it sets it up" : "another program stands where it opens its output");
    t->hz_why = ok ? 0 : HZ_NO_ROOM;
    g->hz_state = t->hz_res = ok ? 1 : 2;
    t->hz_done = 1; t->hz_since = now;
    if(ok) t->changed = now;
    plat_log("%s: 120 Hz %s", t->tid, !ok ? "not possible in this copy" : t->hz_live ? "is asked for now" : "will be asked for");
  }
  if(!t->rate_done) {
    if(t->nrate) { lift(t, g, on, now); return; }
    if(!late) { g->state = ST_WAIT; t->deep = 1; t->next = now + 1000; return; }       /* only the other function so far */
    no_rate(t, g, now);
  }
}

/* A PS4 game that can freeze without its limit, and its owner wants it without:
 * gpu/order.c goes between it and the system then. */
#define ORDER (CAVE_LEN - 2560 - ROOM_STUB - 512)       /* in front of all the others */
static void order_off(track_t *t) {
  uint32_t off = 0;
  if(t->ordered != 1) return;
  for(int i = 0; i < 2; i++) if(t->order_at[i]) point(t, &t->order_at[i], 1, t->order_fn[i]);
  plat_write_data(t->pid, t->order + offsetof(order_t, go), &off, 4); t->ordered = 2;
}
/* Room for its code: at the end of the game's own where none of the others goes, then where only PS5 games have something of ours,
 * then a long row of 0xcc between two functions, which nothing ever runs. *tail: how much is free at the end, for the log. */
static int one_kind(const uint8_t *b, size_t n) { size_t i = 1; while(i < n && b[i] == b[0]) i++; return i == n && (!b[0] || b[0] == 0xcc); }
static uint64_t order_room(track_t *t, size_t *tail) {
  static const int at[] = {ORDER, CAVE_LEN - 2560, CAVE_LEN - 2048}; uint8_t c[512];
  for(int i = 0; i < 3; i++) if(!plat_read(t->pid, t->cave + at[i], c, sizeof(c)) && one_kind(c, sizeof(c))) return t->cave + at[i];
  *tail = 0; for(uint64_t s = t->cave - 64; *tail < 4096 && !plat_read(t->pid, s, c, 64) && one_kind(c, 64); s -= 64) *tail += 64;
  int n = module_vmas(t->pid, t->base, vmas, MAX_VMA); size_t need = 512 + 32, run = 0;
  for(int i = 0; i < n; i++) {
    if(!(vmas[i].prot & P_X)) continue;
    run = 0;
    for(uint64_t s = vmas[i].start; s < vmas[i].end; s += CHUNK) {
      size_t len = vmas[i].end - s > CHUNK ? CHUNK : vmas[i].end - s;
      if(plat_read(t->pid, s, buf, len)) { run = 0; continue; }
      for(size_t b = 0; b < len; b++) {
        if(buf[b] != 0xcc) { run = 0; continue; }
        if(++run < need) continue;
        uint64_t to = (s + b + 1 - need + 31) & ~15ull; if(to + 512 > t->cave - 4096 && to < t->cave + CAVE_LEN) { run = 0; continue; }
        return to;
      }
    }
  }
  return 0;
}
static void order_on(track_t *t) {
  static const char *const libs[] = {"libSceGnmDriver.sprx", "libSceGnmDriverForNeoMode.sprx"}; static const uint64_t mark = 0x1122334455667788ull;
  uint8_t c[512], back[512]; uint64_t at = t->order_code; const char *why = NULL; int k = 0; size_t tail = 0; char m[80];
  if(t->ordered == 2) {
    uint32_t on = 1; int hits = 0; plat_write_data(t->pid, t->order + offsetof(order_t, go), &on, 4);
    for(int i = 0; i < 2; i++) if(t->order_at[i]) hits += point(t, &t->order_at[i], 1, at);
    if(hits) t->ordered = 1;
    return;
  }
  if(t->ordered || !t->cave || !t->note) return;
  for(int i = 0; i < 2; i++) t->order_fn[i] = plat_symbol(t->pid, libs[i], "sceGnmSubmitCommandBuffers");
  if(!t->order_fn[0] && !t->order_fn[1]) return;            /* not loaded yet */
  t->ordered = -1; about(t, A_ORDER, "code of ours keeps its lists in order");
  int n = module_vmas(t->pid, t->base, vmas, MAX_VMA);
  for(int i = 0; i < n; i++) {
    if((vmas[i].prot & (P_R | P_X)) != P_R) continue;
    for(uint64_t s = vmas[i].start; s < vmas[i].end && s < vmas[i].start + (64u << 20); s += CHUNK) {
      size_t len = vmas[i].end - s > CHUNK ? CHUNK : vmas[i].end - s;
      if(plat_read(t->pid, s, buf, len)) continue;
      for(size_t b = 0; b + 8 <= len; b += 8) for(int q = 0; q < 2; q++) if(t->order_fn[q] && !t->order_at[q] && !memcmp(buf + b, &t->order_fn[q], 8)) { t->order_at[q] = s + b; k++; }
    }
  }
  int q = t->order_at[0] ? 0 : 1;
  order_t o = {.submit = t->order_fn[q], .sleep = plat_symbol(t->pid, "libkernel.sprx", "sceKernelUsleep"), .go = 1};
  if(!k) why = "it hands its lists over in another way";
  else if(k > 1) { if(t->order_at[0] != t->order_at[1]) why = "it hands its lists over in two ways"; t->order_at[1] = 0; }
  if(!why && (!o.sleep || plat_read(t->pid, t->note - 1024, c, sizeof(c)) || plat_read(t->pid, t->note - 512, back, sizeof(back)))) why = "no room for it";
  for(size_t i = 0; !why && i < sizeof(c); i++) if(c[i] || (back[i] && i < 128)) why = "no room for it in its data";      /* what is closer to the end may be ours, see place_rec */
  if(!why && !(at = t->order_code = order_room(t, &tail))) { snprintf(m, sizeof(m), "no room for it in its code, %zu bytes free in front of ours", tail); why = m; }
  if(!why) {
    t->order = t->note - 1024 + 64; memset(c, 0xcc, sizeof(c)); memcpy(c, gpu_order, sizeof(gpu_order));
    for(size_t i = 0; i + 8 <= sizeof(gpu_order); i++) if(!memcmp(gpu_order + i, &mark, 8)) memcpy(c + i, &t->order, 8);
    if(plat_write_data(t->pid, t->order, &o, sizeof(o)) || plat_write_code(t->pid, at, c, sizeof(c)) || plat_read(t->pid, at, back, sizeof(c)) || memcmp(c, back, sizeof(c)) || !point(t, &t->order_at[q], 1, at)) why = "it could not be written";
  }
  if(why) { memset(t->order_at, 0, sizeof(t->order_at)); plat_log("%s: can freeze without its limit, and nothing can be done about it: %s", t->tid, why); return; }
  t->ordered = 1; plat_log("%s: can freeze without its limit: its lists are now kept in order", t->tid);
}
static void order_step(track_t *t, game_t *g) {
  order_t o;
  if(t->tid[0] != 'C' || !known_freeze(t->tid)) return;
  /* first what keeps it from freezing, only then its limit goes (allowed) */
  if(!game_on(g) || g_hot || g->stuck) { order_off(t); g->guard = 0; return; }
  if(t->ordered != 1) order_on(t);
  g->guard = t->ordered == 1 && !t->guard_no;
  if(t->ordered != 1 || t->missing || plat_read(t->pid, t->order, &o, sizeof(o))) return;
  /* a game that ends has something else there by then */
  if((o.submit != t->order_fn[0] && o.submit != t->order_fn[1]) || !o.submit || o.go != 1 || o.late > 3 || o.seen < t->order_seen || o.seen - t->order_seen > 100000 || o.waited < t->order_waited || o.waited - t->order_waited > 100000
     || plat_held(t->pid) < 0) return;
  t->order_seen = o.seen; t->order_waited = o.waited;
  if(o.late >= 3 && !t->guard_no) { t->guard_no = 1; g->guard = 0; if(g->slow == 2) plat_log("%s: its lists cannot be kept in order: has its limit back", t->tid); }
  uint32_t said = 1 + (o.seen > 0) + (o.seen > 3000) + 4 * o.late;
  if(said != t->order_said) { t->order_said = said; plat_log("%s: lists in order: %u looked at, waited for %u, given up on %u%s", t->tid, o.seen, o.waited, o.late, o.late >= 3 ? ": off" : ""); }
}

/* Before this program ends: running games get their import table back. */
void watcher_quit(void) {
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid && plat_alive(tr[i].pid)) {
    track_t *t = &tr[i]; let_go(t, 1);
    if(un_pid == t->pid) {
      uint64_t set = un.way && un.was > 0 ? un.set : 0; float was = un.was; uint32_t bits, r = UNSET; uint8_t c[TICK_LEN]; memcpy(&bits, &was, 4);
      unity_off(&un, t->pid);
      if(set && t->pad_at) {                    /* the engine has its step from its own function, so it gets it back that way, too. It may be suspended: not waited for for long */
        end(t); usleep(120000); uint64_t real = t->pad_at == t->tick_at ? t->home : t->pad_fn;
        if(begin(t, t->pad_at, real, c, make_call(c, set, bits, 0, 0, 0, 0, t->note, real))) for(int k = 0; k < 40 && !plat_read(t->pid, t->note + 12, &r, 4) && r == UNSET; k++) usleep(10000);
      }
    }
    game_t *g = game_get(t->tid, 0); if(g && t->roomed && g->room.st == ROOM_OPEN && t->drew) { g->room.st = ROOM_TRY; config_save(); }      /* it runs, only we end */
    if(t->sixty_on) sixty_set(t->pid, t->tid, 0);
    if(t->named_on) named_set(t->pid, t->tid, 0);
    order_off(t); fg5_out(&t->f5, t->pid); end(t); tighten(t); sharp_out(t); hz_out(t);
    if(!t->fs_buf && t->beat_fn && !t->hz_done) t->fs_buf = t->beat_buf;
    if(t->fs_buf) { static const uint8_t none[STATUS]; plat_write_data(t->pid, t->fs_buf, none, sizeof(none)); }
    if(t->flip_at && t->flip_now) { static const uint8_t wait = 1; plat_write_code(t->pid, t->flip_at, &wait, 1); t->flip_now = 0; }          /* the game may be in there right now */
    if(t->counting) point(t, &t->tick_at, 1, t->tick_fn);
    if(pc.pid == t->pid) { tempo_out(&pc); if(g && g->tempo_st == PS_TRY) { g->tempo_st = PS_LOOK; config_save(); } }
    if(ck_pid == t->pid && t->fix) step_floor(t, t->fix - 1, 0);
    if(ue_pid == t->pid) unreal_step(&ue, t->pid, 0, ue.next);
    if(t->rate_done && t->nrate) point_rate(t, t->fn_rate);
    if(t->base_mode == 1) point(t, t->neo_at, t->nneo, t->fn_neo);
  }
  for(int i = 0; i < NOTES; i++) note_set(i, "");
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

/* So long a game may be gone before it counts as closed: the one that comes after a menu is not there at once */
#define NEXT_EXE (uint64_t)(getenv("VF_NEXT") ? atoi(getenv("VF_NEXT")) : 1500)
#define LEAVES 15000                     /* ms */
int watcher_step(void) {
  static struct left { int pid; uint32_t run; uint64_t at; } left[8]; static unsigned nleft;       /* the last ones that closed */
  static proc_t p[64]; static int passes, n; static uint64_t listed; int calm = 0;
  uint64_t now = plat_ms();
  int busy = 0;
  heat(now);
  if(!g_open) return 250;
  static uint64_t others; if(now >= others) {            /* only looked for, and nothing of it is touched */
    static const char *const who[] = {"no other program for 120 Hz", "ps5-force-120hz is running", "ps-patch-system is running", "a server for patches of somebody else is running"};
    others = now + 10000; int o = plat_other_hz(); if(o != g_other_hz) plat_log("%s", who[o & 3]); g_other_hz = o & 3;
  }
  if(un.burst && un_pid) for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid == un_pid) { smooth(&tr[i], now); return 2; }
  /* all the processes of the console: often while nothing runs, as a game has to be met right at its start, and not so often once one is settled */
  for(int i = 0; i < MAX_TRACK && calm >= 0; i++) if(tr[i].pid) calm = tr[i].rate_done && now - tr[i].born > FIND_MS && !tr[i].missing && plat_alive(tr[i].pid) ? 1 : -1;
  if(calm <= 0 || now - listed >= 250) { n = plat_procs(p, 64); listed = now; }
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid) {
    int k = 0;
    while(k < n && p[k].pid != tr[i].pid) k++;
    if(k < n && plat_alive(tr[i].pid) && !strcmp(p[k].tid, tr[i].tid) && p[k].run == tr[i].run) { tr[i].missing = 0; continue; }
    /* a menu, or a start of its own, that hands over to the game itself: in the same process, or in one that comes as this one goes. It did not close because of us */
    int next = k < n && p[k].run != tr[i].run; for(int q = 0; q < n && !next; q++) next = p[q].pid != tr[i].pid && !strcmp(p[q].tid, tr[i].tid);
    if(!next && !tr[i].missing) tr[i].missing = now;
    if(!next && now - tr[i].missing < NEXT_EXE && (tr[i].hz_from || (tr[i].changed && tr[i].missing - tr[i].changed < CRASH_MS))) continue;
    if(next) plat_log("%s: another program of the same game takes over", tr[i].tid);
    if(!tr[i].missing) tr[i].missing = now;
    if(plat_alive(tr[i].pid) && k == n && now - tr[i].missing < 1000) continue;       /* not listed for a moment: still there */
    game_t *g = game_get(tr[i].tid, 0);
    if(g) {
      g->running = 0; g->nofps = 0; g->live = 0; g->gfx_state = 0; g->res_state = 0; g->own_limit = 0; g->fps = 0; g->sharp = g->fgs = g->gen = 0; g->hz_state = g->hz_level = 0; g->sm_state = g->sm_hz = g->fps = 0;
      if(known_freeze(tr[i].tid) && tr[i].stopped && tr[i].missing - tr[i].stopped > STUCK_MS && tr[i].lifted) {
        g->stuck = 1; g->slow = 2; g->ran = 0; config_save(); plat_log("%s: stood still for %llu s and was closed: keeps its limit from now on, until it is turned off and on in the app", tr[i].tid, (unsigned long long)(tr[i].missing - tr[i].stopped) / 1000);
      }
      g->guard = 0;
      if(tr[i].fg_early && !next && g->fgok == 1 && tr[i].missing - tr[i].fg_early < 30000) { g->fgok = 2; config_save(); plat_log("%s: closed %llu s after it gave us memory early: from its next start on pictures in between wait as before", tr[i].tid, (unsigned long long)(tr[i].missing - tr[i].fg_early) / 1000); }
      if(tr[i].roomed && g->room.st == ROOM_OPEN) {
        uint64_t ran = tr[i].missing - tr[i].born; int early = ran < ROOM_EARLY;
        if(early || !tr[i].drew) { g->room.st = ROOM_NEVER; plat_log("%s: %s %llu s after its start with less memory: gets all of it again, not done again", tr[i].tid, early ? "closed" : "showed nothing and closed", (unsigned long long)ran / 1000); }
        else { g->room.st = ROOM_TRY; plat_log("%s: ran %llu s with less memory, pictures in between had not started yet", tr[i].tid, (unsigned long long)ran / 1000); }
        config_save();
      }
      /* the first time at 120 Hz, and gone at once: that is taken as the reason, as it is the one thing in which it differs from before */
      if(next) tr[i].changed = tr[i].hz_from = 0;
      if(g->nmean >= (getenv("VF_USUAL") ? 3 : 30) && g->usual != (int)(g->mean + .5f)) { g->usual = (int)(g->mean + .5f); config_save(); }          /* a minute of play at least */
      g->nmean = 0; g->mean = 0;
      if(tr[i].hz_from && tr[i].missing - tr[i].hz_from >= HZ_SHUT_MS) g->hzbad = 0;
      if(tr[i].hz_from && !g->hzok && game_hz(g) && tr[i].missing - tr[i].hz_from < HZ_SHUT_MS) {
        /* once may be its owner, who has seen enough. Two times in a row it is that */
        int off_ = ++g->hzbad >= 2; plat_log("%s: closed %llu s after 120 Hz were given to it for the first time%s", tr[i].tid, (unsigned long long)(tr[i].missing - tr[i].hz_from) / 1000, off_ ? ", and before as well: without them from now on, until they are turned on in the app" : "");
        if(off_) { g->hzbad = 0; g->hz120 = g_hz ? 2 : 0; plat_say("%s: %s", g->name, say()->hzshut); }
        config_save();
      } else if(tr[i].changed && tr[i].missing - tr[i].changed < CRASH_MS && !g->proved) {
        plat_log("%s: closed %llu s after the change", tr[i].tid, (unsigned long long)(tr[i].missing - tr[i].changed) / 1000);
        if(++g->bad == 2) { g->hz120 = g_hz ? 2 : 0; g->res = g->fg = 0; plat_say("%s: %s", g->name, say()->twice); }
        config_save();
      }
      if(g->tempo_st == PS_TRY && !next) { g->tempo_st = PS_CLOSED; config_save(); plat_log("%s: closed while it was being tried what holds it at 30: not done again", tr[i].tid); }
      g->state = ST_NONE;
    }
    let_go(&tr[i], 1);
    if(un_pid == tr[i].pid) un_pid = 0;
    if(ue_pid == tr[i].pid) ue_pid = 0;
    if(ck_pid == tr[i].pid) ck_pid = 0;
    if(pc.pid == tr[i].pid) pc.pid = 0;
    left[nleft++ % 8] = (struct left){tr[i].pid, tr[i].run, now}; memset(&tr[i], 0, sizeof(tr[i]));
  }
  for(int i = 0; i < n; i++) {
    int k = 0, room = -1, again = 0;
    /* one that closes may leave the list and be in it once more before it is gone. That is no start: nothing of it is read or changed, and what is kept about it stays */
    for(int q = 0; q < 8; q++) if(left[q].pid == p[i].pid && left[q].run == p[i].run) { again = 1; if(now - left[q].at < LEAVES) again = 2; }
    if(again == 2) continue;
    for(; k < MAX_TRACK && tr[k].pid != p[i].pid; k++) if(!tr[k].pid && room < 0) room = k;
    if(k < MAX_TRACK || room < 0 || !game_get(p[i].tid, 1)) continue;
    memset(&tr[room], 0, sizeof(tr[room]));
    tr[room].pid = p[i].pid; tr[room].run = p[i].run; memcpy(tr[room].tid, p[i].tid, 10); tr[room].born = now; tr[room].old = !passes || again;
    plat_log("%s: started, process %d", p[i].tid, p[i].pid); game_played(game_get(p[i].tid, 0));
  }
  passes = 1; note_now();
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid && !(tr[i].missing && !plat_alive(tr[i].pid))) {
    if(!tr[i].rate_done && !tr[i].hold5 && plat_held(tr[i].pid) == 1) {         /* another program is at work in it, or the system: not at the same time. Its first moments begin when it goes on */
      if(!tr[i].waits) plat_log("%s: somebody else has stopped it, waited for", tr[i].tid);
      if(tr[i].waits) tr[i].born += now - tr[i].waits;
      tr[i].waits = now; busy = 1; continue;
    }
    if(tr[i].waits) { plat_log("%s: goes on", tr[i].tid); tr[i].waits = 0; }
    { const track_t *t = &tr[i]; const game_t *g = game_get(t->tid, 0); if(g) sum_see(g, t->took || t->others == 2, t->lifted, t->counting || t->fs == 1 || t->f5.rec); }
    step(&tr[i], now); between5(&tr[i], now); let_go(&tr[i], 0); smooth(&tr[i], now); picture(&tr[i], now); hz_pace(&tr[i], now); quiet(&tr[i], now); busy |= tr[i].ticking || tr[i].hold5 || (now - tr[i].born < FIND_MS && !tr[i].rate_done); }
  note_now(); plat_log_sync();
  for(int i = 0; i < MAX_TRACK; i++) if(tr[i].pid) { game_t *g = game_get(tr[i].tid, 0); if(soon_there(&tr[i], g, now) || (tr[i].frost == 3 && tr[i].frost_part && now - tr[i].born < 60000)) return 4; }
  if(!busy && un_pid && un.state == UN_ON && un.direct && !(ue_pid && ue.state == UE_LOOK)) { uint64_t t = plat_ms(); return un.next <= t + 10 ? 10 : un.next > t + 60 ? 60 : (int)(un.next - t); }
  return busy || un.state == UN_LOOK || un.direct || (ue_pid && ue.state == UE_LOOK) ? 10 : 60;
}
