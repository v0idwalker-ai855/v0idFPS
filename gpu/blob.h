/* SPDX-License-Identifier: GPL-3.0-or-later
 * What the sharpening and the pictures in between keep inside the game: one block, seen by the processor
 * and by the graphics chip.
 *   +0x0000 state_t, command lists   +0x4000 code   +0x8000 the programs
 *   +0x12000 fg_t. Then a picture's worth of memory, then that of the pictures in between */
#pragma once
#include <stdint.h>
#define BLOB_CODE 0x4000
#define BLOB_GPU 0x8000
#define BLOB_FG 0x12000
#define BLOB_SIZE 0x1a000
#define GPU_COPY 0
#define GPU_SHARP 0x400
#define GPU_FG 0x1000
#define FG_RING 4
#define RING 8
typedef struct { uint32_t format, linear, aspect, width, height, pitch, option, zero; uint64_t zero2; } vattr_t;       /* as the game gives it to the system */
typedef struct { uint32_t set, num, pad[2]; vattr_t attr; uint64_t buf[16], out; } rec_t;          /* left by reg.c in the game's own memory */
typedef struct {
  uint32_t magic, on, nbuf, alt;          /* alt: the tiling of the PS4 Pro */
  vattr_t attr;
  uint64_t buf[16];
  uint64_t tmp;                           /* a picture's worth of memory, 64 KB aligned */
  uint64_t submit;                        /* the system's sceGnmSubmitAndFlipCommandBuffers */
  uint32_t seq, done, passed, why;        /* pictures sharpened, pictures left alone, and why the last one was */
  uint64_t rec;                           /* rec_t, kept up to date by reg.c */
  uint32_t busy, pad;                     /* somebody is in here: a second thread is passed on */
  uint32_t label[RING * 4];
  uint32_t cmd[RING][256];
} state_t;
_Static_assert(sizeof(state_t) <= BLOB_CODE, "size");
typedef struct {
  uint32_t go, first, turn, prev;         /* on; number of the first picture of our own; which of the two is next; the game's last one + 1 */
  uint32_t seq, made, left, why;          /* pictures put in between, pictures of the game without one, and why */
  uint64_t buf[2], mem;                   /* our own pictures; room for small pictures and ways */
  uint32_t rest, skipped;                 /* the last time one was left out to be quicker, and how often */
  uint32_t handle, one;                   /* the video output, as the game names it; there was only room for one picture of our own */
  uint64_t shown;                         /* the system's own notes, one per picture: 0 = not on the TV and not on its way there */
  uint64_t phys;                          /* answers while all this is prepared */
  uint64_t raw;                           /* the way to the TV without our count of the game's pictures */
  uint64_t arg;                           /* what came with the game's last picture */
  uint32_t owed, mine;                    /* one of ours went to the TV and none of the game has followed it yet; the video output our pictures belong to */
  uint64_t status;                        /* the system's sceVideoOutGetFlipStatus */
  uint32_t label[FG_RING * 8];
  uint64_t time[10];                      /* the clock of the graphics chip: before waiting for our picture, before the first program, after each of them */
  uint32_t table[FG_RING][32], flip[FG_RING][64], way[FG_RING][64], cmd[FG_RING][1024];
} fg_t;
_Static_assert(sizeof(fg_t) <= BLOB_SIZE - BLOB_FG, "size");
/* The chip had to wait this long for our last picture to leave the TV, 18 ms:
 * everything is a whole picture later than it needs to be. Leaving out one of
 * ours, not more often than every 30, takes that away */
#define FG_LATE 1800000
#define FG_REST 30
/* This many on their way to the TV, and nothing is added: the system takes 16,
 * and when it does not take the one that is to push ours off the TV, the chip
 * waits for that for ever and the console goes down */
#define FG_QUEUE 6
#define BLOB_MAGIC 0x50534656
