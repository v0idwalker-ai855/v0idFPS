/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "plat.h"
#define MAX_GAMES 512
enum { ENG_UNKNOWN, ENG_UNREAL, ENG_UNITY };
enum { ST_NONE, ST_WAIT, ST_LIFTED, ST_NOLIMIT, ST_FAIL, ST_OFF };
enum { MODE_AUTO, MODE_ON, MODE_OFF };
typedef struct {
  char tid[10], ver[24], name[96], icon[96];
  int mode;                      /* MODE_*: what to do with this game */
  int hz120;                     /* ask the TV for 120 Hz */
  int bad;                       /* times in a row it closed right after a change; 2 = off */
  int smooth, sm_state, sm_hz, fps, own_limit;
  int res_state;                 /* 1 = soon, 2 = it works, 3 = not in this game, 4 = at the next start */
  int res;                       /* resolution inside the game, in % of its own; 0 = 100 */
  int gfx, gfx_can, gfx_state, met, sharp;     /* sharp: 1 soon, 2 on, 3 not possible, 4 at the next start */   /* GFX_*: asked for, possible in this game; UE_* */          /* Unity: movement at 60 as well; 2 = no */
  int engine, state, live, hz_state, running;
} game_t;
extern game_t games[MAX_GAMES];
extern int ngames;
extern int g_active;             /* the big switch: what games without a switch of their own moved do */
extern int g_open;                 /* the app was opened: games may be touched */
extern int g_autostart, g_notices;
extern int g_temp, g_hot;           /* degrees; too hot, so games have their limit back for now */
void    app_lock(void);
void    app_unlock(void);
void    games_scan(void);
game_t *game_get(const char *tid, int add);
void    config_load(void);
void    config_save(void);
int     watcher_step(void);      /* returns ms to sleep */
void    watcher_quit(void);
int     game_on(const game_t *g);
