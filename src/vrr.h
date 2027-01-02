/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
extern int g_vrr, g_vrr_state;          /* wanted; 0 = off, 1 = on, 2 = it could not be done, 3 = another program does it, 4 = the console went off meanwhile */
void vrr_step(uint64_t now);
void vrr_start(void);
void vrr_quit(void);
