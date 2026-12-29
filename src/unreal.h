/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
enum { GFX_SHARP = 1, GFX_RES = 2, GFX_TEX = 4, GFX_BLUR = 8, GFX_ALL = 15, UE_LIMIT = 16 };
enum { UE_NONE, UE_LOOK, UE_ON, UE_FAIL };
#define UE_VARS 11
typedef struct { int state, off, tries, want; uint64_t next, pos, began, read; struct { uint64_t at; uint32_t was; int on; } v[UE_VARS]; } unreal_t;
void unreal_reset(unreal_t *u);
int  unreal_step(unreal_t *u, int pid, int want, uint64_t now);     /* want: GFX_* and UE_LIMIT */
