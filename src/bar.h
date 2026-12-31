/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
typedef struct { int on, temp, pos, color, size, back, fps, fcolor, fsize; } bar_t;   /* color and size: of the temperatures, f...: of the FPS. temp: 1 processor + 2 graphics; pos: left/right + 2 = below */
extern bar_t g_bar;
#define BUTTONS 0x10fffeu                       /* L3 R3 Options, the four arrows, L2 R2 L1 R1, the four signs, touchpad */
extern int g_menu; extern uint32_t g_combo;        /* the buttons that open the page on top of a game */
extern int g_bar_state;                          /* 1 = soon, 2 = there, 3 = could not be shown, 4 = PrefBar is open and shows its own */
void bar_step(uint64_t now);
void bar_again(void);                       /* its owner has switched it: from the beginning */
void bar_quit(void);
