/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
enum { PT_NONE, PT_ON, PT_VERSION, PT_FAILED };
/* The 60 FPS patch for this PS4 game among the files in /data/VoidFPS/patches,
 * if there is one for just this version. want: the version it is for. */
int patch_game(int pid, uint64_t base, const char *tid, const char *ver, char *want, int cap);
