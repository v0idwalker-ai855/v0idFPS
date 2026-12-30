/* SPDX-License-Identifier: GPL-3.0-or-later
 * Pictures in between for games made for the PS5: what is kept inside the game.
 * Numbers that are not in any public header (sizes, order of the words, packets)
 * follow ViceTuner by HSgod (GPL-3.0) and the headers of etaHEN (GPL-3.0). */
#pragma once
#include <stdint.h>
#define PIC5 8                             /* pictures of the game looked after */
#define SET5 3                             /* the set and the numbers our own two pictures go by */
#define FIRST5 14
#define RING5 4
#define SPARE5 (64ull << 20)               /* what must be left for the game */
#define CODE5 1024                         /* room for hook5.c at the end of the game's code */
#define HOOK_REG 0                         /* what hook5.c starts with */
#define HOOK_FLIP 16
/* one block of ordinary memory: state5_t, then the code, then the programs until setup has copied them */
#define B5_CODE 0x4000
#define B5_GPU 0x8000
#define B5_SIZE 0x10000
#define DO_FLIP 0                          /* what blob5.c starts with */
#define DO_STATUS 16
#define DO_SETUP 32
/* the block that the graphics chip works with, behind the two pictures: tables, programs, labels, room */
#define G5_PROG 0x1000
#define G5_LABEL 0x8000
#define G5_ROOM 0x10000
#define MAGIC5 0x35474656
typedef struct { uint32_t zero, tiling, aspect, width, height, pitch; uint64_t option, format, clear; uint32_t dcc, pad; uint64_t rest[3]; } attr5_t;
typedef struct { uint64_t data, meta, rest[2]; } pic5_t;
_Static_assert(sizeof(attr5_t) == 80 && sizeof(pic5_t) == 32, "as the system has them");
enum { ODD_KINDS = 1, ODD_DCC = 2, ODD_NUMBER = 4, ODD_OPTION = 8, ODD_OUTPUT = 16 };
typedef struct {                           /* written by hook5.c, in the game's own data */
  uint32_t seen, gen, num, odd;            /* pictures handed over; how often it named them; how many; ODD_* */
  int32_t handle, category; uint32_t armed, done;      /* a call the host wants made on the game's own thread, once */
  uint64_t fn, a[6], ret, unreg, out, size;
  attr5_t attr; uint64_t buf[PIC5];
} rec5_t;
typedef struct {
  uint32_t magic, go, busy, dead;          /* go: the host wants pictures; dead: something did not go as it should, never again */
  uint32_t made, left, why, hz;            /* pictures put in between, those of the game without one and why (W5_*), TV in tenths of Hz */
  uint32_t cur, flip, sure, turn;          /* which word of a list says where it goes on, plus one; bytes of a flip; times seen */
  uint32_t seq, prev, gen, num;
  int32_t handle, category; uint32_t sdr, half;
  uint64_t arg, vb_count, vb_time; uint32_t calls, words;                 /* words: length of our list */
  uint32_t sent[RING5], stood[2];
  uint64_t buf[PIC5], own[2], tail, phys, shot, total, rec;
  attr5_t attr;
  uint64_t setflip, status, vblank, dmem, avail, alloc, map, unmap, release, reg2, unreg;      /* functions of the system */
} state5_t;
_Static_assert(sizeof(state5_t) <= B5_CODE && sizeof(rec5_t) <= 352, "size");
enum { W5_NONE, W5_OFF, W5_BUSY, W5_LIST, W5_OUTPUT, W5_CHANGED, W5_FIRST, W5_CHIP, W5_ROOM, W5_LEARN, W5_HZ, W5_QUEUE, W5_REFUSED };
enum { S5_OK, S5_ROOM = 1, S5_ALLOC, S5_MAP, S5_REG, S5_CHANGED };
