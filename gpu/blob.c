/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs inside the game, in place of sceGnmSubmitAndFlipCommandBuffers: puts one
 * more command list between the game's picture and its way to the TV. That list
 * waits until the picture is drawn, copies it and writes it back sharper.
 * No data of its own, no calls but the real function: it is copied into the
 * game as it is. Whatever looks unusual is passed on untouched. */
#include "blob.h"
typedef uint32_t u32; typedef uint64_t u64;
#define PKT(op, n) (0xc0000000u | (((n) - 1) & 0x3fff) << 16 | (op) << 8)
#define CS 2u                              /* this packet is about compute */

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

static void picture(u32 t[8], const state_t *s, u64 at, u32 fmt) {
  u32 pitch = s->attr.pitch;
  t[0] = (u32)(at >> 8); t[1] = (u32)(at >> 40) & 0x3f; t[1] |= fmt << 20;                               /* whole numbers 0..1 */
  t[2] = (s->attr.width - 1) | (s->attr.height - 1) << 14;
  t[3] = 4u | 5u << 3 | 6u << 6 | 7u << 9 | (s->attr.linear ? 8u : 10u) << 20 | 9u << 28;               /* x y z w; how it is laid out; 2D */
  t[4] = (pitch - 1) << 13; t[5] = 0; t[6] = s->alt ? 1u << 24 : 0; t[7] = 0;
}

__attribute__((section(".text.entry"), used))
int submit(u32 count, u32 **dcb, u32 *dsz, u32 **ccb, u32 *csz, u32 handle, u32 idx, u32 mode, u64 arg) {
  u64 here; __asm__("lea 0(%%rip), %0" : "=r"(here));
  state_t *s = (state_t *)((here & ~0x3fffull) - BLOB_CODE);
  int (*real)(u32, u32 **, u32 *, u32 **, u32 *, u32, u32, u32, u64) = (int (*)(u32, u32 **, u32 *, u32 **, u32 *, u32, u32, u32, u64))s->submit;
  u32 why = 0, fmt = (s->attr.format & 0xff000000u) == 0x80000000u ? 10 : (s->attr.format & 0xff000000u) == 0x88000000u ? 9 : 0;
  u32 some = count && dcb && dsz, *last = some ? dcb[count - 1] : 0, size = some ? dsz[count - 1] : 0;
  if(!s->on || s->magic != BLOB_MAGIC) why = 1;
  else if(!count || count > 12) why = 2;
  else if(idx >= s->nbuf || idx >= 16 || !s->buf[idx] || !s->rec || ((volatile rec_t *)s->rec)->set != 1 || ((volatile rec_t *)s->rec)->buf[idx] != s->buf[idx]) why = 3;
  else if(!fmt || !s->tmp || !s->attr.width || !s->attr.height || s->attr.pitch < s->attr.width) why = 4;
  else if(size < 256 || (size & 3) || last[size / 4 - 64] != 0xc03e1000u) why = 5;                       /* the system's own place for the way to the TV */
  u32 old = s->label[s->seq % RING * 4 + 2], due = s->seq >= RING ? s->seq + 1 - RING : 0;
  if(!why && (int)(old - due) < 0) why = 6;                    /* the graphics chip is not done with this list yet */
  if(why) { s->passed++; s->why = why; return real(count, dcb, dsz, ccb, csz, handle, idx, mode, arg); }

  u32 n = s->seq++ % RING, v = s->seq, *p = s->cmd[n], *from = p, disp[8], tmp[8];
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

  u32 *d[16], ds[16], *c[16], cs[16], k = 0;
  for(u32 i = 0; i < count; i++, k++) { d[k] = dcb[i]; ds[k] = dsz[i]; c[k] = ccb ? ccb[i] : 0; cs[k] = csz ? csz[i] : 0; }
  if(size == 256) k--; else ds[k - 1] = size - 256;
  u32 *cl = ccb ? ccb[count - 1] : 0, cls = csz ? csz[count - 1] : 0;
  d[k] = from; ds[k] = (u32)(p - from) * 4; c[k] = 0; cs[k] = 0; k++;
  d[k] = last + size / 4 - 64; ds[k] = 256; c[k] = size == 256 ? cl : 0; cs[k] = size == 256 ? cls : 0; k++;
  s->done++;
  int r = real(k, d, ds, ccb ? c : 0, csz ? cs : 0, handle, idx, mode, arg);
  if(r) { s->seq = v - 1; s->done--; }                         /* not taken: this list never ran */
  return r;
}
