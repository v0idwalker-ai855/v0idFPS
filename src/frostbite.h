/* SPDX-License-Identifier: GPL-3.0-or-later
 * What a game of the Frostbite engine says about its own limit. Only reads. See frostbite.c. */
#pragma once
#include <stdint.h>
int frost_look(int pid, uint64_t base, const char *tid, int step);      /* again with what it returned until that is 2 */
