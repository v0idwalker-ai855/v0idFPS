/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs inside a PS5 game, in place of sceAgcDcbSetFlip: the game writes "show
 * this picture" at the end of its list of commands for the graphics chip. In
 * front of that go the commands that make a picture between the last one and
 * this one (fg5.c), and the same "show" for it. The chip and the video output do
 * the rest, one after the other: nobody waits here, and no thread is needed.
 * No data of its own, no calls but the real functions. Whatever looks unusual is
 * passed on untouched, and what did not go as it should is not tried again.
 * The packets, the description of a picture and the way own pictures are made
 * known follow ViceTuner's fg_runtime.c by HSgod (GPL-3.0). With one picture of
 * our own, the wait until it has left the TV; showing the game's twice when there
 * is none; and holding the game by its queue and by time while its limit is off:
 * as LPZ-Framegen does it in its blob.c, by LPZ (GPL-3.0). */
#include "blob5.h"
#include "fg5_regs.h"
typedef uint32_t u32; typedef uint64_t u64;
__asm__(".section .text.entry,\"ax\",@progbits\n jmp flip\n .p2align 4\n jmp status\n .p2align 4\n jmp setup\n .previous\n");
#define HOOK __attribute__((used, visibility("hidden")))
#define PKT(op, n) (0xc0000000u | (((n) - 1) & 0x3fff) << 16 | (op) << 8)
#define CS 2u                              /* this packet is about compute */
#define WORDS 7                            /* of the game's note about its list that are looked at, 8 bytes each */
#define LIST 320                           /* words our list may have at most; it has 226, 16 more with the clock, and a filler */
typedef u64 (*setflip_t)(u64 *, u32, int, u32, int64_t);
typedef int (*status_t)(int, u64 *);
typedef int (*rate_t)(int, int);
typedef u32 (*safe_t)(u32 **, u32, u32, u32, int);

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
/* the same, but what is written is the chip's own clock */
static u32 *tick(u32 *p, u64 at) { u32 *q = release(p, 0x28, at, 0); *(volatile u32 *)(p + 2) = 0x63010000u; return q; }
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
  u32 l = s->level < LEVELS5 ? s->level : LEVELS5 - 1, half = half5(l, s->attr.width), w = s->attr.width, h = s->attr.height, cw = ((w >> half) + 7) / 8, ch = ((h >> half) + 7) / 8, gx = (cw + 7) / 8, gy = (ch + 7) / 8; u64 room = s->tail + G5_ROOM;
  picture(t, s, s->buf[s->prev - 1]); picture(t + 8, s, s->buf[idx]); picture(t + 16, s, s->own[s->turn]);
  t[24] = (u32)room; t[25] = (u32)(room >> 32); t[26] = w; t[27] = h; t[28] = cw; t[29] = ch; t[30] = half; t[31] = 0;
  p = done(p); p = release(p, 0x14, label, v);                    /* the game's picture is finished and out of the caches of the colour units */
  p = put(p, PKT(0x3c, 6)); p = put(p, 3u | 1u << 4); p = put(p, (u32)label); p = put(p, (u32)(label >> 32)); p = put(p, v); p = put(p, 0xffffffffu); p = put(p, 10);
  p = put(p, PKT(0x58, 7)); p = put(p, 0); p = put(p, G5_LABEL >> 8); p = put(p, 0); p = put(p, (u32)(s->tail >> 8)); p = put(p, (u32)(s->tail >> 40)); p = put(p, 10); p = put(p, 0x53a1);      /* tables and programs, as the processor wrote them */
  if(s->stamp) p = tick(p, label + G5_TICKS);
  p = put(p, PKT(0x76, 4) | CS); p = put(p, 0x207); p = put(p, 8); p = put(p, 8); p = put(p, 1);
  p = settle(run(p, code + FG5_SHRINK, FG5_SHRINK_R, tab, 0, gx, gy));
  p = settle(run(p, code + FG5_SEARCH, FG5_SEARCH_R, tab, 0, gx, gy));
  p = settle(run(p, code + FG5_AGREE, FG5_AGREE_R, tab, 3, gx, gy));                      /* from the first room to the second */
  p = settle(run(p, code + FG5_AGREE, FG5_AGREE_R, tab, 1 | 1 << 8, gx, gy));              /* and back */
  if(l) {                                                         /* lighter: asked around once less, made exact, then four pixels at a time */
    p = run(p, code + FG5_CUT, FG5_CUT_R, tab, 0, 1, 1);      /* these two do not touch each other's */
    p = settle(run(p, code + FG5_EXACT, FG5_EXACT_R, tab, 0, gx, gy));
    p = done(run(p, code + FG5_QUAD, FG5_QUAD_R, tab, (l == 1) | 1 << 8, (w + 15) / 16, (h + 15) / 16));
    if(s->stamp) p = tick(p, label + G5_TICKS + 8);
    return release(p, 0x28, label + 4, v);
  }
  p = settle(run(p, code + FG5_AGREE, FG5_AGREE_R, tab, 1, gx, gy));
  p = settle(run(p, code + FG5_CUT, FG5_CUT_R, tab, 1 << 8, 1, 1));                          /* another scene? */
  p = done(run(p, code + FG5_BETWEEN, FG5_BETWEEN_R, tab, 1 << 8, (w + 7) / 8, (h + 7) / 8));
  if(s->stamp) p = tick(p, label + G5_TICKS + 8);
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

/* The limit of a game that goes too fast without it. It is off only from one of
 * ours to the next: then every picture of the game takes two of the TV anyway. */
static void give_back(state5_t *s) { ((rate_t)s->setrate)(s->handle, (int)s->own_rate); s->lifted = 0; }
static void wishes(state5_t *s) {
  volatile u32 *n = (volatile u32 *)s->note;
  if(!n || !n[2] || (int)n[0] != s->handle) return;
  if(n[2] == 1 || !s->known) {                                    /* it has asked (again): menus and films do */
    n[2] = 2; s->own_rate = n[1]; s->known = 1;
    if(s->lifted && (!s->own_rate || ((rate_t)s->setrate)(s->handle, 0))) s->lifted = 0;
  }
  if(!s->limit) s->lifted = 0;                                     /* its owner wants it without */
}
/* Without its limit the game must not run ahead: not while three wait for the TV
 * and not before its time. On its own thread, and never for long. */
static void hold(state5_t *s) {
  u64 st[16], from = ((u64 (*)(void))s->clock)(), now = from, least = (s->own_rate > 3 ? 4 : s->own_rate + 1) * 16683ull - FLOOR5; u32 i = 0;
  for(; i < 100; i++) {
    now = ((u64 (*)(void))s->clock)();
    if(now - from >= HELD5 || ((status_t)s->status)(s->handle, st) || ((u32)(st[6] >> 32) <= 3 && now - s->since >= least)) break;
    ((int (*)(u32))s->sleep)(500);
  }
  s->since = now; s->held += i > 0;
}

/* What the system lets the chip wait for until our picture has left the TV: only
 * a wait for one value in memory is taken, and the host looks at that value while
 * our picture is certainly gone. If it is not there then, no chip ever waits. */
static int look_at_wait(state5_t *s) {
  u32 w[WAIT5], *q = w; volatile u32 *z = w; for(u32 i = 0; i < WAIT5; i++) z[i] = 0;
  if(((safe_t)s->safe)(&q, WAIT5, 0, (u32)s->handle, FIRST5) || q != w + WAIT5) return 0;
  s->lab_at = 0;
  for(u32 i = 0; i < WAIT5;) {
    u32 h = z[i], n = (h >> 16 & 0x3fff) + 2, op = h >> 8 & 255;
    if(!h || h == 0x80000000u || h == 0xffff1000u) { i++; continue; }                       /* filler */
    if(h >> 30 != 3 || i + n > WAIT5) return 0;
    if(op == 0x3c || op == 0x93) {                                 /* WAIT_REG_MEM, and the one for 8 bytes */
      if(s->lab_at || (z[i + 1] & 0x17) != 0x13 || n != (op == 0x3c ? 7u : 9u)) return 0;      /* one only: memory, equal */
      s->lab_wide = op == 0x93; s->lab_at = z[i + 2] | (u64)z[i + 3] << 32;
      if(op == 0x3c) { s->lab_ref = z[i + 4]; s->lab_mask = z[i + 5]; } else { s->lab_ref = z[i + 4] | (u64)z[i + 5] << 32; s->lab_mask = z[i + 6] | (u64)z[i + 7] << 32; }
    } else if(op != 0x10) return 0;
    i += n;
  }
  return s->lab_at >= 0x10000 && !(s->lab_at >> 47) && !(s->lab_at & 3);
}
/* Whether a list of ours may wait for our one picture. 0 = yes. */
static u32 proven(state5_t *s, const u64 *st) {
  if(!s->one || s->proof == PROOF_OK || s->proof == PROOF_NONE) return 0;
  if(s->proof == PROOF_MADE && st[0] - s->shown >= 8 && (u32)st[7] != FIRST5) {       /* that many later it is long gone, no other was made */
    if(!look_at_wait(s)) { s->dead = 1; return W5_REFUSED; }
    s->proof = PROOF_LOOK;
  }
  return W5_PROOF;
}

HOOK u64 flip(u64 *dcb, u32 handle, int idx, u32 mode, int64_t arg) {
  state5_t *s = self(); rec5_t *r = (rec5_t *)s->rec; setflip_t real = (setflip_t)s->setflip; u64 was[WORDS], st[16]; u32 why = W5_NONE, as = mode == 2 || mode == 3 || mode == 6 ? 1 : mode;      /* those do not wait for the TV: with one of ours in front they do */
  __atomic_fetch_add(&r->seen, 1, __ATOMIC_RELAXED);
  if(__atomic_exchange_n(&s->busy, 1, __ATOMIC_ACQUIRE)) return real(dcb, handle, idx, mode, arg);
  int ours = (int)handle == s->handle, list = (u64)dcb >= 0x10000 && !((u64)dcb >> 47) && !((u64)dcb & 7);
  if(list) for(int i = 0; i < WORDS; i++) was[i] = ((volatile u64 *)dcb)[i];
  if(ours) { clock_tv(s); wishes(s); if(s->lifted && s->go) hold(s); }
  int same = ours && idx >= 0 && (u32)idx < s->num && s->buf[idx] && r->gen == s->gen && r->buf[idx] == s->buf[idx];
  if(!s->go || s->dead || s->magic != MAGIC5) why = W5_OFF;
  else if(!list || !list_ok(was)) why = W5_LIST;
  else if(!ours || as != 1) why = W5_OUTPUT;                      /* 1: with the TV */
  else if(!same) why = W5_CHANGED;
  else if(!s->prev || s->prev - 1 == (u32)idx) why = W5_FIRST;
  else if(s->sure < 8) why = W5_LEARN;
  else if(room_of(was, s->cur - 1) < (LIST + WAIT5 + 64) * 4 + 2 * (u64)s->flip) why = W5_ROOM;
  else if(s->hz < 580 || s->hz > 610) why = W5_HZ;
  else if(*(volatile u32 *)(s->tail + G5_LABEL + s->seq % RING5 * 64 + 4) != s->sent[s->seq % RING5]) why = W5_CHIP;     /* not done with the one before */
  else if(((status_t)s->status)(s->handle, st) || (u32)(st[6] >> 32) > 6 || (s->num > 2 && ((u32)(st[6] >> 32) > 2 || (!s->one && (u32)st[7] == FIRST5 + s->turn)))) why = W5_QUEUE;      /* with two the game waits long enough by itself; with more ours may still show */
  else if((why = proven(s, st))) ;
  else if(s->limit && !s->lifted) {
    if(!s->known) why = W5_LIMIT;
    else if(s->own_rate) { if(((rate_t)s->setrate)(s->handle, 0)) why = W5_LIMIT; else { s->lifted = 1; s->since = ((u64 (*)(void))s->clock)(); } }
  }
  if(!why) {
    u32 c = s->cur - 1, k = s->seq % RING5, v = s->seq + 1, *from = (u32 *)was[c], *p = from;
    if(s->one && s->proof == PROOF_OK) {                          /* not into ours before it has left the TV. The game's that takes it off was written right behind it, so it is there whenever ours is */
      for(u32 i = 0; i < WAIT5; i++) put(from + i, 0);
      if(((safe_t)s->safe)(&p, WAIT5, 0, handle, FIRST5) || p != from + WAIT5) { s->dead = 1; why = W5_REFUSED; }
    }
    if(!why) {
    p = between(p, s, k, v, (u32)idx);
    u32 pad = (0u - (u32)(p - from) - s->flip / 4) & 15;           /* with the flip a multiple of 16 words, so that the game's own end stays where it was */
    if(pad == 1) pad = 17;
    if(pad) { p = put(p, PKT(0x10, pad - 1)); for(u32 i = 1; i < pad; i++) p = put(p, 0); }
    __asm__ volatile("sfence" ::: "memory");
    s->words = (u32)(p - from); s->stood[s->turn] = s->prev - 1; u32 o = s->nled & 3; s->led[o].before = s->arg; s->led[o].arg = (u64)arg; s->led[o].idx = (u32)idx; s->led[o].turn = s->turn; __atomic_store_n(&s->nled, s->nled + 1, __ATOMIC_RELEASE);
    dcb[c] = (u64)p;
    real(dcb, handle, FIRST5 + (int)s->turn, as, s->arg); mode = as;
    int moved = 0; for(u32 i = 0; i < WORDS; i++) moved |= ((volatile u64 *)dcb)[i] != (i == c ? (u64)p + s->flip : was[i]);
    if(!moved) { s->sent[k] = v; s->seq = v; if(!s->one) s->turn ^= 1; s->made++; if(s->proof == PROOF_NONE) { s->proof = PROOF_MADE; s->shown = st[0]; } }
    else {
      s->dead = 1; why = W5_REFUSED;
      if(dcb[c] == (u64)p) dcb[c] = was[c];                         /* nothing was written: neither was our list */
    }
    }
  }
  if(why && s->lifted) {
    int soon = why == W5_FIRST || why == W5_CHIP || why == W5_LEARN || why == W5_QUEUE || why == W5_PROOF;
    if(!soon) give_back(s);
    else if(why != W5_QUEUE && same && s->cur && room_of(was, s->cur - 1) >= 3 * (u64)s->flip + 256) { real(dcb, handle, idx, as, arg); mode = as; s->twice++; }       /* the game's own takes both places */
  }
  if(why) { s->left++; if(!s->dead || why == W5_REFUSED) s->why = why; }
  if(list) for(int i = 0; i < WORDS; i++) was[i] = ((volatile u64 *)dcb)[i];
  u64 ret = real(dcb, handle, idx, mode, arg);
  if(!why && ((volatile u64 *)dcb)[s->cur - 1] != was[s->cur - 1] + s->flip) s->dead = 1;      /* the game's did not go in behind ours: nobody waits for that one */
  if(list) learn(s, was, dcb);
  if(ours) { s->prev = same ? (u32)idx + 1 : 0; s->arg = arg; }
  __atomic_store_n(&s->busy, 0, __ATOMIC_RELEASE);
  return ret;
}

/* In place of sceVideoOutGetFlipStatus: a game that looks which of its pictures
 * is on the TV does not know ours. While ours shows, the one before has left the
 * TV and the one behind it waits for its place: the game hears that this one is
 * there already. That is as early as it would be without ours. If it only heard of
 * it once it is, a game that waits for that would lose one of the TV's pictures
 * each time, and go at 20 instead of 30. Not clear which one that is: the one before. */
HOOK int status(int handle, u64 *st) {
  state5_t *s = self(); int r = ((status_t)s->status)(handle, st); u32 now;
  if(!r && st && handle == s->handle && (now = (u32)st[7] - FIRST5) < 2) {
    u32 n = __atomic_load_n(&s->nled, __ATOMIC_ACQUIRE), hit = 0, at = 0;
    for(u32 i = 0; i < (s->one ? 3u : 2u) && i < n; i++) { u32 o = (n - 1 - i) & 3; if(s->led[o].turn == now && s->led[o].before == st[3]) { hit++; at = o; } }
    if(hit == 1 && st[6] >> 32) { st[7] = (st[7] & ~0xffffffffull) | s->led[at].idx; st[3] = s->led[at].arg; st[6] -= 1ull << 32; }
    else st[7] = (st[7] & ~0xffffffffull) | s->stood[now];
  }
  return r;
}

/* A piece from the system: from everywhere, or as the game's own "main" memory. */
static int piece(state5_t *s, u64 all, u64 n, int64_t *phys) {
  int r = ((int (*)(int64_t, int64_t, u64, u64, int, int64_t *))s->alloc)(0, (int64_t)all, n, 0x200000, 3, phys);
  if(r && s->maind) r = ((int (*)(u64, u64, int, int64_t *))s->maind)(n, 0x200000, 3, phys);
  s->rc = r; return r;
}
/* sceKernelAvailableDirectMemorySize fails on some threads although there is
 * memory (ps5-vicefx, reghook.c). Then the only way to know is to take what we
 * want and what must be left in one piece, and to give it back at once. */
static int fits(state5_t *s, u64 all, u64 n) { int64_t phys = 0; if(piece(s, all, n, &phys)) return 0; ((int (*)(int64_t, u64))s->release)(phys, n); return 1; }
static int try_sizes(state5_t *s, u64 all) {
  if(fits(s, all, s->total2 + s->spare2)) { s->one = 0; s->total = s->total2; s->shot = s->shot2; return 1; }
  if(s->safe && fits(s, all, s->total1 + s->spare1)) { s->one = 1; s->total = s->total1; s->shot = s->shot1; return 1; }
  for(u32 m = 128; m >= 2 && !s->best; m -= m > 32 ? 16 : m > 8 ? 4 : 2) if(fits(s, all, (u64)m << 20)) s->best = m;       /* for the log */
  return 0;
}

/* Called once, on the game's own thread. All of it or nothing. */
HOOK u64 setup(void) {
  state5_t *s = self(); rec5_t *r = (rec5_t *)s->rec; int64_t phys = 0; u64 size = 0, at = 0, all = ((u64 (*)(void))s->dmem)(); int rc = S5_REG; pic5_t p[2];
  if(r->gen != s->gen) return S5_CHANGED;
  if(s->probe) { if(!try_sizes(s, all)) return S5_ROOM; }
  else if(((int (*)(int64_t, int64_t, u64, int64_t *, u64 *))s->avail)(0, (int64_t)all, 0x200000, &phys, &size) || size < s->total + s->spare) return S5_ROOM;
  if(piece(s, all, s->total, &phys)) return S5_ALLOC;
  if(((int (*)(u64 *, u64, int, int, int64_t, u64))s->map)(&at, s->total, 0x33, 0, phys, 0x200000) || !at) rc = S5_MAP;
  else {
    s->own[0] = at; s->own[1] = s->one ? at : at + s->shot; s->tail = at + (s->one ? 1 : 2) * s->shot;
    volatile u64 *w = (volatile u64 *)s->tail; const u64 *from = (const u64 *)((u64)s + B5_GPU);
    _Pragma("clang loop unroll(disable)") for(u32 i = 0; i < G5_ROOM / 8; i++) w[i] = i >= G5_PROG / 8 && i < G5_LABEL / 8 ? from[i - G5_PROG / 8] : 0;
    __asm__ volatile("sfence" ::: "memory");
    for(u32 i = 0; i < 2; i++) { p[i].data = s->own[i]; p[i].meta = p[i].rest[0] = p[i].rest[1] = 0; }
    if(((int (*)(int, int, int, const pic5_t *, int, const attr5_t *, int, void *))s->reg2)(s->handle, SET5, FIRST5, p, s->one ? 1 : 2, &s->attr, s->category, 0) >= 0) { s->phys = (u64)phys; r->unreg = s->unreg; return S5_OK; }
    ((int (*)(u64, u64))s->unmap)(at, s->total);
  }
  ((int (*)(int64_t, u64))s->release)(phys, s->total);
  return (u64)rc;
}
