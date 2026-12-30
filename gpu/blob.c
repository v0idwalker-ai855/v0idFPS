/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs inside the game, in place of sceGnmSubmitAndFlipCommandBuffers: puts one
 * more command list between the game's picture and its way to the TV. That list
 * waits until the picture is drawn, copies it and writes it back sharper. If
 * wanted it also makes a picture between the last one and this one (fg.c), which
 * goes to the TV first.
 * No data of its own, no calls but the real function: it is copied into the
 * game as it is. Whatever looks unusual is passed on untouched. */
#include "blob.h"
#include "fg_regs.h"
typedef uint32_t u32; typedef uint64_t u64;
#define PKT(op, n) (0xc0000000u | (((n) - 1) & 0x3fff) << 16 | (op) << 8)
#define CS 2u                              /* this packet is about compute */

/* The game's fence is behind us already: it may write over its own while the chip is still busy with ours */
static u32 *keep(volatile u32 *to, const volatile u32 *from) { for(u32 i = 0; i < 64; i++) to[i] = from[i]; return (u32 *)to; }
static u64 tsc(void) { u32 a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return (u64)d << 32 | a; }
static u32 *put(u32 *p, u32 v) { *p = v; return p + 1; }

/* Until everything before is done, with the caches of the picture written out. */
static u32 *settle(u32 *p, u64 label, u32 v, u32 event) {
  p = put(p, PKT(0x47, 5));               /* EVENT_WRITE_EOP: caches out and empty, then the label */
  p = put(p, event | 5u << 8 | 1u << 15 | 1u << 16 | 1u << 17); p = put(p, (u32)label); p = put(p, (u32)(label >> 32) | 1u << 29); p = put(p, v); p = put(p, 0);
  p = put(p, PKT(0x3c, 6));               /* WAIT_REG_MEM: until the label is there */
  p = put(p, 3u | 1u << 4); p = put(p, (u32)label); p = put(p, (u32)(label >> 32)); p = put(p, v); p = put(p, 0xffffffffu); p = put(p, 10);
  p = put(p, PKT(0x58, 6));               /* ACQUIRE_MEM: nothing old in the caches of the programs */
  p = put(p, 1u << 18 | 1u << 22 | 1u << 23 | 1u << 27 | 1u << 29); p = put(p, 0xffffffffu); p = put(p, 0xff); p = put(p, 0); p = put(p, 0); p = put(p, 10);
  return p;
}

static u32 *run(u32 *p, u64 code, u32 rsrc1, const u32 *a, const u32 *b, u32 x, u32 y) {
  p = put(p, PKT(0x76, 3) | CS); p = put(p, 0x20c); p = put(p, (u32)(code >> 8)); p = put(p, (u32)(code >> 40));                   /* COMPUTE_PGM_LO, HI */
  p = put(p, PKT(0x76, 3) | CS); p = put(p, 0x212); p = put(p, rsrc1); p = put(p, 16u << 1 | 1u << 7 | 1u << 8 | 1u << 11);       /* RSRC1, 2: 16 words, group x and y, thread x and y */
  p = put(p, PKT(0x76, 4) | CS); p = put(p, 0x207); p = put(p, 8); p = put(p, 8); p = put(p, 1);                                     /* 8 x 8 x 1 threads */
  p = put(p, PKT(0x76, 17) | CS); p = put(p, 0x240);
  for(int i = 0; i < 8; i++) p = put(p, a[i]);
  for(int i = 0; i < 8; i++) p = put(p, b[i]);
  p = put(p, PKT(0x15, 4) | CS); p = put(p, x); p = put(p, y); p = put(p, 1); p = put(p, 1);                                          /* DISPATCH_DIRECT */
  p = put(p, PKT(0x46, 1)); p = put(p, 7u | 4u << 8);                                                                                   /* until the programs are done */
  return p;
}

/* the same for the programs of fg.c: where their table is, and a number */
static u32 *run_fg(u32 *p, u64 code, u32 rsrc1, u64 table, u32 arg, u32 x, u32 y) {
  p = put(p, PKT(0x76, 3) | CS); p = put(p, 0x20c); p = put(p, (u32)(code >> 8)); p = put(p, (u32)(code >> 40));
  p = put(p, PKT(0x76, 3) | CS); p = put(p, 0x212); p = put(p, rsrc1); p = put(p, 3u << 1 | 1u << 7 | 1u << 8 | 1u << 11);
  p = put(p, PKT(0x76, 4) | CS); p = put(p, 0x207); p = put(p, 8); p = put(p, 8); p = put(p, 1);
  p = put(p, PKT(0x76, 4) | CS); p = put(p, 0x240); p = put(p, (u32)table); p = put(p, (u32)(table >> 32)); p = put(p, arg);
  p = put(p, PKT(0x15, 4) | CS); p = put(p, x); p = put(p, y); p = put(p, 1); p = put(p, 5);                                        /* from group 0 on, whatever the game last did */
  p = put(p, PKT(0x46, 1)); p = put(p, 7u | 4u << 8);
  return p;
}

static void picture(u32 t[8], const state_t *s, u64 at, u32 fmt) {
  u32 pitch = s->attr.pitch;
  t[0] = (u32)(at >> 8); t[1] = (u32)(at >> 40) & 0x3f; t[1] |= fmt << 20;                               /* whole numbers 0..1 */
  t[2] = (s->attr.width - 1) | (s->attr.height - 1) << 14;
  t[3] = 4u | 5u << 3 | 6u << 6 | 7u << 9 | (s->attr.linear ? 8u : 10u) << 20 | 9u << 28;               /* x y z w; how it is laid out; 2D */
  t[4] = (pitch - 1) << 13; t[5] = 0; t[6] = s->alt ? 1u << 24 : 0; t[7] = 0;
}

/* The graphics chip writes down what time it is there (100 million a second) */
static u32 *stamp(u32 *p, u64 at) {
  p = put(p, PKT(0x47, 5)); p = put(p, 0x14u | 5u << 8); p = put(p, (u32)at); p = put(p, (u32)(at >> 32) | 3u << 29); p = put(p, 0); return put(p, 0);
}

/* The picture between "prev" and "idx", into one of our own */
static u32 *between(u32 *p, const state_t *s, fg_t *g, u32 n, u32 v, u32 idx, u32 fmt) {
  u32 *t = g->table[n], w = s->attr.width, h = s->attr.height, bw = (w + 15) / 16, bh = (h + 15) / 16, tx = (bw + 7) / 8, ty = (bh + 7) / 8;            /* blocks of 16 x 16; 64 of them at a time */
  u64 gpu = (u64)s + BLOB_GPU + GPU_FG, tab = (u64)t, label = (u64)&g->label[n * 8]; volatile u32 *vt = t;
  picture(t, s, s->buf[g->prev - 1], fmt); picture(t + 8, s, s->buf[idx], fmt); picture(t + 16, s, g->buf[g->turn], fmt);
  t[24] = (u32)g->mem; t[25] = (u32)(g->mem >> 32) & 0xffff; t[26] = (bw * 23 + 2) * bh * 4 + 1616; t[27] = 4u | 5u << 3 | 6u << 6 | 7u << 9 | 7u << 12 | 4u << 15;         /* plain memory */
  vt[28] = w; vt[29] = h; vt[30] = bw; vt[31] = bh;
  p = stamp(p, (u64)&g->time[0]);
  if(g->shown) {                          /* not before the last one in there has left the TV: the system sets its note to 0 then. What sceGnmInsertWaitFlipDone writes */
    u64 l = g->shown + 8ull * (g->first + g->turn);
    p = put(p, PKT(0x3c, 6)); p = put(p, 3u | 1u << 4); p = put(p, (u32)l); p = put(p, (u32)(l >> 32)); p = put(p, 0); p = put(p, 0xffffffffu); p = put(p, 10);
  }
  p = put(p, PKT(0x46, 1)); p = put(p, 7u | 4u << 8);
  p = settle(p, label, v, 0x14); p = stamp(p, (u64)&g->time[1]);
  p = run_fg(p, gpu + FG_SHRINK, FG_SHRINK_R, tab, 0, tx, ty); p = settle(p, label + 28, ~v, 0x14); p = stamp(p, (u64)&g->time[2]);         /* this label is used twice, so not the same number */
  p = run_fg(p, gpu + FG_SWEEP, FG_SWEEP_R, tab, 0, 8, 1); p = settle(p, label + 4, v, 0x14); p = stamp(p, (u64)&g->time[3]);
  p = run_fg(p, gpu + FG_COARSE, FG_COARSE_R, tab, 0, tx, ty); p = settle(p, label + 8, v, 0x14); p = stamp(p, (u64)&g->time[4]);
  p = run_fg(p, gpu + FG_OWN, FG_OWN_R, tab, 0, tx, ty); p = run_fg(p, gpu + FG_WORLD, FG_WORLD_R, tab, 0, tx, ty);                         /* these two do not read what the other writes */
  p = settle(p, label + 12, v, 0x14); p = stamp(p, (u64)&g->time[5]);
  p = run_fg(p, gpu + FG_CAMERA, FG_CAMERA_R, tab, 0, 1, 1); p = run_fg(p, gpu + FG_SHARE, FG_SHARE_R, tab, 0, tx, ty); p = settle(p, label + 16, v, 0x14); p = stamp(p, (u64)&g->time[6]);
  p = run_fg(p, gpu + FG_CLOSER, FG_CLOSER_R, tab, 0, tx, ty); p = settle(p, label + 20, v, 0x14); p = stamp(p, (u64)&g->time[7]);
  p = run_fg(p, gpu + FG_CUT, FG_CUT_R, tab, 0, 1, 1);
  p = run_fg(p, gpu + FG_APART, FG_APART_R, tab, 0, (bw + 3) / 4, (bh + 3) / 4);                                              /* nor these three */
  p = settle(p, label + 28, v, 0x14); p = stamp(p, (u64)&g->time[8]);
  p = run_fg(p, gpu + FG_BETWEEN, FG_BETWEEN_R, tab, 0, (w + 7) / 8, (h + 7) / 8); p = settle(p, label + 24, v, 0x14); p = stamp(p, (u64)&g->time[9]);
  return p;
}

static __attribute__((noinline)) int work(u32 count, u32 **dcb, u32 *dsz, u32 **ccb, u32 *csz, u32 handle, u32 idx, u32 mode, u64 arg) {
  u64 here; __asm__("lea 0(%%rip), %0" : "=r"(here));
  state_t *s = (state_t *)((here & ~0x3fffull) - BLOB_CODE);
  int (*real)(u32, u32 **, u32 *, u32 **, u32 *, u32, u32, u32, u64) = (int (*)(u32, u32 **, u32 *, u32 **, u32 *, u32, u32, u32, u64))s->submit;
  u32 why = 0, fmt = (s->attr.format & 0xff000000u) == 0x80000000u ? 10 : (s->attr.format & 0xff000000u) == 0x88000000u ? 9 : 0;
  u32 some = count && dcb && dsz, *last = some ? dcb[count - 1] : 0, size = some ? dsz[count - 1] : 0;
  fg_t *g = (fg_t *)((u64)s + BLOB_FG); int sharp = s->on != 0, gen = g->go != 0;
  if(s->magic == BLOB_MAGIC) g->handle = handle;
  if((!sharp && !gen) || s->magic != BLOB_MAGIC) why = 1;
  else if(!count || count > 12) why = 2;
  else if(idx >= s->nbuf || idx >= 16 || !s->buf[idx] || !s->rec || ((volatile rec_t *)s->rec)->set != 1 || ((volatile rec_t *)s->rec)->buf[idx] != s->buf[idx]) why = 3;
  else if(!fmt || (sharp && !s->tmp) || !s->attr.width || !s->attr.height || s->attr.pitch < s->attr.width) why = 4;
  else if(size < 256 || (size & 3) || last[size / 4 - 64] != 0xc03e1000u) why = 5;                       /* the system's own place for the way to the TV */
  else if(size == 256 && csz && csz[count - 1]) why = 5;
  if(!why && sharp) {
    u32 old = ((volatile u32 *)s->label)[(s->seq + 1) % RING * 4], due = s->seq + 1 >= RING ? s->seq + 2 - RING : 0;       /* the list after it has begun */
    if((int)(old - due) < 0) why = 6;                    /* the graphics chip is not done with this list yet */
  }
  if(gen) {
    u32 k = (g->seq + 1) % FG_RING, due = g->seq + 1 >= FG_RING ? g->seq + 2 - FG_RING : 0;
    u64 st[16]; for(u32 i = 0; i < 16; i++) ((volatile u64 *)st)[i] = 0;
    if(!why && handle != g->mine) { gen = 0; g->why = 12; }          /* another video output: nobody would ever take ours off the TV */
    else if(!why && (g->owed || !g->status || ((int (*)(u32, u64 *))g->status)(handle, st) || (u32)st[6] + (u32)(st[6] >> 32) > FG_QUEUE)) { gen = 0; g->why = 13; }
    else if(why || !g->prev || g->prev - 1 == idx || g->prev > s->nbuf || ((volatile rec_t *)s->rec)->buf[g->prev - 1] != s->buf[g->prev - 1]) { gen = 0; g->why = why ? why : 7; }     /* nothing to go in between yet */
    else if((int)(((volatile u32 *)g->label)[k * 8] - due) < 0) { gen = 0; g->why = 6; }
    else {
      volatile u64 *c = g->time; u64 a = c[0], b = c[1];         /* of the last one that was made, or of two in a row: then it is not taken */
      if(b > a && b - a > FG_LATE && b - a < 10 * FG_LATE && g->seq - g->rest >= FG_REST) { gen = 0; g->rest = g->seq; g->skipped++; g->why = 11; }
    }
    if(!gen) g->left++;
  }
  if(why || (!sharp && !gen)) {
    s->passed++; s->why = why; g->prev = why == 0 || why == 6 ? idx + 1 : 0; g->arg = arg;
    int r = real(count, dcb, dsz, ccb, csz, handle, idx, mode, arg);
    if(r) g->prev = 0; else if(handle == g->mine) g->owed = 0;
    return r;
  }

  u32 *d[18], ds[18], *c[18], cs[18], k = 0, v = 0;
  for(u32 i = 0; i < count; i++, k++) { d[k] = dcb[i]; ds[k] = dsz[i]; c[k] = ccb ? ccb[i] : 0; cs[k] = csz ? csz[i] : 0; }
  if(size == 256) k--; else ds[k - 1] = size - 256;
  u32 *cl = ccb ? ccb[count - 1] : 0, cls = csz ? csz[count - 1] : 0;
  if(sharp) {
    u32 n = s->seq++ % RING, *p = s->cmd[n], *from = p, disp[8], tmp[8]; v = s->seq;
    u64 label = (u64)&s->label[n * 4], gpu = (u64)s + BLOB_GPU;
    u32 gx = (s->attr.width + 7) / 8, gy = (s->attr.height + 7) / 8;
    picture(disp, s, s->buf[idx], fmt); picture(tmp, s, s->tmp, fmt);
    p = put(p, PKT(0x46, 1)); p = put(p, 7u | 4u << 8);
    p = settle(p, label, v, 0x14);
    /* RSRC1: registers in blocks of 4 and 8, float mode, dx10 clamp */
    p = run(p, gpu + GPU_COPY, (6 + 3) / 4 - 1 | (24 / 8 - 1) << 6 | 0xc0u << 12 | 1u << 21, disp, tmp, gx, gy);
    p = settle(p, label + 4, v, 0x14);
    p = run(p, gpu + GPU_SHARP, (28 + 3) / 4 - 1 | (24 / 8 - 1) << 6 | 0xc0u << 12 | 1u << 21, tmp, disp, gx, gy);
    p = settle(p, label + 8, v, 0x14);
    while((p - from) & 15) p = put(p, 0x80000000u);                /* filler */
    d[k] = from; ds[k] = (u32)(p - from) * 4; c[k] = 0; cs[k] = 0; k++;
  }
  u32 *way = last + size / 4 - 64; int r;
  if(sharp) way = keep(  /* that list has 144 words */ s->cmd[(v - 1) % RING] + 192, way);
  if(gen) {
    /* first the one in between with a way of its own, then the game's, right behind it */
    u32 n = g->seq++ % FG_RING, w = g->seq, *from = g->cmd[n], *p = between(from, s, g, n, w, idx, fmt); volatile u32 *f = g->flip[n];
    while((p - from) & 15) p = put(p, 0x80000000u);
    for(u32 i = 0; i < 64; i++) f[i] = 0;
    f[0] = 0xc03e1000u; f[1] = 0x68750777u;                       /* the plain kind: tells nobody */
    d[k] = from; ds[k] = (u32)(p - from) * 4; c[k] = 0; cs[k] = 0; k++;
    d[k] = g->flip[n]; ds[k] = 256; c[k] = 0; cs[k] = 0; k++;
    r = ((__typeof__(real))g->raw)(k, d, ds, ccb ? c : 0, csz ? cs : 0, handle, g->first + g->turn, 1, g->arg);          /* 1 = each waits for the TV, or the first would never be seen */
    if(!r) {
      if(!g->one) g->turn ^= 1;
      g->owed = 1;
      g->made++; if(sharp) s->done++;
      g->prev = idx + 1; g->arg = arg;
      u32 *one = keep(g->way[n], way), *oc = size == 256 ? cl : 0, len = 256, ocs = size == 256 ? cls : 0;
      r = real(1, &one, &len, ccb ? &oc : 0, csz ? &ocs : 0, handle, idx, 1, arg);
      for(u32 i = 0; i < 40 && ((u32)r == 0x80d11081u || (u32)r == 0x80290012u); i++) {
        u64 from = tsc(); while(tsc() - from < 8000000) __asm__ volatile("pause");
        r = ((__typeof__(real))g->raw)(1, &one, &len, ccb ? &oc : 0, csz ? &ocs : 0, handle, idx, 1, arg);
      }
      if(r) g->prev = 0; else g->owed = 0;          /* ours would stay on the TV: nothing waits for it before one of the game's has taken it off */
      return r;
    }
    g->seq--; k -= 2;                       /* not taken: this one as it would have been, and never again unless there were only too many waiting */
    if((u32)r != 0x80d11081u) { g->go = 0; g->why = 8; } else g->why = 9;
  }
  g->prev = idx + 1; g->arg = arg;
  d[k] = way; ds[k] = 256; c[k] = size == 256 ? cl : 0; cs[k] = size == 256 ? cls : 0; k++;
  if(sharp) s->done++;
  r = real(k, d, ds, ccb ? c : 0, csz ? cs : 0, handle, idx, mode, arg);
  if(r) g->prev = 0; else if(handle == g->mine) g->owed = 0;
  if(r && sharp) { s->seq = v - 1; s->done--; }                         /* not taken: this list never ran */
  return r;
}

__attribute__((section(".text.entry"), used))
int submit(u32 count, u32 **dcb, u32 *dsz, u32 **ccb, u32 *csz, u32 handle, u32 idx, u32 mode, u64 arg) {
  u64 here; __asm__("lea 0(%%rip), %0" : "=r"(here));
  state_t *s = (state_t *)((here & ~0x3fffull) - BLOB_CODE);
  if(__atomic_exchange_n(&s->busy, 1, __ATOMIC_ACQUIRE)) return ((int (*)(u32, u32 **, u32 *, u32 **, u32 *, u32, u32, u32, u64))s->submit)(count, dcb, dsz, ccb, csz, handle, idx, mode, arg);
  int r = work(count, dcb, dsz, ccb, csz, handle, idx, mode, arg);
  __atomic_store_n(&s->busy, 0, __ATOMIC_RELEASE); return r;
}
