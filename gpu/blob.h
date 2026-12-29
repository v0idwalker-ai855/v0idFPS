/* SPDX-License-Identifier: GPL-3.0-or-later
 * What the sharpening keeps inside the game: one block, seen by the processor
 * and by the graphics chip.
 *   +0x0000 state_t, command lists   +0x4000 code   +0x8000 the two programs */
#pragma once
#include <stdint.h>
#define BLOB_CODE 0x4000
#define BLOB_GPU 0x8000
#define BLOB_SIZE 0xc000
#define GPU_COPY 0
#define GPU_SHARP 0x400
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
  uint32_t label[RING * 4];
  uint32_t cmd[RING][256];
} state_t;
_Static_assert(sizeof(state_t) <= BLOB_CODE, "size");
#define BLOB_MAGIC 0x50534656
