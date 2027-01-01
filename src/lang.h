/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
typedef struct { const char *code, *lifted, *fast, *movement, *all, *twice, *installed, *updated, *hot, *fgoff, *boot, *hzshut, *loaded; } notice_t;
extern const notice_t notices[];     /* made by tools/lang.py from lang.txt */
extern const int nnotices;
extern char g_lang[4];               /* chosen in the app, "" = as the console */
const char *lang_system(void);       /* the console's, "" = not one of ours */
const notice_t *say(void);
