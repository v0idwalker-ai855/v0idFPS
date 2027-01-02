/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define VERSION "1.0.2"
#ifdef LAB
#undef VERSION
#define VERSION "1.0.2-lab"
#endif
/* The icon among the games. Up to 0.44 it was under Media, as VFPS00014, and a try of 0.44 had VFPS00090: these are taken away */
#define TILE_GAMES "VFPS00015"
#define TILE_MEDIA "VFPS00014"
#define TILES_OLD {TILE_GAMES, TILE_MEDIA, "VFPS00090"}          /* all but the one that is chosen are taken away */
#define PORT 8614
/* 0 = was there, 1 = new, 2 = in place of another version, -1 = failed */
int  tile_install(int port, const uint8_t *icon, size_t icon_len);
                                       /* g_media: its owner wants the icon under Media, not among the games */
extern int g_media;
void tile_again(void);                /* the other place was chosen */
int  tile_clean(void);                 /* takes away the icons of earlier versions, once the new one is there. How many */
int  console_ok(char *fw, size_t n);
extern const uint8_t ui_html[], icon_png[];
extern const size_t ui_html_len, icon_png_len;
extern const uint8_t bar_elf[]; extern const size_t bar_elf_len;
