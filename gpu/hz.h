/* SPDX-License-Identifier: GPL-3.0-or-later
 * 120 Hz: what gpu/hz.c, inside the game, and src/watch.c tell each other. */
#ifndef VF_HZ_H
#define VF_HZ_H
#include <stddef.h>
#include <stdint.h>
#define HZ_CODE 1536                     /* room at the end of the game's code */
#define HZ_GAP 384                       /* other notes of ours lie between this one and the end of its data, see place_rec */
#define HZ_MODE 15                       /* what the system calls 120 Hz */
#define HZ_UNSET 0x7fffffff
enum { HZ_RATE = 0, HZ_OPEN = 16, HZ_CONF = 32, HZ_REG = 48, HZ_REG2 = 64 };      /* what hz.c starts with */
enum { AS_OWN = -1, AS_TWICE = -2, AS_OPEN = -3 };     /* the rate the game asks for; the same in pictures a second when the output runs twice as fast */
typedef struct {
  uint32_t want; int32_t as;             /* the host: 120 Hz are wanted; the rate the system gets to hear: 0 = every refresh, 1 = every second one, AS_* */
  uint32_t opens, confs, regs, kind;     /* how often it called each; 1 or 2: with which function it named its pictures first */
  int32_t handle, now;                   /* its video output, once one of the counts is not 0; 1 = the last word the system was given is 120, and it took it */
  int32_t at_open, at_conf, own, at_reg; /* answers of the system: as it was opened, in place of the game's own choice, to that choice, before the pictures were named */
  int32_t can[4];                        /* does it accept mode 1, 13, 14, 15 */
  uint64_t mode; uint32_t extra, w, h, pad;                /* the game's own choice; 1 = with options; the first pictures it named */
  uint64_t format, beat[2][2];           /* refreshes so far and when, in us: at its first call, at its latest */
  uint32_t res[8], out[12];              /* what the system says about resolution and output then */
  uint64_t room[16];                     /* for the host's own questions */
} hz_t;
_Static_assert(sizeof(hz_t) == 336, "size");
#endif
