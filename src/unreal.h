/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
enum { GFX_SHARP = 1, GFX_RES = 2, GFX_TEX = 4, GFX_BLUR = 8, GFX_ALL = 15, UE_LIMIT = 16, GFX_MORE = 32, UE_120 = 64, UE_30 = 128 };        /* UE_120: the output runs at 120 Hz, and so may the game */
#define RES_SHIFT 8                 /* above the switches: the resolution, in % of what the game has; 0 = left alone */
enum { UE_NONE, UE_LOOK, UE_ON, UE_FAIL };
#define UE_VARS 11
typedef struct { int state, off, tries, want; uint32_t longest; int q, near_;            /* q: the short way by the code, 0 = not begun, 1 = on it, 2 = done; near_: what is known is from there, and the rest was not looked for */ uint64_t base, end, qpos; uint64_t next, pos, began, read; struct { uint64_t at; uint32_t was, put; int on; } v[UE_VARS]; } unreal_t;
void unreal_reset(unreal_t *u);
int  unreal_step(unreal_t *u, int pid, int want, uint64_t now);     /* want: GFX_*, UE_LIMIT and the resolution */
