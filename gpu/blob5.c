/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs inside a PS5 game, in place of sceAgcDcbSetFlip: the game writes "show
 * this picture" at the end of its list of commands for the graphics chip. In
 * front of that go the commands that make a picture between the last one and
 * this one (fg5.c), and the same "show" for it. The chip and the video output do
 * the rest, one after the other: nobody waits here, and no thread is needed.
 * No data of its own, no calls but the real functions. Whatever looks unusual is
 * passed on untouched, and what did not go as it should is not tried again.
 * The packets, the description of a picture and the way own pictures are made
 * known follow ViceTuner's fg_runtime.c by HSgod (GPL-3.0). */
#include "blob5.h"
#include "fg5_regs.h"
typedef uint32_t u32; typedef uint64_t u64;
__asm__(".section .text.entry,\"ax\",@progbits\n jmp flip\n .p2align 4\n jmp status\n .p2align 4\n jmp setup\n .previous\n");
#define HOOK __attribute__((used, visibility("hidden")))
#define PKT(op, n) (0xc0000000u | (((n) - 1) & 0x3fff) << 16 | (op) << 8)
#define CS 2u                              /* this packet is about compute */
#define WORDS 7                            /* of the game's note about its list that are looked at, 8 bytes each */
#define LIST 320                           /* words our list may have at most; it has 226 and a filler */
typedef u64 (*setflip_t)(u64 *, u32, int, u32, int64_t);
typedef int (*status_t)(int, u64 *);

static state5_t *self(void) { u64 here; __asm__("lea 0(%%rip), %0" : "=r"(here)); return (state5_t *)((here & ~0x3fffull) - B5_CODE); }
static u32 *put(u32 *p, u32 v) { *(volatile u32 *)p = v; return p + 1; }

/* until the programs are done; with what they wrote to be read again */
static u32 *done(u32 *p) { p = put(p, PKT(0x46, 1)); return put(p, 7u | 4u << 8); }
static u32 *settle(u32 *p) {
  p = done(p); p = put(p, PKT(0x58, 7));  /* ACQUIRE_MEM, all addresses */
  p = put(p, 0); p = put(p, 0xffffffffu); p = put(p, 0xffffffu); p = put(p, 0); p = put(p, 0); p = put(p, 10); return put(p, 0x3a0);
}
/* RELEASE_MEM: caches written out as the reference does it, then the label */
static u32 *release(u32 *p, u32 event, u64 label, u32 v) {
  p = put(p, PKT(0x49, 7)); p = put(p, 0x0620e500u | event); p = put(p, 0x23010000u); p = put(p, (u32)label); p = put(p, (u32)(label >> 32)); p = put(p, v); p = put(p, 0); return put(p, 0);
}
static u32 *run(u32 *p, u64 code, u32 rsrc1, u64 table, u32 arg, u32 x, u32 y) {
  p = put(p, PKT(0x76, 3) | CS); p = put(p, 0x20c); p = put(p, (u32)(code >> 8)); p = put(p, (u32)(code >> 40));
  p = put(p, PKT(0x76, 3) | CS); p = put(p, 0x212); p = put(p, rsrc1); p = put(p, 3u << 1 | 1u << 7 | 1u << 8 | 1u << 11);
  p = put(p, PKT(0x76, 4) | CS); p = put(p, 0x240); p = put(p, (u32)table); p = put(p, (u32)(table >> 32)); p = put(p, arg);
  p = put(p, PKT(0x15, 4) | CS); p = put(p, x); p = put(p, y); p = put(p, 1); return put(p, 5);
}
static void picture(volatile u32 *t, const state5_t *s, u64 at) {
  u32 w = s->attr.width - 1, h = s->attr.height - 1;
  t[0] = (u32)(at >> 8); t[1] = (u32)(at >> 40) | (s->sdr ? 56u : 50u) << 20 | (w & 3) << 30; t[2] = w >> 2 | h << 14;
  t[3] = 0x91b00facu; t[4] = 0; t[5] = 0x700000u; t[6] = 0; t[7] = 0;                   /* 2D, blocks of 64 KB as the chip draws them, x y z w */
}

/* The list, from p on. At most LIST words. */
static u32 *between(u32 *p, const state5_t *s, u32 k, u32 v, u32 idx) {
  u64 tab = s->tail + k * 256, code = s->tail + G5_PROG, label = s->tail + G5_LABEL + k * 64; volatile u32 *t = (volatile u32 *)tab;
  u32 w = s->attr.width, h = s->attr.height, cw = ((w >> s->half) + 7) / 8, ch = ((h >> s->half) + 7) / 8, gx = (cw + 7) / 8, gy = (ch + 7) / 8; u64 room = s->tail + G5_ROOM;
  picture(t, s, s->buf[s->prev - 1]); picture(t + 8, s, s->buf[idx]); picture(t + 16, s, s->own[s->turn]);
  t[24] = (u32)room; t[25] = (u32)(room >> 32); t[26] = w; t[27] = h; t[28] = cw; t[29] = ch; t[30] = s->half; t[31] = 0;
  p = done(p); p = release(p, 0x14, label, v);                    /* the game's picture is finished and out of the caches of the colour units */
  p = put(p, PKT(0x3c, 6)); p = put(p, 3u | 1u << 4); p = put(p, (u32)label); p = put(p, (u32)(label >> 32)); p = put(p, v); p = put(p, 0xffffffffu); p = put(p, 10);
  p = put(p, PKT(0x58, 7)); p = put(p, 0); p = put(p, G5_LABEL >> 8); p = put(p, 0); p = put(p, (u32)(s->tail >> 8)); p = put(p, (u32)(s->tail >> 40)); p = put(p, 10); p = put(p, 0x53a1);      /* tables and programs, as the processor wrote them */
  p = put(p, PKT(0x76, 4) | CS); p = put(p, 0x207); p = put(p, 8); p = put(p, 8); p = put(p, 1);
  p = settle(run(p, code + FG5_SHRINK, FG5_SHRINK_R, tab, 0, gx, gy));
  p = settle(run(p, code + FG5_SEARCH, FG5_SEARCH_R, tab, 0, gx, gy));
  p = settle(run(p, code + FG5_AGREE, FG5_AGREE_R, tab, 3, gx, gy));                      /* from the first room to the second */
  p = settle(run(p, code + FG5_AGREE, FG5_AGREE_R, tab, 1 | 1 << 8, gx, gy));              /* and back */
  p = settle(run(p, code + FG5_AGREE, FG5_AGREE_R, tab, 1, gx, gy));
  p = settle(run(p, code + FG5_CUT, FG5_CUT_R, tab, 1 << 8, 1, 1));                          /* another scene? */
  p = done(run(p, code + FG5_BETWEEN, FG5_BETWEEN_R, tab, 1 << 8, (w + 7) / 8, (h + 7) / 8));
  return release(p, 0x28, label + 4, v);
}

/* Whether the words of a list look like one: four addresses close to each other. */
static int list_ok(const u64 *w) {
  for(int i = 0; i < 4; i++) if(w[i] < 0x10000 || w[i] >> 47 || w[i] & 3 || w[i] - w[0] + (64u << 20) > 128u << 20) return 0;
  return 1;
}
static u64 room_of(const u64 *w, u32 cur) {      /* up to the next of these addresses */
  u64 end = ~0ull; for(u32 i = 0; i < 4; i++) if(i != cur && w[i] >= w[cur] && w[i] < end) end = w[i];
  return end == ~0ull ? 0 : end - w[cur];
}

/* The system's own function shows where a list goes on: it is the only word that
 * moves when a flip is written. */
static void learn(state5_t *s, const u64 *was, const u64 *dcb) {
  u32 n = 0, at = 0; for(u32 i = 0; i < WORDS; i++) if(was[i] != dcb[i]) { n++; at = i; }
  u64 d = dcb[at] - was[at];
  if(n != 1 || at > 3 || !d || d > 1024 || d & 3) { s->sure = 0; return; }
  if(s->cur == at + 1 && s->flip == d) { if(s->sure < 1000) s->sure++; } else { s->cur = at + 1; s->flip = (u32)d; s->sure = 1; }
}

static void clock_tv(state5_t *s) {
  u64 v[16];
  if(s->calls++ & 15 || ((status_t)s->vblank)(s->handle, v)) return;
  u64 n = v[0] - s->vb_count, us = v[1] - s->vb_time;
  if(s->vb_time && us < 1000000) return;                           /* one more or less must not matter */
  s->hz = s->vb_time && us < 5000000 && n < 5000 ? (u32)(n * 10000000 / us) : 0; s->vb_count = v[0]; s->vb_time = v[1];
}

HOOK u64 flip(u64 *dcb, u32 handle, int idx, u32 mode, int64_t arg) {
  state5_t *s = self(); rec5_t *r = (rec5_t *)s->rec; setflip_t real = (setflip_t)s->setflip; u64 was[WORDS], st[16]; u32 why = W5_NONE;
  __atomic_fetch_add(&r->seen, 1, __ATOMIC_RELAXED);
  if(__atomic_exchange_n(&s->busy, 1, __ATOMIC_ACQUIRE)) return real(dcb, handle, idx, mode, arg);
  int ours = (int)handle == s->handle, list = (u64)dcb >= 0x10000 && !((u64)dcb >> 47) && !((u64)dcb & 7);
  if(list) for(int i = 0; i < WORDS; i++) was[i] = ((volatile u64 *)dcb)[i];
  if(ours) clock_tv(s);
  int same = ours && idx >= 0 && (u32)idx < s->num && s->buf[idx] && r->gen == s->gen && r->buf[idx] == s->buf[idx];
  if(!s->go || s->dead || s->magic != MAGIC5) why = W5_OFF;
  else if(!list || !list_ok(was)) why = W5_LIST;
  else if(!ours || mode != 1) why = W5_OUTPUT;                      /* 1: with the TV */
  else if(!same) why = W5_CHANGED;
  else if(!s->prev || s->prev - 1 == (u32)idx) why = W5_FIRST;
  else if(s->sure < 8) why = W5_LEARN;
  else if(room_of(was, s->cur - 1) < (LIST + 64) * 4 + 2 * (u64)s->flip) why = W5_ROOM;
  else if(s->hz < 580 || s->hz > 610) why = W5_HZ;
  else if(*(volatile u32 *)(s->tail + G5_LABEL + s->seq % RING5 * 64 + 4) != s->sent[s->seq % RING5]) why = W5_CHIP;     /* not done with the one before */
  else if(((status_t)s->status)(s->handle, st) || (u32)(st[6] >> 32) > 6 || (s->num > 2 && ((u32)(st[6] >> 32) > 2 || (u32)st[7] == FIRST5 + s->turn))) why = W5_QUEUE;      /* with two the game waits long enough by itself; with more ours may still show */
  if(!why) {
    u32 c = s->cur - 1, k = s->seq % RING5, v = s->seq + 1, *from = (u32 *)was[c], *p = between(from, s, k, v, (u32)idx);
    u32 pad = (0u - (u32)(p - from) - s->flip / 4) & 15;           /* with the flip a multiple of 16 words, so that the game's own end stays where it was */
    if(pad == 1) pad = 17;
    if(pad) { p = put(p, PKT(0x10, pad - 1)); for(u32 i = 1; i < pad; i++) p = put(p, 0); }
    __asm__ volatile("sfence" ::: "memory");
    s->words = (u32)(p - from); s->stood[s->turn] = s->prev - 1;
    dcb[c] = (u64)p;
    real(dcb, handle, FIRST5 + (int)s->turn, mode, s->arg);
    int moved = 0; for(u32 i = 0; i < WORDS; i++) moved |= ((volatile u64 *)dcb)[i] != (i == c ? (u64)p + s->flip : was[i]);
    if(!moved) { s->sent[k] = v; s->seq = v; s->turn ^= 1; s->made++; }
    else {
      s->dead = 1; why = W5_REFUSED;
      if(dcb[c] == (u64)p) dcb[c] = was[c];                         /* nothing was written: neither was our list */
    }
  }
  if(why) { s->left++; if(!s->dead || why == W5_REFUSED) s->why = why; }
  if(list) for(int i = 0; i < WORDS; i++) was[i] = ((volatile u64 *)dcb)[i];
  u64 ret = real(dcb, handle, idx, mode, arg);
  if(list) learn(s, was, dcb);
  if(ours) { s->prev = same ? (u32)idx + 1 : 0; s->arg = arg; }
  __atomic_store_n(&s->busy, 0, __ATOMIC_RELEASE);
  return ret;
}

/* In place of sceVideoOutGetFlipStatus: a game that looks which of its pictures
 * is on the TV does not know ours. It hears of the one before. */
HOOK int status(int handle, u64 *st) {
  state5_t *s = self(); int r = ((status_t)s->status)(handle, st); u32 now;
  if(!r && st && handle == s->handle && (now = (u32)st[7] - FIRST5) < 2) st[7] = (st[7] & ~0xffffffffull) | s->stood[now];
  return r;
}

/* Called once, on the game's own thread. All of it or nothing. */
HOOK u64 setup(void) {
  state5_t *s = self(); rec5_t *r = (rec5_t *)s->rec; int64_t phys = 0; u64 size = 0, at = 0, all = ((u64 (*)(void))s->dmem)(); int rc = S5_REG; pic5_t p[2];
  if(r->gen != s->gen) return S5_CHANGED;
  if(((int (*)(int64_t, int64_t, u64, int64_t *, u64 *))s->avail)(0, (int64_t)all, 0x200000, &phys, &size) || size < s->total + SPARE5) return S5_ROOM;
  if(((int (*)(int64_t, int64_t, u64, u64, int, int64_t *))s->alloc)(0, (int64_t)all, s->total, 0x200000, 3, &phys)) return S5_ALLOC;
  if(((int (*)(u64 *, u64, int, int, int64_t, u64))s->map)(&at, s->total, 0x33, 0, phys, 0x200000) || !at) rc = S5_MAP;
  else {
    s->own[0] = at; s->own[1] = at + s->shot; s->tail = at + 2 * s->shot;
    volatile u64 *w = (volatile u64 *)s->tail; const u64 *from = (const u64 *)((u64)s + B5_GPU);
    _Pragma("clang loop unroll(disable)") for(u32 i = 0; i < G5_ROOM / 8; i++) w[i] = i >= G5_PROG / 8 && i < G5_LABEL / 8 ? from[i - G5_PROG / 8] : 0;
    __asm__ volatile("sfence" ::: "memory");
    for(u32 i = 0; i < 2; i++) { p[i].data = s->own[i]; p[i].meta = p[i].rest[0] = p[i].rest[1] = 0; }
    if(((int (*)(int, int, int, const pic5_t *, int, const attr5_t *, int, void *))s->reg2)(s->handle, SET5, FIRST5, p, 2, &s->attr, s->category, 0) >= 0) { s->phys = (u64)phys; r->unreg = s->unreg; return S5_OK; }
    ((int (*)(u64, u64))s->unmap)(at, s->total);
  }
  ((int (*)(int64_t, u64))s->release)(phys, s->total);
  return (u64)rc;
}
