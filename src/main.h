/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define VERSION "0.15"
#define TILE_ID "VFPS00014"
#define PORT 8614
int  tile_install(int port, const uint8_t *icon, size_t icon_len);
int  console_ok(char *fw, size_t n);
extern const uint8_t ui_html[], icon_png[];
extern const size_t ui_html_len, icon_png_len;
