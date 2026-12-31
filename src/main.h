/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define VERSION "1.0.0"
#ifdef LAB
#undef VERSION
#define VERSION "1.0.0-lab"
#endif
/* The icon among the games. Up to 0.44 it was under Media, as VFPS00014, and a try of 0.44 had VFPS00090: these are taken away */
#define TILE_ID "VFPS00015"
#define TILES_OLD {"VFPS00014", "VFPS00090"}
#define PORT 8614
/* 0 = was there, 1 = new, 2 = in place of another version, -1 = failed */
int  tile_install(int port, const uint8_t *icon, size_t icon_len);
int  tile_clean(void);                 /* takes away the icons of earlier versions, once the new one is there. How many */
int  console_ok(char *fw, size_t n);
extern const uint8_t ui_html[], icon_png[];
extern const size_t ui_html_len, icon_png_len;
extern const uint8_t bar_elf[]; extern const size_t bar_elf_len;
