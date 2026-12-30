/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define UPDATE_MAX (8u << 20)
int  newer(const char *a, const char *b);            /* "0.18", "0.17" -> 1 */
void sha256(const uint8_t *b, size_t n, char hex[65]);
/* A new version, brought by the page: checked, kept and started. NULL = fine, else why not. */
const char *update_take(const uint8_t *b, size_t n, const char *ver, const char *sha);
int  update_kept(void);                              /* at the start: 1 = a newer one that was kept has been started */
void update_good(void);                              /* this version has run for a while */
int loader_send(const uint8_t *b, size_t n);      /* 0 = handed over */
