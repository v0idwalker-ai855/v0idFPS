/* SPDX-License-Identifier: GPL-3.0-or-later
 * Pictures in between for games made for the PS5, experimental.
 *
 * For any game that hands its pictures over inside its command lists with
 * sceAgcDcbSetFlip and names them with sceVideoOutRegisterBuffers2; nothing is
 * known about the game itself. Only its import table changes:
 * 1. From the start on it is written down which pictures it shows (gpu/hook5.c).
 * 2. Once it has settled and shows 36 or less, it lends memory for two more
 *    pictures if 64 MB are left for it after that, or for one (see "sizes").
 *    All calls for that are made on its own thread, first those that only ask.
 * 3. gpu/blob5.c puts a picture made from the last two (gpu/fg5.c) in between.
 * A game that goes too fast without its limit keeps it but for the time in which
 * there are pictures of ours: with these it takes two of the TV's anyway.
 * It adds smoothness, no speed: buttons answer as before or a little later.
 * How own pictures are added and what the chip wants to hear was found out by
 * HSgod for one game with ViceTuner (GPL-3.0). */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "plat.h"
#include "fg5.h"
#include "gpu5_bin.h"
#define VO "libSceVideoOut.sprx"
#define AGC "libSceAgc.sprx"
#define KERNEL "libkernel.sprx"
#ifndef FG5_SETTLED
#define FG5_SETTLED 25000                      /* by then a game has taken the memory it needs */
#endif
#define SLOWEST 1
#define FASTEST 36
#define TOO_FAST 45
#ifndef FINE5
#define FINE5 30                               /* s */
#endif
#define LEAST_FAST 50                          /* at 120 Hz: with fewer of its own it is better off at 60 Hz */
#define BIG 0x200000ull
#ifndef SILENT
#define SILENT 120000                          /* so long without one picture by way of the list */
#endif
#define FIELD(m) offsetof(rec5_t, m)
enum { F_NEW, F_SEEK, F_LISTEN, F_DMEM, F_AVAIL, F_FLEX, F_MAP, F_DALLOC, F_DMAP, F_SPLIT, F_SETUP, F_RUN, F_FAIL, F_LATE };
_Static_assert(F_FAIL == FG5_END, "see fg5.h");
static const struct { const char *lib, *sym; } imports[I5_NUM] = {{VO, "sceVideoOutRegisterBuffers2"}, {AGC, "sceAgcDcbSetFlip"}, {VO, "sceVideoOutGetFlipStatus"},
  {VO, "sceVideoOutAddFlipEvent"}, {AGC, "sceAgcDcbWaitUntilSafeForRendering"}};
static const char *const whys[] = {"", "off", "busy", "lists of an unknown kind", "it shows them in another way", "its pictures changed", "nothing to go in between", "the graphics chip is behind", "no room in its lists",
  "its lists go on in an unknown way", "the TV does not run at 60 Hz", "too many pictures wait for the TV", "the system did not take ours", "its limit cannot be taken off for them: how it asked for it is not known, or the system says no", "it is not sure yet that ours leaves the TV"};

/* Imports pointed at to, or back at the system's; all of them or none. */
static int point(fg5_t *f, int pid, int i, uint64_t to) {
  uint64_t v, is = f->is[i] ? f->is[i] : f->fn[i];
  for(int k = 0; k < f->n[i]; k++) if(!plat_read(pid, f->at[i][k], &v, 8) && v != is && v != to && v != f->fn[i]) { if(!f->other) plat_log("another program stands at 0x%llx (0x%llx), left to it", (unsigned long long)f->at[i][k], (unsigned long long)v); f->other = 1; return 0; }
  for(int k = 0; k < f->n[i]; k++) if(plat_write_data(pid, f->at[i][k], &to, 8) || plat_read(pid, f->at[i][k], &v, 8) || v != to) {
    for(; k >= 0; k--) if(!plat_read(pid, f->at[i][k], &v, 8) && (v == to || v == is)) plat_write_data(pid, f->at[i][k], &f->fn[i], 8);
    f->is[i] = 0; return 0;
  }
  f->is[i] = to; f->put[i] = to != f->fn[i]; return f->n[i] > 0;
}

#define PUT(f, pid, m, v) do { uint32_t v_ = (uint32_t)(v); plat_write_data(pid, (f)->block + offsetof(state5_t, m), &v_, 4); } while(0)
static void set_go(fg5_t *f, int pid, int go) { if(f->ready) { PUT(f, pid, limit, f->limit); PUT(f, pid, fast, f->fast); PUT(f, pid, go, go); } f->go = go; f->made = f->still = f->idle = f->drop = f->calm = 0; }

void fg5_out(fg5_t *f, int pid) {
  static const uint8_t none[sizeof(rec5_t)]; uint32_t n = 0, first = 0, lifted = 0; int seen = 1;
  set_go(f, pid, 0);
  if(f->sum && f->rec && !plat_read(pid, f->rec, &first, 4)) {        /* the TV may still show one of ours: for a moment longer the game must not hear of it */
    uint64_t end = plat_ms() + 300; seen = 0;
    while(!seen && plat_ms() < end) { usleep(5000); seen = !plat_read(pid, f->rec, &n, 4) && n - first >= 5; }
  }
  if(f->ready && !plat_read(pid, f->block + offsetof(state5_t, lifted), &lifted, 4) && lifted) seen = 0;        /* its limit is still off: given back at its next picture, by us */
  for(int i = 0; i < I5_KEEP; i++) if(f->put[i] && ((i != I5_STATUS && (i != I5_FLIP || !lifted)) || seen)) point(f, pid, i, f->fn[i]);
  if(!seen) plat_log("the game stands still: what it asks about its pictures still goes through us");       /* harmless, our code stays there until it ends */
  if(f->rec) plat_write_data(pid, f->rec, none, sizeof(none));          /* what was written down goes; the memory stays until the game ends, somebody may still be in there */
  f->rec = 0; f->sum = 0; f->ready = 0; if(f->step && f->step < F_FAIL) f->step = F_FAIL;
}

static void fail(fg5_t *f, const fg5_game_t *g, const char *why) { plat_log("%s: pictures in between not possible: %s", g->tid, why); fg5_out(f, g->pid); f->step = F_FAIL; }

/* Where the import table has the functions above. */
static void look(fg5_t *f, const fg5_game_t *g, int everywhere) {
  static vma_t v[4096]; static uint8_t b[256 * 1024]; int n = plat_vmas(g->pid, v, 4096); uint64_t end = g->base, budget = 256ull << 20;
  for(int i = 0; i < I5_NUM; i++) if(!f->fn[i]) f->fn[i] = plat_symbol(g->pid, imports[i].lib, imports[i].sym);
  for(int i = 0; i < n && budget; i++) {
    if(v[i].end <= g->base) continue;
    if(v[i].start > end + 0x1000000 || v[i].start >= g->base + (1ull << 30)) break;
    end = v[i].end;
    if((v[i].prot & (P_R | P_X)) != P_R || (!everywhere && g->near && !(g->near >= v[i].start && g->near < v[i].end))) continue;
    for(uint64_t a = v[i].start; a < v[i].end && a < v[i].start + (64u << 20) && budget; a += sizeof(b)) {
      size_t len = v[i].end - a > sizeof(b) ? sizeof(b) : v[i].end - a;
      budget -= budget < sizeof(b) ? budget : sizeof(b);
      if(plat_read(g->pid, a, b, len)) continue;
      for(size_t k = 0; k + 8 <= len; k += 8) {
        uint64_t w; memcpy(&w, b + k, 8); if(!w) continue;
        for(int q = 0; q < I5_NUM; q++) if(w == f->fn[q] && f->n[q] < FG5_SLOT && !f->put[q]) {
          int z = 0; while(z < f->n[q] && f->at[q][z] != a + k) z++;
          if(z == f->n[q]) f->at[q][f->n[q]++] = a + k;
        }
      }
    }
  }
}

static int write_code(int pid, uint64_t at, const uint8_t *c, size_t n) {
  uint8_t back[256];
  for(size_t i = 0; i < n; i += sizeof(back)) { size_t len = n - i > sizeof(back) ? sizeof(back) : n - i; if(plat_write_code(pid, at + i, c + i, len) || plat_read(pid, at + i, back, len) || memcmp(back, c + i, len)) return 0; }
  return 1;
}

/* The code goes into the game, and the game names its pictures through it. */
static int listen(fg5_t *f, const fg5_game_t *g) {
  static uint8_t c[CODE5]; uint8_t z[384]; size_t need = sizeof(rec5_t) + 32;
  _Static_assert(sizeof(gpu_hook5) <= CODE5 && sizeof(rec5_t) % 8 == 0 && sizeof(rec5_t) + 32 <= 384, "size");
  if(plat_read(g->pid, g->code, c, sizeof(c))) { fail(f, g, "its code cannot be read"); return 0; }
  for(size_t i = 1; i < sizeof(c); i++) if(c[i] != c[0] || (c[0] && c[0] != 0xcc)) { fail(f, g, "no room at the end of its code"); return 0; }
  if(plat_read(g->pid, g->note - need, z, need)) { fail(f, g, "its data cannot be read"); return 0; }
  for(size_t i = 0; i < need; i++) if(z[i]) { fail(f, g, "no room at the end of its data"); return 0; }
  f->rec = g->note - sizeof(rec5_t);
  memset(c, 0xcc, sizeof(c)); memcpy(c, gpu_hook5, sizeof(gpu_hook5));
  for(size_t i = 0; i + 8 <= sizeof(gpu_hook5); i++) {
    static const uint64_t a = 0x1122334455667788ull, b = 0x1099aabbccddeeffull;
    if(!memcmp(gpu_hook5 + i, &a, 8)) memcpy(c + i, &f->rec, 8);
    if(!memcmp(gpu_hook5 + i, &b, 8)) memcpy(c + i, &f->fn[I5_REG], 8);
  }
  if(!write_code(g->pid, g->code, c, sizeof(c)) || !point(f, g->pid, I5_REG, g->code + HOOK_REG)) { fail(f, g, "could not be written"); return 0; }
  return 1;
}
static int count(fg5_t *f, const fg5_game_t *g) {         /* and hands them over through it */
  static const uint64_t b = 0x1088776655443322ull; size_t i = 0; while(i + 8 < sizeof(gpu_hook5) && memcmp(gpu_hook5 + i, &b, 8)) i++;
  return write_code(g->pid, g->code + i, (const uint8_t *)&f->fn[I5_FLIP], 8) && point(f, g->pid, I5_FLIP, g->code + HOOK_FLIP);
}

/* One call, made by the game itself where it hands over its next picture. */
#define ask(f, pid, step, fn, a, b, c, d, e) ask6(f, pid, step, fn, a, b, c, d, e, 0)
static int ask6(fg5_t *f, int pid, int step, uint64_t fn, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t g) {
  uint64_t v[8] = {fn, a, b, c, d, e, g, 0}; uint32_t zero = 0, one = 1;
  if(!fn || plat_write_data(pid, f->rec + FIELD(done), &zero, 4) || plat_write_data(pid, f->rec + FIELD(fn), v, sizeof(v)) || plat_write_data(pid, f->rec + FIELD(armed), &one, 4)) return 0;
  f->step = step; f->since = plat_ms(); return 1;
}

/* How much is wanted. Two pictures of ours are best, and 64 MB have to be left
 * then. One will do: the chip waits until it is off the TV. A game that takes all
 * its memory at its start (one big game leaves 18 to 76 MB of it, say the records of
 * ps5-vicefx) asks for no more later, so for one 32 MB have to be left, or 8 if it
 * is no more than 12 that we take. */
static uint64_t sizes(const attr5_t *a, int n, uint64_t *shot, uint64_t *spare) {
  uint64_t raw = (uint64_t)((a->width + 127) / 128) * ((a->height + 127) / 128) << 16; uint32_t half = half5(a->width);          /* the same as in blob5.c, or there is not enough room behind them */
  *shot = n > 1 ? (raw + BIG - 1) & ~(BIG - 1) : raw;
  uint64_t all = ((uint64_t)n * *shot + G5_ROOM + (uint64_t)(((a->width >> half) + 7) / 8) * (((a->height >> half) + 7) / 8) * 16 + 64 + (uint64_t)(a->width >> half) * (a->height >> half) * 8 + BIG - 1) & ~(BIG - 1);
  *spare = n > 1 ? SPARE5 : all > (12ull << 20) ? 32ull << 20 : 8ull << 20; return all;
}

/* What the pictures have to be like. NULL = fine. */
static const char *odd(const rec5_t *r) {
  const attr5_t *a = &r->attr; uint32_t kind = (uint32_t)(a->format >> 56); uint64_t raw = (uint64_t)((a->width + 127) / 128) * ((a->height + 127) / 128) << 16;
  if(r->odd & ODD_DCC) return "its pictures are compressed";
  if(r->odd) return "pictures of several kinds, or more than expected";
  if(r->num < 2 || r->num > PIC5) return "not enough pictures";
  if(kind != 0x80 && kind != 0x81) return "colours of an unknown kind";
  if(a->tiling) return "pictures in lines";
  if(a->width < 640 || a->width > 3840 || a->height < 360 || a->height > 2160 || (a->pitch && (a->pitch + 127) / 128 != (a->width + 127) / 128)) return "pictures of an unknown size";
  for(uint32_t i = 0; i < r->num; i++) {
    if(!r->buf[i] || r->buf[i] & 0xffff || r->buf[i] >> 47) return "pictures at an odd place";
    for(uint32_t k = 0; k < i; k++) if((r->buf[i] > r->buf[k] ? r->buf[i] - r->buf[k] : r->buf[k] - r->buf[i]) < raw) return "pictures smaller than they should be";
  }
  return NULL;
}

static const char *fill(fg5_t *f, const fg5_game_t *g, const rec5_t *r) {
  static uint8_t img[B5_SIZE], back[B5_SIZE]; state5_t *s = (state5_t *)img; memset(img, 0, sizeof(img));
  _Static_assert(sizeof(gpu_blob5) <= B5_GPU - B5_CODE && sizeof(gpu_fg5) <= G5_LABEL - G5_PROG, "size");
  const struct { uint64_t *to; const char *lib, *sym; } sys[] = {{&s->status, VO, "sceVideoOutGetFlipStatus"}, {&s->vblank, VO, "sceVideoOutGetVblankStatus"}, {&s->dmem, KERNEL, "sceKernelGetDirectMemorySize"}, {&s->avail, KERNEL, "sceKernelAvailableDirectMemorySize"},
    {&s->alloc, KERNEL, "sceKernelAllocateDirectMemory"}, {&s->map, KERNEL, "sceKernelMapDirectMemory"}, {&s->unmap, KERNEL, "sceKernelMunmap"}, {&s->release, KERNEL, "sceKernelReleaseDirectMemory"}, {&s->unreg, VO, "sceVideoOutUnregisterBuffers"},
    {&s->setrate, VO, "sceVideoOutSetFlipRate"}, {&s->sleep, KERNEL, "sceKernelUsleep"}, {&s->clock, KERNEL, "sceKernelGetProcessTime"}, {&s->safe, "libSceAgcDriver.sprx", "sceAgcDriverWaitUntilSafeForRendering"}, {&s->maind, KERNEL, "sceKernelAllocateMainDirectMemory"}};
  for(size_t i = 0; i < sizeof(sys) / sizeof(*sys); i++) if(!(*sys[i].to = plat_symbol(g->pid, sys[i].lib, sys[i].sym)) && (i < 9 || (i < 12 ? f->limit : i < 13 && f->one))) return "the system lacks a function";          /* the last ones only if they are needed */
  s->magic = MAGIC5; s->gen = r->gen; s->num = r->num; s->handle = r->handle; s->category = r->category; s->attr = r->attr; memcpy(s->buf, r->buf, sizeof(s->buf));
  s->sdr = r->attr.format >> 56 == 0x80; s->shot = f->shot; s->total = f->total; s->rec = f->rec; s->setflip = f->fn[I5_FLIP]; s->reg2 = f->fn[I5_REG];
  s->one = (uint32_t)f->one; s->spare = f->spare; s->probe = (uint32_t)f->probe; s->total2 = sizes(&r->attr, 2, &s->shot2, &s->spare2); s->total1 = sizes(&r->attr, 1, &s->shot1, &s->spare1); s->note = g->note; s->limit = (uint32_t)f->limit;
  if(f->level < (int)first5(r->attr.width)) f->level = (int)first5(r->attr.width);
  s->level = (uint32_t)f->level;
#ifdef LAB
  s->stamp = 1;
#endif
  memcpy(img + B5_CODE, gpu_blob5, sizeof(gpu_blob5)); memcpy(img + B5_GPU, gpu_fg5, sizeof(gpu_fg5));
  return plat_write_data(g->pid, f->block, img, sizeof(img)) || plat_read(g->pid, f->block, back, sizeof(back)) || memcmp(img, back, sizeof(img)) ? "could not be put into the game" : NULL;
}

static int code_alone(int pid, uint64_t at) {             /* the system's list of its memory is changed for that: not while the game changes it too */
  static vma_t v[4096]; plat_log("next: a page of our own becomes code"); plat_log_sync();
  plat_freeze(pid, 1); int n = plat_vmas(pid, v, 4096), ok = 0;
  for(int i = 0; i < n && !ok; i++) if(v[i].start == at && v[i].end == at + 0x4000) ok = !plat_make_code(pid, at, 0x4000);
  plat_freeze(pid, 0); return ok;
}

/* The answer to the last call, and the next one. */
static void prepare(fg5_t *f, const fg5_game_t *g, const rec5_t *r, uint64_t now) {
  char m[128]; const char *why; uint64_t rec = f->rec; int pid = g->pid;
  if(!r->done) { if(now - f->since > 60000) fail(f, g, "it stopped handing over pictures"); return; }
  int bad = (uint32_t)r->ret != 0, ok = 0;
  switch(f->step) {
  case F_DMEM: f->all = r->ret; ok = ask(f, pid, F_AVAIL, plat_symbol(pid, KERNEL, "sceKernelAvailableDirectMemorySize"), 0, r->ret, BIG, rec + FIELD(out), rec + FIELD(size)); break;
  case F_AVAIL:
    {
      uint64_t shot, spare, one = sizes(&r->attr, 1, &shot, &spare), left = spare; f->total = sizes(&r->attr, 2, &f->shot, &f->spare); f->had = bad ? 0 : r->size; f->one = 0;
      f->wide = r->attr.width > 1920; f->two = f->total + f->spare; f->single = one + left; f->probe = bad;
      if(bad) { plat_log("%s: the system does not say how much memory for pictures is free (0x%x), it is tried out", g->tid, (uint32_t)r->ret); goto flex; }
      plat_log("%s: %llu MB of memory for pictures free; for two of ours %llu wanted and %llu to be left, for one %llu and %llu", g->tid, (unsigned long long)f->had >> 20, (unsigned long long)f->total >> 20, (unsigned long long)f->spare >> 20, (unsigned long long)one >> 20, (unsigned long long)left >> 20);
      if(f->had < f->total + f->spare) { f->one = 1; f->total = one; f->shot = shot; f->spare = left; }
      if(f->had < f->total + f->spare) { f->small = 1; snprintf(m, sizeof(m), "it would leave the game too little memory, %llu MB are free", (unsigned long long)f->had >> 20); fail(f, g, m); return; }
      if(f->one) plat_log("%s: one picture of ours, the chip waits until it has left the TV", g->tid);
    }
    flex: ok = ask(f, pid, F_FLEX, plat_symbol(pid, KERNEL, "sceKernelAvailableFlexibleMemorySize"), rec + FIELD(out), 0, 0, 0, 0); break;
  case F_FLEX: {
    uint64_t zero = 0; int little = bad || r->out < FLEX5 + 2 * B5_SIZE; if(little) plat_log("%s: only %llu KB of ordinary memory free, ours comes from the other kind", g->tid, (unsigned long long)(bad ? 0 : r->out) >> 10);
    plat_write_data(pid, rec + FIELD(out), &zero, 8);
    /* direct memory for the processor alone, made to run, is how ps5-mvfg by Swordpdf (GPL-3.0) has its code in a game */
    if(little) { ok = ask6(f, pid, F_DALLOC, plat_symbol(pid, KERNEL, "sceKernelAllocateDirectMemory"), 0, f->all, B5_SIZE + 0x4000, 0x4000, 0, rec + FIELD(size)); break; }
    ok = ask(f, pid, F_MAP, plat_symbol(pid, KERNEL, "sceKernelMapFlexibleMemory"), rec + FIELD(out), B5_SIZE + 0x4000, 3, 0, 0); break; }             /* for the processor only */
  case F_DALLOC:
    if(bad && !f->main) { f->main = 1; ok = ask(f, pid, F_DALLOC, plat_symbol(pid, KERNEL, "sceKernelAllocateMainDirectMemory"), B5_SIZE + 0x4000, 0x4000, 0, rec + FIELD(size), 0); if(ok) break; }
    if(bad) { snprintf(m, sizeof(m), "the game has no memory to spare (0x%x)", (uint32_t)r->ret); fail(f, g, m); return; }
    ok = ask6(f, pid, F_DMAP, plat_symbol(pid, KERNEL, "sceKernelMapDirectMemory"), rec + FIELD(out), B5_SIZE + 0x4000, 3, 0, r->size, 0x4000); break;
  case F_DMAP: case F_MAP:
    if(bad || !r->out) { snprintf(m, sizeof(m), "the game has no memory to spare (0x%x)", (uint32_t)r->ret); fail(f, g, m); return; }
    f->block = (r->out + 0x3fff) & ~0x3fffull;
    if((why = fill(f, g, r))) { fail(f, g, why); return; }
    ok = ask(f, pid, F_SPLIT, plat_symbol(pid, KERNEL, "sceKernelMprotect"), f->block + B5_CODE, 0x4000, 1, 0, 0); break;          /* read only splits it off */
  case F_SPLIT:
    if(bad || !code_alone(pid, f->block + B5_CODE)) { fail(f, g, "its code cannot be made to run"); return; }
    ok = ask(f, pid, F_SETUP, f->block + B5_CODE + DO_SETUP, 0, 0, 0, 0, 0); break;
  case F_SETUP: {
    static const char *const say[] = {"", "it would leave the game too little memory", "the system gives no memory", "the memory cannot be used", "the system does not take more pictures", "its pictures changed"};
    state5_t s; if(f->probe && !plat_read(pid, f->block, &s, sizeof(s))) {
      if(r->ret == S5_ROOM) { f->small = 1; snprintf(m, sizeof(m), "it would leave the game too little memory: the biggest piece the system gives is %u MB (0x%x)", s.best, (uint32_t)s.rc); fail(f, g, m); return; }
      if(!r->ret) { f->one = (int)s.one; f->total = s.total; f->shot = s.shot; plat_log("%s: %s of ours fit%s", g->tid, f->one ? "one picture" : "two pictures", f->one ? "s, the chip waits until it has left the TV" : ""); }
    }
    if(r->ret == S5_ROOM || r->ret == S5_ALLOC) f->small = 1;
    if(r->ret == S5_REG) { f->refused = now - g->born < FG5_SETTLED; if(!plat_read(pid, f->block, &s, sizeof(s))) plat_log("%s: its answer to %d of ours: 0x%x", g->tid, f->one ? 1 : 2, (uint32_t)s.rc); }
    if(r->ret) { fail(f, g, r->ret < sizeof(say) / sizeof(*say) ? say[r->ret] : "unknown"); return; }
    if(!point(f, pid, I5_FLIP, f->block + B5_CODE + DO_FLIP) || (f->n[I5_STATUS] && !point(f, pid, I5_STATUS, f->block + B5_CODE + DO_STATUS))) { fail(f, g, "could not be put in its way"); return; }
    f->ready = ok = 1; f->step = F_RUN; plat_log("%s: pictures in between ready, %d of ours, %llu MB, at 0x%llx%s", g->tid, f->one ? 1 : 2, (unsigned long long)f->total >> 20, (unsigned long long)f->block, f->limit ? ", its limit is off only while they are on" : ""); break; }
  }
  if(!ok) fail(f, g, "the game cannot be asked");
}

/* Pictures of the game itself, once a second. */
static int measure(fg5_t *f, uint32_t flips, uint64_t now) {
  if(f->when && now - f->when < 1000) return 0;
  int first = !f->when; f->fps = first ? 0 : (int)((double)(flips - f->flips) * 1000 / (double)(now - f->when) + .5);
  f->flips = flips; f->when = now; return !first;
}

#ifdef LAB
/* How long the chip was at ours: its clock before and after, and how fast that goes from how far it went in a second. */
static void took(fg5_t *f, const fg5_game_t *g, const state5_t *s, uint64_t now) {
  static const int part[5] = {1, 3, 4, 5, 2}; uint64_t v[RING5][8], last = 0, sum = 0, at[4] = {0}; int n = 0;
  if(plat_read(g->pid, s->tail + G5_LABEL, v, sizeof(v))) return;
  for(int i = 0; i < RING5; i++) if(v[i][1] && v[i][2] > v[i][1]) {
    sum += v[i][2] - v[i][1]; n++; if(v[i][2] > last) last = v[i][2];
    for(int k = 0; k < 4; k++) at[k] += v[i][part[k + 1]] - v[i][part[k]];
  }
  double rate = f->ticks[0] && last > f->ticks[0] && now > f->ticks[1] ? (double)(last - f->ticks[0]) / (double)(now - f->ticks[1]) : 0;
  if(n && rate > 0) plat_log("%s: ours at level %d take the chip %.2f ms: smaller %.2f, search %.2f, ways %.2f, picture %.2f. %d of its own", g->tid, f->level, (double)sum / n / rate, (double)at[0] / n / rate, (double)at[1] / n / rate, (double)at[2] / n / rate, (double)at[3] / n / rate, f->fps);
  f->ticks[0] = last; f->ticks[1] = now;
}
#endif

/* On, off, and whether it is worth it. */
static void watch(fg5_t *f, const fg5_game_t *g, int may) {
  state5_t s; char m[96]; int in = f->fast ? f->fps >= LEAST_FAST : f->fps >= SLOWEST && f->fps <= FASTEST;
  if(plat_read(g->pid, f->block, &s, sizeof(s)) || s.magic != MAGIC5) { fail(f, g, "its memory is gone"); return; }
  const char *why = whys[s.why < sizeof(whys) / sizeof(*whys) ? s.why : 0];
  if(s.dead) { fail(f, g, why); return; }
  if(s.proof == PROOF_LOOK) {                    /* ours is long gone: does the system say so where the chip would wait for it? */
    uint64_t v = 0; int bad = plat_read(g->pid, s.lab_at, &v, s.lab_wide ? 8 : 4);
    plat_log("%s: the chip would wait at 0x%llx for %llx, there is %llx", g->tid, (unsigned long long)s.lab_at, (unsigned long long)s.lab_ref, (unsigned long long)v);
    if(bad || (v & s.lab_mask) != s.lab_ref) { fail(f, g, "the system does not say when ours has left the TV, the chip would wait for ever"); return; }
    PUT(f, g->pid, proof, PROOF_OK); f->idle = 0;
  }
  uint32_t made = s.made - f->sum; f->sum = s.made;
  if(!f->go) {
    f->still = in && may ? f->still + 1 : 0; f->before = f->still > 1 ? (f->before + f->fps + 1) / 2 : f->fps; if(f->fast && f->before > 60) f->before = 60;          /* between ours it gets every second refresh, no more */
    if(f->still < (f->known && !f->low ? 2 : 4)) return;
    if(f->low && f->before * 5 >= f->low * 6) { if(++f->strikes >= 2) { snprintf(m, sizeof(m), "the game gets slower by it, %d instead of %d", f->low, f->before); fail(f, g, m); return; } } else f->strikes = 0;
    f->low = 0; f->since = f->when; plat_log("%s: next: pictures in between go on", g->tid); plat_log_sync(); set_go(f, g->pid, 1); plat_log("%s: pictures in between on, at %d of its own, TV at %u.%u Hz", g->tid, f->before, s.hz / 10, s.hz % 10); return;
  }
  f->made = (int)made;
  /* a game that goes faster for it hangs its time on the pictures shown */
  if(may && !f->fast && f->fps > TOO_FAST && f->when - f->since < 8000 && ++f->rushes >= 2) { fail(f, g, "the game would go too fast"); return; }
  if(!may || (f->fast ? f->fps < LEAST_FAST && ++f->few >= 3 : f->fps > TOO_FAST || f->fps < SLOWEST)) { f->few = 0; set_go(f, g->pid, 0); f->low = 0; plat_log("%s: pictures in between off, at %d of its own", g->tid, f->fps); return; }
  if(f->fps >= LEAST_FAST) f->few = 0;
  f->idle = made ? 0 : f->idle + 1;
  if(f->idle >= 20) { fail(f, g, why); return; }
#ifdef LAB
  if(made) took(f, g, &s, f->when);
#endif
  /* a little below what it was, 28 of 30, is enough to make ours lighter for the chip; only with the lightest is it given up */
  if(f->calm > 0) f->calm--; else f->drop = made && f->fps * 15 < f->before * 14 ? f->drop + 1 : 0;
  /* one heavy place is not all of the game: after half a minute at its full pace ours are made as well as before. Where it gets slower by that, they stay lighter */
  f->fine = made && f->level && f->fps * 30 >= f->before * 29 ? f->fine + 1 : 0;
  if(f->fine >= FINE5 && !f->stay && f->calm <= 0 && f->level > (int)first5(s.attr.width)) { f->level--; f->fine = f->drop = 0; f->calm = 2; f->backs++; f->back_at = f->when; PUT(f, g->pid, level, f->level); plat_log("%s: %d of its own again, ours made better (%d of %d)", g->tid, f->fps, f->level, LEVELS5 - 1); return; }
  if(f->level < LEVELS5 - 1) {
    if(f->drop >= 3) { if(f->backs && f->when - f->back_at < 15000) f->stay = 1; f->level++; f->drop = 0; f->calm = 2; PUT(f, g->pid, level, f->level); plat_log("%s: %d of its own instead of %d, ours made lighter for the chip (%d of %d)", g->tid, f->fps, f->before, f->level, LEVELS5 - 1); }
    return;
  }
  if(f->calm > 0) return;
  f->still = made && f->fps * 5 < f->before * 4 ? f->still + 1 : 0;           /* seconds in a row well below what it was */
  if(f->still >= 5) { set_go(f, g->pid, 0); f->low = f->fps; f->still = -2; plat_log("%s: %d of its own instead of %d, paused", g->tid, f->fps, f->before); }
}

int fg5_listens(const fg5_t *f) { return f->step >= F_LISTEN && f->step < F_FAIL; }
const char *fg5_waits(const fg5_t *f) {
  if(f->step == F_SEEK) return f->n[I5_REG] ? "its pictures are not listened to yet" : "where it names its pictures has not been found yet";
  if(f->step == F_LISTEN) return !f->put[I5_FLIP] ? "it does not have sceAgcDcbSetFlip so far, the only way of showing a picture that is known here"
    : !f->flips ? "it has sceAgcDcbSetFlip but has not called it once: its pictures go to the TV in another way, or it shows none"
    : !f->named ? "it has not named its pictures since we listen" : NULL;
  if(f->step > F_LISTEN && f->step < F_RUN) return "it has not handed over a picture since it was asked for memory";
  return f->step == F_RUN && !f->go && f->low ? "paused, the game got slower by them" : NULL;
}

int fg5_step(fg5_t *f, const fg5_game_t *g, int want, int may, uint64_t now) {
  f->known = g->known; if(f->limit != g->limit) { f->limit = g->limit; if(f->ready) PUT(f, g->pid, limit, f->limit); }
  if(f->fast != g->fast) { if(f->go) { set_go(f, g->pid, 0); plat_log("%s: pictures in between off, the TV goes to %d Hz", g->tid, g->fast ? 120 : 60); } f->fast = g->fast; f->low = f->few = 0; }
  rec5_t r; const char *why; int pid = g->pid;
  if(!f->step) {
    if(!want) return FG5_OFF;
    if(g->old || now - g->born > 2500) { f->step = F_LATE; plat_log("%s: pictures in between start the next time the game is opened", g->tid); }
    else { f->step = F_SEEK; f->since = now; }
  }
  if(f->go && !(want && may)) { set_go(f, pid, 0); f->low = 0; plat_log("%s: pictures in between off", g->tid); }
  int calling = f->step > F_LISTEN && f->step < F_RUN;
  if(f->step >= F_FAIL || (now < f->next && !calling)) goto say;
  f->next = now + 100;
  if(f->step == F_SEEK) {
    if(!g->code || !g->note || !g->base) { if(now - f->since > 20000) fail(f, g, "no room in the game, or its code cannot be read"); goto say; }
    look(f, g, now - f->since > 15000);
    if(f->n[I5_REG]) { plat_log("%s: next: code to listen for its pictures", g->tid); plat_log_sync(); if(listen(f, g)) { f->step = F_LISTEN; f->since = now; plat_log("%s: listening for its pictures", g->tid); } }
    else if(now - f->since > 20000) fail(f, g, "it does not name its pictures itself"); else if(!g->near) f->next = now + 1000;
    goto say;
  }
  if(!f->put[I5_FLIP] && f->step == F_LISTEN) {                   /* the library for that may come later */
    if(!f->n[I5_FLIP]) look(f, g, now - f->since > 15000);
    if(f->n[I5_FLIP]) { if(!count(f, g)) fail(f, g, "could not be written"); else { f->since = now; plat_log("%s: has sceAgcDcbSetFlip in %d places, waiting for the first picture", g->tid, f->n[I5_FLIP]); } }
    else if(now - f->since > 40000) fail(f, g, "it hands over its pictures in another way"); else f->next = now + 500;
    goto say;
  }
  if(plat_read(pid, f->rec, &r, sizeof(r))) { fail(f, g, "its notes are gone"); goto say; }
  int fresh = measure(f, r.seen, now); f->named = r.num;
  if(f->step == F_LISTEN && !r.seen && now - f->since > SILENT) { fail(f, g, "it has sceAgcDcbSetFlip but never calls it, its pictures go to the TV in another way"); goto say; }
  if(calling) prepare(f, g, &r, now);
  else if(fresh && f->step == F_RUN) watch(f, g, want && may);
  else if(fresh && f->step == F_LISTEN) {
    f->still = (f->fast ? f->fps >= LEAST_FAST : f->fps >= SLOWEST && f->fps <= FASTEST) && want && may ? f->still + 1 : 0;
    if(now - g->born < (g->known ? FG5_SETTLED / 4 : FG5_SETTLED) || !want) goto say;
    if(!r.num) { if(now - g->born > 90000) fail(f, g, r.seen ? "it named its pictures before anyone listened" : "it shows no pictures this way"); goto say; }
    if(f->still < (g->known ? 1 : 3)) goto say;
    look(f, g, 1);                                                    /* what else it goes by */
    if((why = odd(&r))) { fail(f, g, why); goto say; }
    if(f->n[I5_EVENT] && !f->n[I5_SAFE]) { fail(f, g, "it goes by the TV's word for every picture"); goto say; }       /* and would draw into one that still shows */
    plat_log("%s: %u x %u, %u pictures, format 0x%llx, at %d", g->tid, r.attr.width, r.attr.height, r.num, (unsigned long long)r.attr.format, f->fps); f->still = 0;
    if(!ask(f, pid, F_DMEM, plat_symbol(pid, KERNEL, "sceKernelGetDirectMemorySize"), 0, 0, 0, 0, 0)) fail(f, g, "the game cannot be asked");
  }
say:
  return !want ? FG5_OFF : f->step == F_FAIL ? FG5_NO : f->step == F_LATE ? FG5_LATE : f->made > 0 ? FG5_ON : FG5_SOON;
}
