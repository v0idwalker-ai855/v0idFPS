/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define VERSION "0.41"
#define TILE_ID "VFPS00014"
#define PORT 8614
/* 0 = was there, 1 = new, 2 = in place of another version, -1 = failed */
int  tile_install(int port, const uint8_t *icon, size_t icon_len);
int  console_ok(char *fw, size_t n);
extern const uint8_t ui_html[], icon_png[];
extern const size_t ui_html_len, icon_png_len;
extern const uint8_t bar_elf[]; extern const size_t bar_elf_len;
